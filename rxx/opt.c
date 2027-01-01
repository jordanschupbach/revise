/* Inlining for C++. Code from class templates is mostly tiny functions that call
   each other, so with -O1 and above every function stays in the form of IR until
   the end of the file. Then callees are optimized before their callers, small
   ones are copied into them, and only what is still referred to is written out. */

static RCC_Decl *RCC_xcallee(RCC_State *S, const RCC_Ins *q) { /* q: a call in S->f */
    const RCC_Ins *a;
    if (q->op != RCC_CALL) return NULL;
    a = RCC_I(RCC_find(S, q->a));
    return a->op == RCC_ADDR && !a->imm ? S->lsym[a->a].decl : NULL;
}

/* Is the body of d that is known here the one that will run? */
static int RCC_xours(RCC_State *S, const RCC_Decl *d) { return !S->pic || d->is_static || d->hidden || d->weak; }

/* May the call q let an exception through? */
static int RCC_xthrows(RCC_State *S, const RCC_Ins *q) {
    RCC_Decl *e = RCC_xcallee(S, q);
    if (!e || e->kind != RCC_D_FUNC) return 1;
    if (e->sp == RCC_SP_RUNTIME && !strcmp(e->name->name, "_Unwind_Resume")) return 2;
    return !RCC_xnothrowfn(S, e) && !(e->calm && RCC_xours(S, e));
}

/* Can the function d be replaced by its body as it is known here? */
static int RCC_xinlinable(RCC_State *S, RCC_Decl *d, int args) {
    RCC_Func *c = d->ir;
    RCC_Decl *p = d->prim ? d->prim : d;
    int max;
    if (!c || !c->size || !RCC_xours(S, d) || d->noinl || c->variadic || c->hasalloca || c->nlab || c->twice) return 0;
    max = p->forced & 1 ? 2000 : d->weak || d->is_static || p->is_inline ? 40 : 14;
    return c->size <= max + 2 * args;
}

/* Puts instruction t in front of block b. */
static int RCC_xprepend(RCC_State *S, int b, int op, int ty, int a, int mt) {
    RCC_Ins t;
    RCC_Blk *k;
    int v;
    memset(&t, 0, sizeof t);
    t.op = (uint8_t)op;
    t.ty = (uint8_t)ty;
    t.mt = (uint8_t)mt;
    t.a = a;
    v = RCC_newins(S, &t);
    k = &S->f->blk[b];
    RCC_I(v)->next = k->first;
    RCC_I(v)->bb = b;
    if (!k->last) k->last = v;
    return k->first = v;
}

/* Moves what follows instruction v in block b to a new block, which comes next
   in the layout, and returns that; b is left without an end. */
static int RCC_xsplit(RCC_State *S, int b, int v) {
    int n = RCC_newblk(S), i, j, *p, u;
    RCC_Func *f = S->f;
    RCC_Blk *k = &f->blk[b], *m = &f->blk[n];
    *m = *k;
    m->first = RCC_I(v)->next;
    m->lpad = m->addrtaken = 0;
    m->npred = 0;
    for (u = m->first; u; u = RCC_I(u)->next) RCC_I(u)->bb = n;
    for (i = 0; (p = RCC_succ(f, n, i)) != NULL; i++) /* phi operands are found by these names */
        for (j = 0; *p && j < f->blk[*p].npred; j++) if (f->pool[f->blk[*p].pred + j] == b) f->pool[f->blk[*p].pred + j] = n;
    k->last = v;
    RCC_I(v)->next = 0;
    k->succ[0] = k->succ[1] = k->ntab = 0;
    k->next = n;
    if (f->tail == b) f->tail = n;
    return n;
}

static void RCC_xinvoke(RCC_State *S, int b, int next, int pad) {
    S->cur = b;
    RCC_op(S, RCC_INVOKE, 0, 0, 0, 0);
    S->f->blk[b].succ[0] = next;
    S->f->blk[b].succ[1] = pad;
    S->cur = 0;
}

/* The exception tables of a function that got the body of c copied into it,
   with block numbers higher by bb. pad: where exceptions from there go. */
static void RCC_xmergeeh(RCC_State *S, RCC_Decl *d, const RCC_Decl *c, int bb, int pad) {
    struct RCC_Eh *e = d->ireh, *g = c->ireh;
    const RCC_Pad *o = NULL;
    RCC_Pad *p;
    int i, n;
    if (!e) { e = d->ireh = RCC_alloc(S, &S->perm, sizeof *e); }
    if (!g || !g->npad) return;
    p = RCC_alloc(S, &S->perm, (size_t)(e->npad + g->npad) * sizeof *p);
    if (e->npad) memcpy(p, e->pad, (size_t)e->npad * sizeof *p);
    e->pad = p;
    for (i = 0; pad && i < e->npad; i++) if (p[i].blk == pad) o = &p[i];
    p += e->npad;
    e->npad += g->npad;
    for (i = 0; i < g->npad; i++, p++) {
        *p = g->pad[i];
        p->blk += bb;
        n = p->n;
        if (!o || !n || p->act[n - 1]) continue;
        p->act = RCC_alloc(S, &S->perm, (size_t)(n + o->n) * sizeof *p->act);
        memcpy(p->act, g->pad[i].act, (size_t)n * sizeof *p->act);
        memcpy(p->act + n - 1, o->act, (size_t)o->n * sizeof *p->act);
        p->n = n - 1 + o->n;
    }
}

/* Replaces the call v by the body of d. */
static void RCC_xinline(RCC_State *S, int v, RCC_Decl *d) {
    RCC_Func *f = S->f, *c = d->ir;
    RCC_Graft at;
    RCC_Ins call = *RCC_I(v);
    int b = call.bb, cont, pad = 0, slot = 0, i, j, k, u, prev = 0, w, after, end = v, old = f->blk[b].next, stop = RCC_xnothrowfn(S, d) && !d->calm, tail = f->tail == b;
    RCC_Arg *a;
    static const uint8_t narrow[] = {0, RCC_U8, RCC_U16, 0, RCC_I32};
    if (call.next && RCC_I(call.next)->op == RCC_INVOKE) { cont = f->blk[b].succ[0]; pad = f->blk[b].succ[1]; }
    else { cont = RCC_xsplit(S, b, v); old = cont; tail = 0; }
    if (!call.imm && call.ty) { slot = RCC_newslot(S, 16, call.ty == RCC_LD ? 16 : 8); i = RCC_slotaddr(S, slot); u = RCC_xprepend(S, cont, RCC_LOAD, call.ty, i, call.ty); RCC_replace(S, v, u); }
    RCC_graft(S, c, &at);
    f = S->f;
    /* arguments in registers */
    for (u = 1; u < c->nins; u++) {
        RCC_Ins *q = &f->ins[at.v + u];
        int x = 0;
        if (q->op != RCC_PARAM || !q->bb || f->blk[q->bb].lpad) continue;
        for (a = f->arg + call.b; a < f->arg + call.b + call.c; a++) if (a->reg == q->imm) x = a->v;
        k = q->ty;
        if (!x) x = RCC_iconst(S, RCC_isfp(k) ? RCC_I32 : k, 0); /* never used */
        else if (RCC_I(x)->ty != k && !RCC_isfp(k)) {
            S->cur = b;
            f->blk[b].last = end;
            RCC_I(end)->next = 0;
            x = RCC_un(S, k == RCC_I32 ? RCC_TRUNC : RCC_SX32, k, x);
            end = S->f->blk[b].last;
        }
        f = S->f;
        q = &f->ins[at.v + u];
        q->op = RCC_NOP;
        q->a = x;
    }
    /* and on the stack */
    for (u = f->blk[b].first; u && u != v; u = RCC_I(u)->next) if (RCC_I(u)->op == RCC_CALL) prev = u;
    for (u = prev ? RCC_I(prev)->next : f->blk[b].first; u && u != v; u = RCC_I(u)->next) {
        RCC_Ins *q = RCC_I(u);
        int64_t off;
        int block = q->op == RCC_MCOPY;
        if ((q->op != RCC_STORE && !block) || RCC_I(q->a)->op != RCC_OUTARG) continue;
        off = RCC_I(q->a)->imm + (block ? 0 : q->imm);
        for (i = 1; i < c->nslot; i++) if (c->slot[i].fixed && c->slot[i].off <= off && off < c->slot[i].off + c->slot[i].size) break;
        if (i == c->nslot) { RCC_replace(S, u, 0); continue; }
        off -= c->slot[i].off;
        k = RCC_leaf(S, RCC_SLOT, RCC_I64, at.s + i, off);
        q = RCC_I(u);
        q->a = k;
        if (block) continue;
        q->imm = 0;
        if (off + RCC_mtsize(q->mt) > c->slot[i].size) q->mt = narrow[c->slot[i].size - off];
    }
    f = S->f;
    for (i = 1; i < c->nslot; i++) f->slot[at.s + i].fixed = 0;
    /* the way in */
    f->blk[b].last = end;
    f->blk[b].succ[0] = f->blk[b].succ[1] = f->blk[b].ntab = 0;
    RCC_I(end)->next = 0;
    if (RCC_I(v)->op == RCC_CALL) RCC_replace(S, v, 0);
    S->cur = b;
    RCC_jmp(S, at.b + c->entry);
    f = S->f;
    f->blk[b].next = at.b + c->entry;
    f->blk[at.b + c->tail].next = old;
    if (tail) f->tail = at.b + c->tail;
    /* the ways out */
    for (w = 1; w < c->nblk; w++) {
        int bk = at.b + w;
        if (!c->blk[w].live) continue;
        for (u = S->f->blk[bk].first; u; u = after) {
            RCC_Ins *q = RCC_I(u);
            after = q->next;
            if (q->op == RCC_RET && !(q->fl & RCC_NORET)) {
                j = q->b;
                k = q->c;
                RCC_replace(S, u, 0);
                S->cur = bk;
                for (i = 0; i < k; i++) {
                    RCC_Arg r = S->f->arg[j + i];
                    int off = 0, mt = call.ty, t = slot;
                    if (call.imm) {
                        for (a = S->f->arg + call.b + call.c; a->reg != -1 && a->reg != r.reg; a++) {} /* -2: st(0) */
                        if (r.reg == -2) a += i; /* or st(1), for a complex number */
                        if (a->reg == -1) continue;
                        off = a->off; mt = a->ty; t = (int)call.imm - 1;
                    }
                    if (t) RCC_store(S, mt, RCC_slotaddr(S, t), off, r.v, 0);
                }
                RCC_jmp(S, cont);
                break;
            }
            if (q->op != RCC_CALL || (after && RCC_I(after)->op == RCC_INVOKE)) continue;
            k = RCC_xthrows(S, q);
            if (k == 2 && pad && !stop) {
                const struct RCC_Eh *h = S->f->decl->ireh;
                a = S->f->arg + q->b; /* go on in the landing pad of the caller */
                j = a[0].v;
                k = a[1].v;
                RCC_replace(S, u, 0);
                RCC_I(u)->next = 0;
                S->f->blk[bk].last = u;
                S->cur = bk;
                RCC_store(S, RCC_I64, RCC_slotaddr(S, h->exc), 0, j, 0);
                RCC_store(S, RCC_I32, RCC_slotaddr(S, h->sel), 0, k, 0);
                RCC_jmp(S, S->f->blk[pad].succ[0]);
                break;
            }
            if (!k || (!pad && !stop)) continue;
            i = RCC_xsplit(S, bk, u);
            RCC_xinvoke(S, bk, i, stop ? 0 : pad); /* 0: ends the program */
            bk = i;
        }
    }
    if (c->outsize > S->f->outsize) S->f->outsize = c->outsize;
    S->f->hascall |= c->hascall;
    if (d->ireh || stop) RCC_xmergeeh(S, S->f->decl, d, at.b, stop ? 0 : pad);
    S->cur = 0;
}

/* Optimizes d after everything that it calls. */
static void RCC_xoptfn(RCC_State *S, RCC_Decl *d) {
    RCC_Func *f = d->ir;
    int v, b, n = 0, i, cap = 0, *calls = NULL, *stk, sp = 0;
    RCC_Decl *e;
    if (!f || d->irdone) return;
    d->irdone = 1;
    S->f = f;
    for (v = 1; v < f->nins; v++)
        if ((e = RCC_xcallee(S, &f->ins[v])) != NULL && e->ir && !e->irdone) { RCC_xoptfn(S, e); S->f = f; }
    /* nothing is evaluated by the compiler any more: 'if consteval' and the like are decided */
    for (v = 1; v < f->nins; v++) if (f->ins[v].op == RCC_COPY && f->ins[v].fl & RCC_CEVAL) RCC_replace(S, v, f->ins[v].a);
    /* only where the program goes if nothing is thrown */
    stk = RCC_alloc(S, &S->tmp, (size_t)f->nblk * 2 * sizeof *stk);
    for (b = 0; b < f->nblk; b++) f->blk[b].live = 0;
    f->blk[stk[sp++] = f->entry].live = 1;
    while (sp) {
        int *p;
        RCC_Ins *t;
        b = stk[--sp];
        t = RCC_I(f->blk[b].last);
        if (t->op == RCC_BR && RCC_I(v = RCC_find(S, t->a))->op == RCC_ICONST) {
            if (!RCC_I(v)->imm) f->blk[b].succ[0] = f->blk[b].succ[1];
            f->blk[b].succ[1] = t->a = 0;
            t->op = RCC_JMP;
        }
        for (i = 0; (p = RCC_succ(f, b, i)) != NULL; i++)
            if (*p && !f->blk[*p].live && !(i == 1 && RCC_I(f->blk[b].last)->op == RCC_INVOKE)) { f->blk[*p].live = 1; stk[sp++] = *p; }
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            if (q->op == RCC_CALL && q->next && RCC_I(q->next)->op == RCC_INVOKE && !RCC_xthrows(S, q)) {
                RCC_I(q->next)->op = RCC_JMP;
                f->blk[b].succ[1] = 0;
            }
            if (q->op != RCC_CALL || q->fl & RCC_NORET || (e = RCC_xcallee(S, q)) == NULL || e == d || !RCC_xinlinable(S, e, q->c)) continue;
            RCC_GROW(S, calls, n, cap);
            calls[n++] = v;
        }
    }
    for (i = 0; i < n && f->nins < 30000; i++) RCC_xinline(S, calls[i], RCC_xcallee(S, RCC_I(calls[i])));
    free(calls);
    RCC_optimize(S, f);
    S->f = f;
    d->calm = 1;
    for (b = f->entry; b; b = f->blk[b].next)
        for (i = 0, v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            if (q->op == RCC_STORE && !q->b && RCC_I(q->a)->op == RCC_SLOT && !f->slot[RCC_I(q->a)->a].fixed) { /* past the end of a variable: libstdc++ 16's <simd> does this */
                int64_t at = RCC_I(q->a)->imm + q->imm;
                if (at < 0 || at + RCC_mtsize(q->mt) > f->slot[RCC_I(q->a)->a].size) { *(i ? &f->ins[i].next : &f->blk[b].first) = q->next; continue; }
            }
            i = v;
            if (f->ins[v].op == RCC_CALL && RCC_xthrows(S, &f->ins[v]) && !(f->ins[v].next && RCC_I(f->ins[v].next)->op == RCC_INVOKE)) d->calm = 0;
        }
    S->f = NULL;
    RCC_reset(&S->tmp);
}

/* Must d be written even if nothing here refers to it? */
static int RCC_xroot(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *p = d->prim ? d->prim : d;
    if (d->ctor || d->dtor || p->defined & 2 || p->extinst == 2 || (p->sc && p->sc->cls && p->sc->cls->d->extinst == 2) || d == S->x->tlsfn) return 1;
    return !d->is_static && !RCC_xinternal(S, p) && !RCC_xisweak(S, p) && !d->weak;
}

static int RCC_xwrite(RCC_State *S, RCC_Decl *d) {
    RCC_Func *f = d->ir;
    if (d->irdone == 2 || !f) return 0;
    d->irdone = 2;
    RCC_emitfunc(S, d, f);
    RCC_xemiteh(S, d->ireh, f);
    RCC_xaliases(S, d);
    RCC_reset(&S->tmp);
    return 1;
}

/* Optimizes the functions compiled so far, and writes those that must be there
   and what refers to them. Returns 0 if there was nothing to do. */
static int RCC_xwritefns(RCC_State *S) {
    struct RCC_XState *x = S->x;
    RCC_Decl *d;
    int i, k, again, any = 0;
    for (i = 0; i < x->nirs; i++) RCC_xoptfn(S, x->irs[i]);
    for (i = 0; i < x->nirs; i++) if (RCC_xroot(S, x->irs[i])) any |= RCC_xwrite(S, x->irs[i]);
    for (d = S->aliases; d; d = d->next) {
        RCC_Decl *e;
        k = RCC_global(S, RCC_fmt(S, "%s%s", S->os == RCC_MACOS ? "_" : "", d->alias)); /* it may move S->lsym */
        e = S->lsym[k].decl;
        if (e) any |= RCC_xwrite(S, e);
    }
    do {
        again = 0;
        for (k = 0; k < S->nsec; k++)
            for (i = S->sec[k].seen; i < S->sec[k].nrel; i++) {
                S->sec[k].seen = i + 1;
                if ((d = S->lsym[S->sec[k].rel[i].sym].decl) != NULL && d->kind == RCC_D_FUNC) again |= RCC_xwrite(S, d);
            }
        any |= again;
    } while (again);
    return any;
}

static void RCC_xdropfns(RCC_State *S, int final) {
    struct RCC_XState *x = S->x;
    while (x->nirs) { RCC_Decl *d = x->irs[--x->nirs]; RCC_dropfunc(S, d->ir, final); d->ir = NULL; }
}
