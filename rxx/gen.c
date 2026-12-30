/* Code generation for the nodes that only C++ has, clean-up code, and
   the function being compiled. */


/* ---- functions inside functions ---- */

/* Puts the current function aside. */
static void RCC_xpushfn(RCC_State *S) {
    RCC_Fn *f = &S->x->fn, *k = S->x->fnfree;
    if (k) S->x->fnfree = k->prev;
    else k = RCC_xrealloc(S, NULL, sizeof *k);
    f->prev = S->x->fnstk;
    f->curfn = S->curfn; f->f = S->f; f->cur = S->cur; f->fnid = S->fnid; f->brk = S->brk; f->cont = S->cont; f->retslot = S->retslot;
    f->vlasp = S->vlasp; f->brkvla = S->brkvla; f->contvla = S->contvla; f->nlabels = S->nlabels; f->labelbase = S->labelbase;
    f->ncases = S->ncases; f->nltaken = S->nltaken; f->sw = S->sw; f->tmp = S->tmp; f->calldest = S->calldest;
    memcpy(f->leaftab, S->leaftab, sizeof f->leaftab);
    *k = *f;
    S->x->fnstk = k;
    memset(f, 0, sizeof *f);
    memset(&S->tmp, 0, sizeof S->tmp);
    S->labelbase = S->nlabels;
    S->fnid = ++S->x->nfn;
    S->f = NULL;
    S->cur = 0;
    S->calldest = 0;
    S->sw = NULL;
    S->brk = S->cont = S->retslot = S->vlasp = S->brkvla = S->contvla = 0;
}

static void RCC_xpopfn(RCC_State *S) {
    RCC_Fn *f = &S->x->fn, *k = S->x->fnstk;
    RCC_release(&S->tmp);
    free(f->flags); free(f->lps); free(f->lcl);
    *f = *k;
    S->x->fnstk = f->prev;
    k->prev = S->x->fnfree;
    S->x->fnfree = k;
    S->curfn = f->curfn; S->f = f->f; S->cur = f->cur; S->fnid = f->fnid; S->brk = f->brk; S->cont = f->cont; S->retslot = f->retslot;
    S->vlasp = f->vlasp; S->brkvla = f->brkvla; S->contvla = f->contvla; S->nlabels = f->nlabels; S->labelbase = f->labelbase;
    S->ncases = f->ncases; S->nltaken = f->nltaken; S->sw = f->sw; S->tmp = f->tmp; S->calldest = f->calldest;
    memcpy(S->leaftab, f->leaftab, sizeof f->leaftab);
}

/* ---- clean-up ---- */

static RCC_Node *RCC_xval(RCC_State *S, int v, RCC_Type *t) { /* an IR value as a node */
    RCC_Node *n = RCC_node(S, RCC_N_TMP, t, NULL, NULL);
    n->u.r.val = v;
    return n;
}

static int RCC_xcallv(RCC_State *S, RCC_Decl *d, RCC_Node *args) {
    RCC_Node *f = RCC_node(S, RCC_N_VAR, RCC_xabitype(S, d), NULL, NULL);
    RCC_Node *n = RCC_node(S, RCC_N_CALL, d->ty->base->ref ? RCC_xptr(S, d->ty->base->base) : d->ty->base, f, args);
    f->u.d = d;
    return RCC_gen(S, n);
}

static RCC_Clean *RCC_xpush(RCC_State *S, int kind) {
    RCC_Clean *c = RCC_alloc(S, &S->tmp, sizeof *c);
    c->kind = (uint8_t)kind;
    c->up = S->x->fn.cl;
    S->x->fn.cl = c;
    return c;
}

/* Remembers to destroy the object of type t at address a. */
static RCC_Clean *RCC_xpushdtor(RCC_State *S, RCC_Adr a, RCC_Type *t, int ehonly) {
    RCC_Clean *c;
    RCC_Decl *d;
    if (ehonly && !S->x->fn.ehon) return NULL;
    if (!RCC_xhasdtor(S, t)) return NULL;
    d = RCC_xdtorof(S, t);
    if (!ehonly) RCC_xusedtor(S, d, S->tok.loc);
    if (RCC_I(a.v)->op == RCC_SLOT) {
        c = RCC_xpush(S, RCC_CL_DTOR);
        c->slot = RCC_I(a.v)->a;
        c->off = a.off + RCC_I(a.v)->imm;
    } else {
        int s = RCC_newslot(S, 8, 8);
        RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_adrval(S, a), 0);
        c = RCC_xpush(S, RCC_CL_DTOR);
        c->slot = s;
        c->ind = 1;
    }
    c->ty = RCC_xuq(S, t);
    c->ehonly = (uint8_t)ehonly;
    return c;
}

/* Room for an object in the frame. Frames are only aligned to 16. Returns its address. */
static int RCC_xroom(RCC_State *S, int64_t size, int al) {
    int v = RCC_slotaddr(S, RCC_newslot(S, (al > 16 ? al : 0) + size + !size, al > 16 ? 16 : al));
    return al > 16 ? RCC_bin(S, RCC_AND, RCC_I64, RCC_addk(S, v, al - 1), RCC_iconst(S, RCC_I64, -al)) : v;
}

static int RCC_xflag(RCC_State *S) { /* a slot that is zero when the function starts */
    RCC_Fn *f = &S->x->fn;
    int s = RCC_newslot(S, 4, 4);
    RCC_GROW(S, f->flags, f->nflags, f->cflags);
    f->flags[f->nflags++] = s;
    return s;
}

/* Can destroying a t throw? */
static int RCC_xdtthrows(RCC_State *S, RCC_Type *t) {
    while (t->kind == RCC_ARRAY) t = t->base;
    return S->x->fn.ehon && RCC_xhasdtor(S, t) && !RCC_xnothrowfn(S, RCC_xdtorof(S, t));
}

/* The object of type t at address a exists from now on, but clean-ups that come
   after m, on their way out, may still throw: then it must be destroyed after
   them. Returns a flag to set to zero when they are done, or 0. */
static int RCC_xbehind(RCC_State *S, RCC_Clean *m, RCC_Adr a, RCC_Type *t) {
    RCC_Fn *f = &S->x->fn;
    RCC_Clean *c, *last = NULL;
    int any = 0;
    for (c = f->cl; c != m; c = c->up) {
        last = c;
        if (!c->ehonly && c->kind == RCC_CL_DTOR && c->depth != 2) any |= RCC_xdtthrows(S, c->ty);
    }
    if (!any) return 0;
    c = RCC_xpushdtor(S, a, t, 1);
    if (!c) return 0;
    f->cl = c->up;
    c->up = m;
    last->up = c;
    c->flag = RCC_xflag(S);
    RCC_store(S, RCC_I32, RCC_slotaddr(S, c->flag), 0, RCC_iconst(S, RCC_I32, 1), 0);
    return c->flag;
}

/* Destroys the elements [0, count) of the array of t at address v, last first. */
static void RCC_xvecdtor(RCC_State *S, int v, int cnt, RCC_Type *t) {
    int64_t sz, k = 1;
    int s, b, top, body, end, p;
    RCC_Decl *d = RCC_xdtorof(S, t);
    RCC_Clean *m = S->x->fn.cl;
    for (; t->kind == RCC_ARRAY; t = t->base) k *= t->len;
    if (k > 1) cnt = RCC_bin(S, RCC_MUL, RCC_I64, cnt, RCC_iconst(S, RCC_I64, k));
    sz = RCC_sizeof(S, t);
    s = RCC_newslot(S, 8, 8);
    top = RCC_newblk(S);
    body = RCC_newblk(S);
    end = RCC_newblk(S);
    RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_bin(S, RCC_ADD, RCC_I64, v, RCC_bin(S, RCC_MUL, RCC_I64, cnt, RCC_iconst(S, RCC_I64, sz))), 0);
    b = RCC_newslot(S, 8, 8);
    RCC_store(S, RCC_I64, RCC_slotaddr(S, b), 0, v, 0);
    RCC_jmp(S, top);
    RCC_start(S, top);
    p = RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0);
    RCC_br(S, RCC_bin(S, RCC_NE, RCC_I32, p, RCC_load(S, RCC_I64, RCC_slotaddr(S, b), 0, 0)), body, end);
    RCC_start(S, body);
    p = RCC_addk(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), -sz);
    RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, p, 0);
    if (RCC_xdtthrows(S, t) && !(m && m->kind == RCC_CL_TERM)) { /* the others go all the same */
        RCC_Clean *c = RCC_xpush(S, RCC_CL_VEC);
        c->slot = b;
        c->ind = c->ehonly = 1;
        c->nslot = s;
        c->ty = t;
    }
    if (d) RCC_xcallv(S, RCC_xvariant(S, d, 1), RCC_xval(S, p, RCC_xptr(S, t)));
    S->x->fn.cl = m;
    if (S->cur) RCC_jmp(S, top);
    RCC_start(S, end);
}

static int RCC_xarraycount(RCC_Type *t, RCC_Type **el) { /* flattens arrays of arrays */
    int64_t n = 1;
    while (t->kind == RCC_ARRAY) { n *= t->len; t = t->base; }
    *el = t;
    return (int)n;
}

static void RCC_xdestroy(RCC_State *S, int v, RCC_Type *t) {
    RCC_Decl *d;
    if (!RCC_xhasdtor(S, t)) return;
    if (t->kind == RCC_ARRAY) {
        RCC_Type *el;
        int n = RCC_xarraycount(t, &el);
        RCC_xvecdtor(S, v, RCC_iconst(S, RCC_I64, n), el->uq);
        return;
    }
    d = RCC_xdtorof(S, t);
    if (d) RCC_xcallv(S, RCC_xvariant(S, d, 1), RCC_xval(S, v, RCC_xptr(S, t)));
}

/* Emits the code of one clean-up. */
static void RCC_xrunclean(RCC_State *S, RCC_Clean *c, int eh) {
    int v, skip = 0, run;
    if (!S->cur || c->kind == RCC_CL_TRY || c->kind == RCC_CL_TERM || (c->ehonly && !eh)) return;
    if (c->flag) {
        run = RCC_newblk(S);
        skip = RCC_newblk(S);
        RCC_br(S, RCC_load(S, RCC_I32, RCC_slotaddr(S, c->flag), 0, 0), run, skip);
        RCC_start(S, run);
        RCC_store(S, RCC_I32, RCC_slotaddr(S, c->flag), 0, RCC_iconst(S, RCC_I32, 0), 0);
    }
    v = RCC_slotaddr(S, c->slot);
    if (c->ind) v = RCC_load(S, RCC_I64, v, 0, 0);
    v = RCC_addk(S, v, c->off);
    switch (c->kind) {
    case RCC_CL_DTOR:
        if (c->base) RCC_xcallbase(S, c->fn, v, c->off, NULL);
        else if (c->fn) RCC_xcallv(S, c->fn, RCC_xval(S, v, RCC_xptr(S, c->ty)));
        else RCC_xdestroy(S, v, c->ty);
        break;
    case RCC_CL_VEC: /* the elements built so far; nslot points to the next one */
        RCC_xvecdtor(S, v, RCC_op(S, RCC_DIVS, RCC_I64, RCC_bin(S, RCC_SUB, RCC_I64, RCC_load(S, RCC_I64, RCC_slotaddr(S, c->nslot), 0, 0), v), RCC_iconst(S, RCC_I64, RCC_sizeof(S, c->ty)), 0), c->ty);
        break;
    case RCC_CL_FREE: RCC_gen(S, c->node); break;
    case RCC_CL_CATCH: RCC_xcallv(S, RCC_xruntime(S, "__cxa_end_catch", "v"), NULL); break;
    case RCC_CL_GUARD: RCC_xcallv(S, RCC_xruntime(S, "__cxa_guard_abort", "vp"), RCC_xval(S, v, S->t_voidp)); break;
    case RCC_CL_CALL: RCC_xcallv(S, c->fn, NULL); break;
    }
    if (skip) { if (S->cur) RCC_jmp(S, skip); RCC_start(S, skip); }
}

/* Runs the clean-ups down to "to", which stay in force for other paths. */
static void RCC_xunwindto(RCC_State *S, RCC_Clean *to) {
    RCC_Clean *old = S->x->fn.cl, *c;
    for (c = old; c != to; c = c->up) {
        S->x->fn.cl = c->up;
        RCC_xrunclean(S, c, 0);
    }
    S->x->fn.cl = old;
}

static void RCC_xpopclean(RCC_State *S, RCC_Clean *to) {
    RCC_xunwindto(S, to);
    S->x->fn.cl = to;
}

/* Generates a full expression: its temporaries end with it. ext: those that a
   reference keeps alive move to the enclosing scope. */
static int RCC_xfullexpr(RCC_State *S, RCC_Node *n) {
    RCC_Clean *m = S->x->fn.cl;
    int v = RCC_gen(S, n);
    if (S->x->fn.cl != m) {
        int s = 0, ty = v ? RCC_I(v)->ty : 0;
        if (ty && S->cur && !RCC_isleaf(RCC_I(v)->op)) { /* the clean-up may end the block */
            s = RCC_slotaddr(S, RCC_newslot(S, ty == RCC_LD ? 16 : 8, ty == RCC_LD ? 16 : 8));
            RCC_store(S, ty, s, 0, v, 0);
        }
        RCC_xpopclean(S, m);
        if (s && S->cur) v = RCC_load(S, ty, s, 0, 0);
    }
    return v;
}

/* Marks the temporaries that stay alive with what n initializes. ref: that is a
   reference; otherwise it may contain some. */
static void RCC_xextend(RCC_Node *n, int ref) {
    RCC_Node *e;
    for (; n; n = n->a) {
        if (n->op == RCC_N_XTEMP) { if (ref) n->paren = 2; if (n->a->op == RCC_N_XAGG) RCC_xextend(n->a, 0); return; }
        if (n->op == RCC_N_XAGG) { for (e = n->b; e; e = e->next) RCC_xextend(e->a, e->ty->ref != 0 || n->paren == 5); return; }
        if (n->op == RCC_N_XLET) RCC_xextend(n->a, ref);
        if (n->op == RCC_N_COMMA || n->op == RCC_N_XLET) { RCC_xextend(n->b, ref); return; }
        if (n->op == RCC_N_COND) { RCC_xextend(n->b, ref); RCC_xextend(n->c, ref); return; }
        if (!ref && n->op != RCC_N_XARM) return;
        if (n->op == RCC_N_DEREF) { /* a pointer that was stored in a temporary does not keep it */
            for (e = n->a; e && (e->op == RCC_N_CAST || e->op == RCC_ADD); e = e->a) {}
            if (e && e->op == RCC_N_MEMBER && e->ty->kind == RCC_PTR) return;
        }
        if (n->op != RCC_N_ADDR && n->op != RCC_N_XARM && n->op != RCC_N_DEREF && n->op != RCC_N_CAST && n->op != RCC_N_MEMBER && n->op != RCC_ADD) return;
    }
}

/* Ends a declaration: destroys its temporaries except the extended ones. */
static void RCC_xendinit(RCC_State *S, RCC_Clean *m) {
    RCC_Clean *c, *keep = NULL, *next;
    RCC_Clean *all = S->x->fn.cl;
    for (c = all; c != m; c = c->up)
        if (c->depth == 2 && !c->ind && !c->flag) RCC_xbehind(S, m, RCC_adr(RCC_slotaddr(S, c->slot), c->off), c->ty);
    for (c = all; c != m; c = c->up) {
        S->x->fn.cl = c->up;
        if (c->depth != 2) RCC_xrunclean(S, c, 0);
    }
    for (c = all; c != m; c = c->up)
        if (c->depth == 2) { next = RCC_alloc(S, &S->tmp, sizeof *next); *next = *c; next->unw = next->lp = 0; next->up = keep; keep = next; }
    S->x->fn.cl = m;
    while (keep) { next = keep->up; keep->up = S->x->fn.cl; S->x->fn.cl = keep; keep->depth = 0; keep = next; }
}

/* ---- landing pads ---- */


/* Takes clean-ups that came after m out of force: which, or with NULL all that
   are only for exceptions. Landing pads made before still use the old chain, so
   those above get copied. */
static void RCC_xdrop(RCC_State *S, RCC_Clean *m, const RCC_Clean *which) {
    RCC_Fn *f = &S->x->fn;
    RCC_Clean *c = f->cl, *top = NULL, **pc = &top;
    int copy = 0;
    for (; c != m; c = c->up) if (which ? c == which : c->ehonly) copy = 1;
    if (!copy) return;
    for (c = f->cl; c != m; c = c->up) {
        if (which ? c == which : c->ehonly) continue;
        *pc = RCC_alloc(S, &S->tmp, sizeof **pc);
        **pc = *c;
        (*pc)->unw = (*pc)->lp = 0;
        (*pc)->unwdone = (*pc)->lpdone = 0;
        pc = &(*pc)->up;
    }
    *pc = m;
    f->cl = top;
}

static int RCC_xlpad(RCC_State *S, RCC_Clean *c) {
    RCC_Fn *f = &S->x->fn;
    if (!c->lp) {
        c->lp = RCC_newblk(S);
        RCC_GROW(S, f->lps, f->nlps, f->clps);
        f->lps[f->nlps++] = c;
    }
    return c->lp;
}

/* After each call: where does an exception go? */
static void RCC_xcalled(RCC_State *S, int noret) {
    RCC_Fn *f;
    RCC_Clean *c;
    int next, lp;
    if (!S->x || !S->x->c.sc) return;
    f = &S->x->fn;
    if (!f->ehon) return;
    { /* the call just made: to a function that does not throw? */
        const RCC_Ins *q = RCC_I(S->f->nins - 1);
        RCC_Decl *d = q->op == RCC_CALL && RCC_I(q->a)->op == RCC_ADDR && !RCC_I(q->a)->imm ? S->lsym[RCC_I(q->a)->a].decl : NULL;
        if (d && d->kind == RCC_D_FUNC && RCC_xnothrowfn(S, d)) return;
    }
    f->calls = 1;
    c = f->cl;
    if (!c) return;
    lp = RCC_xlpad(S, c);
    next = RCC_newblk(S);
    RCC_op(S, RCC_INVOKE, 0, 0, 0, 0);
    S->f->blk[S->cur].succ[0] = next;
    S->f->blk[S->cur].succ[1] = lp;
    S->cur = 0;
    RCC_start(S, next);
    (void)noret;
}

static int RCC_xunw(RCC_State *S, RCC_Clean *c) {
    RCC_Fn *f = &S->x->fn;
    if (!c->unw) {
        c->unw = RCC_newblk(S);
        RCC_GROW(S, f->lps, f->nlps, f->clps);
        f->lps[f->nlps++] = c;
    }
    return c->unw;
}

/* The number that the personality routine reports for a handler of type t. */
static int RCC_xehtype(RCC_State *S, RCC_Type *t) {
    struct RCC_XState *x = S->x;
    int i;
    for (i = 0; i < x->nety; i++) if (x->ety[i].t == t) return i + 1;
    if (x->nety == 8000) RCC_error(S, S->tok.loc, "too many exception handlers");
    RCC_GROW(S, x->ety, x->nety, x->cety);
    x->ety[i].t = t;
    x->ety[i].ti = t ? RCC_xtypeinfo(S, t, S->tok.loc) : NULL;
    x->ety[i].used = 0;
    return ++x->nety;
}

static void RCC_xterminate(RCC_State *S) { /* the handler may ask for the exception */
    RCC_Fn *f = &S->x->fn;
    f->cl = NULL;
    f->ehon = 0;
    RCC_xcallv(S, RCC_xruntime(S, "__cxa_begin_catch", "pp"), RCC_xval(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, f->excslot), 0, 0), S->t_voidp));
    RCC_xcallv(S, S->x->terminate, NULL);
    if (S->cur) RCC_genbuiltin(S, RCC_bnode(S, RCC_B_unreachable, NULL));
    f->ehon = 1;
}

/* Continues unwinding outside of c. */
static void RCC_xgoout(RCC_State *S, RCC_Clean *c) {
    RCC_Fn *f = &S->x->fn;
    RCC_Node *n;
    if (c) { RCC_jmp(S, RCC_xunw(S, c)); return; }
    if (f->nothrow) { RCC_xterminate(S); return; }
    f->cl = NULL;
    f->ehon = 0;
    n = RCC_xval(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, f->excslot), 0, 0), S->t_voidp);
    n->next = RCC_xval(S, RCC_load(S, RCC_I32, RCC_slotaddr(S, f->selslot), 0, 0), RCC_INT_T(S));
    RCC_xcallv(S, RCC_xruntime(S, "_Unwind_Resume", "npi"), n); /* the second argument is for the inliner */
    if (S->cur) RCC_genbuiltin(S, RCC_bnode(S, RCC_B_unreachable, NULL));
    f->ehon = 1;
}

/* Generates all landing pads, at the end of a function. */
static void RCC_xlandingpads(RCC_State *S) {
    RCC_Fn *f = &S->x->fn;
    int i, j, r2 = S->arch == RCC_X64 ? 2 : 1, a, b;
    RCC_Clean *term = NULL;
    if (!f->nlps) return;
    if (!f->excslot) { f->excslot = RCC_newslot(S, 8, 8); f->selslot = RCC_newslot(S, 4, 4); }
    for (i = 0; i < f->nlps; i++) {
        RCC_Clean *c = f->lps[i];
        if (c->lp && !c->lpdone) {
            c->lpdone = 1;
            RCC_start(S, c->lp);
            S->f->blk[c->lp].lpad = S->f->blk[c->lp].addrtaken = 1;
            a = RCC_param(S, RCC_I64, 0, 0xffff, 0);
            b = RCC_param(S, RCC_I32, r2, 0xffff, 0);
            RCC_store(S, RCC_I64, RCC_slotaddr(S, f->excslot), 0, a, 0);
            RCC_store(S, RCC_I32, RCC_slotaddr(S, f->selslot), 0, b, 0);
            RCC_jmp(S, RCC_xunw(S, c));
        }
        if (!c->unw || c->unwdone) continue;
        c->unwdone = 1;
        RCC_start(S, c->unw);
        f->cl = c->up;
        if (c->kind == RCC_CL_TERM) { RCC_xterminate(S); continue; }
        if (c->kind == RCC_CL_TRY) {
            for (j = 0; j < c->tr->n; j++) {
                int next;
                if (!c->tr->ty[j]) { RCC_jmp(S, c->tr->blk[j]); break; }
                next = RCC_newblk(S);
                RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, RCC_load(S, RCC_I32, RCC_slotaddr(S, f->selslot), 0, 0), RCC_iconst(S, RCC_I32, RCC_xehtype(S, c->tr->ty[j]))), c->tr->blk[j], next);
                RCC_start(S, next);
            }
            if (!S->cur) continue;
        } else {
            if (!term) { f->cl = NULL; term = RCC_xpush(S, RCC_CL_TERM); }
            f->cl = term; /* a destructor that throws now ends the program */
            RCC_xrunclean(S, c, 1);
            f->cl = c->up;
        }
        if (S->cur) RCC_xgoout(S, c->up);
    }
    f->cl = NULL;
}

/* The bytes to clear in an object of type t: an empty class owns none, as another member may share its address. */
static int64_t RCC_xclrsize(RCC_State *S, RCC_Type *t) { return RCC_xclsof(t) && RCC_xclsof(t)->empty ? 0 : RCC_sizeof(S, t); }

/* Clears an object of type t; pointers to data members in it become null. */
static void RCC_xclear(RCC_State *S, RCC_Adr d, RCC_Type *t, int64_t size) {
    int64_t i;
    RCC_Field *f;
    if (size) RCC_xzero(S, d, size);
    if (!RCC_xhasmp(t)) return;
    if (t->kind == RCC_ARRAY) {
        for (i = 0; i < t->len; i++) { RCC_Adr e = d; e.off += i * RCC_sizeof(S, t->base); RCC_xclear(S, e, t->base, 0); }
    } else if (!t->rec) RCC_store(S, RCC_I64, d.v, d.off, RCC_iconst(S, RCC_I64, -1), 0);
    else for (f = t->rec->fields; f; f = f->next) { RCC_Adr e = d; e.off += f->off; RCC_xclear(S, e, f->ty, 0); }
}

/* ---- nodes ---- */

static int RCC_xisvalue(const RCC_Node *n) { return RCC_isrec(n->ty) || n->ty->kind == RCC_ARRAY; }

static void RCC_xzero(RCC_State *S, RCC_Adr d, int64_t size) {
    int64_t o = 0;
    int k;
    static const uint8_t mt[] = {RCC_U8, RCC_U16, RCC_I32, RCC_I64};
    if (size > 64 || S->opt) { RCC_op(S, RCC_MZERO, 0, RCC_adrval(S, d), 0, size); return; }
    for (k = 3; k >= 0; k--)
        for (; size - o >= 1 << k; o += 1 << k) RCC_store(S, mt[k], d.v, d.off + o, RCC_iconst(S, k == 3 ? RCC_I64 : RCC_I32, 0), 0);
}

/* Constructs n elements of type t, starting at address v, each from init. */
static void RCC_xvecinit(RCC_State *S, int v, int cnt, RCC_Type *t, RCC_Node *init) {
    int64_t sz = RCC_sizeof(S, t);
    int s = RCC_newslot(S, 8, 8), e = RCC_newslot(S, 8, 8), top = RCC_newblk(S), body = RCC_newblk(S), end = RCC_newblk(S), p;
    RCC_Clean *m, *c;
    if ((init->op == RCC_N_XZERO && !RCC_xhasmp(t)) || (init->op == RCC_N_CONST && !init->u.i)) {
        RCC_Node *a = RCC_xval(S, v, S->t_voidp);
        a->next = RCC_num(S, RCC_INT_T(S), 0);
        a->next->next = RCC_xval(S, RCC_bin(S, RCC_MUL, RCC_I64, cnt, RCC_iconst(S, RCC_I64, sz)), S->t_size);
        RCC_xcallv(S, RCC_xruntime(S, "memset", "ppil"), a);
        return;
    }
    RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, v, 0);
    RCC_store(S, RCC_I64, RCC_slotaddr(S, e), 0, RCC_bin(S, RCC_ADD, RCC_I64, v, RCC_bin(S, RCC_MUL, RCC_I64, cnt, RCC_iconst(S, RCC_I64, sz))), 0);
    m = S->x->fn.cl;
    if (S->x->fn.ehon && RCC_xhasdtor(S, t)) {
        c = RCC_xpush(S, RCC_CL_VEC);
        c->slot = RCC_newslot(S, 8, 8);
        RCC_store(S, RCC_I64, RCC_slotaddr(S, c->slot), 0, v, 0);
        c->ind = c->ehonly = 1;
        c->nslot = s;
        c->ty = t;
    }
    RCC_jmp(S, top);
    RCC_start(S, top);
    p = RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0);
    RCC_br(S, RCC_bin(S, RCC_NE, RCC_I32, p, RCC_load(S, RCC_I64, RCC_slotaddr(S, e), 0, 0)), body, end);
    RCC_start(S, body);
    {
        RCC_Clean *k = S->x->fn.cl;
        RCC_xgeninto(S, init, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), 0));
        RCC_xpopclean(S, k);
    }
    if (S->cur) {
        RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_addk(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), sz), 0);
        RCC_jmp(S, top);
    }
    RCC_start(S, end);
    S->x->fn.cl = m;
}

/* Constructs the value n in place. */
static void RCC_xgeninto(RCC_State *S, RCC_Node *n, RCC_Adr d) {
    RCC_Type *t = n->ty;
    RCC_Node *e;
    int v;
    if (!S->cur) return;
    switch (n->op) {
    case RCC_N_XCTOR: {
        RCC_Decl *c = RCC_xvariant(S, n->u.d, 1);
        RCC_Node *self;
        if (n->sub) RCC_xclear(S, d, t, RCC_xclrsize(S, t));
        if (n->paren == 9) c = RCC_xvariant(S, n->u.d, 2); /* a base class */
        self = RCC_xval(S, RCC_adrval(S, d), RCC_xptr(S, t));
        self->next = n->b;
        RCC_xcallv(S, c, self);
        return;
    }
    case RCC_N_XAGG: {
        RCC_Clean *m = S->x->fn.cl;
        if (t->xk == RCC_XK_VEC && RCC_xvecok(S) && RCC_xgenvec(S, n, d)) return;
        if (n->sub) RCC_xzero(S, d, RCC_xclrsize(S, t));
        if (n->c) RCC_store(S, RCC_I64, RCC_slotaddr(S, (int)n->c->u.i), 0, RCC_adrval(S, d), 0);
        for (e = n->b; e; e = e->next) {
            RCC_Adr a = d;
            a.off += e->u.i;
            if (e->sub) { RCC_Field *bf = (RCC_Field *)(void *)e->c; RCC_xgenfld(S, e->a, a, e->ty, bf); }
            else RCC_xgeninto(S, e->a, a);
            if (e->next) RCC_xpushdtor(S, a, e->ty->ref ? RCC_INT_T(S) : e->ty, 1);
        }
        /* the elements now belong to the whole object; temporaries stay */
        RCC_xdrop(S, m, NULL);
        return;
    }
    case RCC_N_XZERO: RCC_xclear(S, d, t, RCC_xclrsize(S, t)); return;
    case RCC_N_XVEC: {
        RCC_Type *el;
        int cnt = RCC_xarraycount(t, &el);
        RCC_Node *init = n->b;
        while (init->op == RCC_N_XVEC) init = init->b;
        RCC_xvecinit(S, RCC_adrval(S, d), RCC_iconst(S, RCC_I64, cnt), RCC_xuq(S, el), init);
        return;
    }
    case RCC_N_XARM: {
        S->x->fn.cond++;
        RCC_xgeninto(S, n->a, d);
        S->x->fn.cond--;
        return;
    }
    case RCC_N_COND:
        if (RCC_xisvalue(n)) {
            int a = RCC_newblk(S), b = RCC_newblk(S), end = RCC_newblk(S);
            RCC_gencond(S, n->a, a, b);
            RCC_start(S, a);
            RCC_xgeninto(S, n->b, d);
            if (S->cur) RCC_jmp(S, end);
            RCC_start(S, b);
            RCC_xgeninto(S, n->c, d);
            if (S->cur) RCC_jmp(S, end);
            RCC_start(S, end);
            return;
        }
        break;
    case RCC_N_COMMA: if (RCC_xisvalue(n)) { RCC_gen(S, n->a); RCC_xgeninto(S, n->b, d); return; } break;
    case RCC_N_XLET:
        if (RCC_xisvalue(n)) { RCC_xgenlet(S, n); RCC_xgeninto(S, n->b, d); return; }
        break;
    case RCC_N_XFULL: RCC_xgeninto(S, n->a, d); return;
    case RCC_N_CALL:
        if (RCC_isrec(t)) {
            RCC_Pass p;
            RCC_passret(S, t, &p);
            if (p.ref) { S->calldest = RCC_adrval(S, d); RCC_gen(S, n); S->calldest = 0; return; }
        }
        break;
    }
    if (t->kind == RCC_VOID) { RCC_gen(S, n); return; }
    v = RCC_gen(S, n);
    if (S->cur) RCC_genstore(S, d, t, v);
}


/* The evaluator cannot read variables of the function around it. A constant
   one is copied into the function that is made for the evaluation. */
static int RCC_xconstlocal(RCC_State *S, RCC_Decl *d) {
    int64_t size = d->ty->ref ? 8 : RCC_sizeof(S, d->ty), i, k, n;
    int a = RCC_slotaddr(S, RCC_newslot(S, RCC_ALIGN(size, 8), 16));
    for (i = 0; i < size; i += n) {
        const RCC_CRel *r;
        uint64_t v = 0;
        for (r = d->crel; r && r->off != i; r = r->next) {}
        n = size - i < 8 ? size - i : 8;
        while (n & (n - 1)) n &= n - 1;
        for (k = 0; k < n; k++) v |= (uint64_t)(uint8_t)d->cbuf[i + k] << 8 * k;
        if (r) RCC_store(S, RCC_I64, a, i, RCC_leaf(S, RCC_ADDR, RCC_I64, r->d ? RCC_link(S, r->d) : r->link, r->add), 0);
        else RCC_store(S, n == 8 ? RCC_I64 : n == 4 ? RCC_I32 : n == 2 ? RCC_I16 : RCC_I8, a, i, RCC_iconst(S, n == 8 ? RCC_I64 : RCC_I32, n == 8 ? (int64_t)v : (int64_t)(int32_t)v), 0);
    }
    return a;
}

static int RCC_xgenaddr(RCC_State *S, RCC_Node *n, void *pa) {
    RCC_Adr *r = pa, a;
    int v;
    switch (n->op) {
    case RCC_N_XTEMP: {
        RCC_Clean *c;
        int slot, al = RCC_alignof(S, n->ty);
        if (n->u.i) { v = RCC_slotaddr(S, (int)n->u.i); *r = RCC_adr(al > 16 ? RCC_load(S, RCC_I64, v, 0, 0) : v, 0); return 1; }
        if (S->x->fn.svar && n->paren == 2) { /* lives as long as the static reference */
            RCC_Decl *d = RCC_xstatictemp(S, n->ty);
            RCC_xgeninto(S, n->a, RCC_declref(S, d));
            *r = RCC_declref(S, d);
            return 1;
        }
        slot = RCC_newslot(S, al > 16 ? 8 : RCC_sizeof(S, n->ty) + !RCC_sizeof(S, n->ty), al > 16 ? 8 : al);
        a = RCC_adr(RCC_slotaddr(S, slot), 0);
        if (al > 16) { v = RCC_xroom(S, RCC_sizeof(S, n->ty), al); RCC_store(S, RCC_I64, a.v, 0, v, 0); a.v = v; }
        RCC_xgeninto(S, n->a, a);
        n->u.i = slot;
        a = RCC_adr(RCC_slotaddr(S, slot), 0);
        if (al > 16) a.v = RCC_load(S, RCC_I64, a.v, 0, 0);
        if (S->cur && (c = RCC_xpushdtor(S, a, n->ty, 0)) != NULL) {
            c->depth = n->paren;
            if (S->x->fn.cond) {
                c->flag = RCC_xflag(S);
                RCC_store(S, RCC_I32, RCC_slotaddr(S, c->flag), 0, RCC_iconst(S, RCC_I32, 1), 0);
            }
        }
        *r = a;
        return 1;
    }
    case RCC_N_XARM:
        S->x->fn.cond++;
        *r = RCC_genaddr(S, n->a);
        S->x->fn.cond--;
        return 1;
    case RCC_N_XLET:
        RCC_xgenlet(S, n);
        *r = RCC_genaddr(S, n->b);
        return 1;
    case RCC_N_XFULL: *r = RCC_genaddr(S, n->a); return 1;
    case RCC_N_ASSIGN:
        if (RCC_isrec(n->ty)) return 0;
        v = RCC_gen(S, n->b);
        a = RCC_genaddr(S, n->a);
        RCC_genstore(S, a, n->ty, v);
        *r = a;
        return 1;
    case RCC_N_ASGOP:
        a = RCC_genaddr(S, n->a);
        n->c->u.r.val = 0;
        n->c->a = RCC_alloc(S, &S->tmp, sizeof a);
        memcpy(n->c->a, &a, sizeof a);
        RCC_genstore(S, a, n->ty, RCC_gen(S, n->b));
        *r = a;
        return 1;
    case RCC_N_COND:
        if (n->ty->kind == RCC_VOID || !n->sub2) return 0;
        *r = RCC_adr(RCC_gen(S, RCC_xaddr(S, n, NULL)), 0);
        return 1;
    case RCC_N_CAST: /* a value in memory */
        if (!RCC_xisvalue(n)) return 0;
        *r = RCC_adr(RCC_gen(S, n), 0);
        return 1;
    }
    if (n->op > RCC_N_EXT && RCC_xisvalue(n)) { *r = RCC_adr(RCC_gen(S, n), 0); return 1; }
    return 0;
}

static void RCC_xgenlet(RCC_State *S, RCC_Node *n) {
    RCC_Adr a = RCC_adr(RCC_slotaddr(S, (int)n->u.i), 0);
    RCC_xgeninto(S, n->a, a);
}

static void RCC_xgenfld(RCC_State *S, RCC_Node *n, RCC_Adr a, RCC_Type *t, RCC_Field *bf) {
    int v = RCC_gen(S, n);
    a.bf = bf;
    if (S->cur) RCC_genstore(S, a, t, v);
}

static int RCC_xgen(RCC_State *S, RCC_Node *n) {
    RCC_Adr a;
    int v, w;
    switch (n->op) {
    case RCC_N_XTEMP:
        a = RCC_genaddr(S, n);
        return RCC_genload(S, a, n->ty);
    case RCC_N_XCTOR: case RCC_N_XAGG: case RCC_N_XZERO: case RCC_N_XVEC:
        if (n->op == RCC_N_XZERO && !RCC_xisvalue(n)) return RCC_iconst(S, RCC_irty(S, n->ty), RCC_xhasmp(n->ty) ? -1 : 0);
        a = RCC_adr(RCC_xroom(S, RCC_sizeof(S, n->ty), RCC_alignof(S, n->ty)), 0);
        RCC_xgeninto(S, n, a);
        return a.v;
    case RCC_N_XARM:
        S->x->fn.cond++;
        v = RCC_gen(S, n->a);
        S->x->fn.cond--;
        return v;
    case RCC_N_XINIT:
        v = RCC_gen(S, n->a);
        RCC_xgeninto(S, n->b, RCC_adr(v, 0));
        return v;
    case RCC_N_XNEW: { /* a: slot with the pointer; b: value, or c: number of elements; next to it the clean-up */
        RCC_Clean *m = S->x->fn.cl, *c = NULL;
        RCC_Node *del = n->c;
        v = RCC_gen(S, n->a);
        if (del && S->x->fn.ehon) {
            c = RCC_xpush(S, RCC_CL_FREE);
            c->node = del;
            c->ehonly = 1;
        }
        if (n->b->op == RCC_N_XVEC && n->b->ty->kind == RCC_VOID) { /* the first ones from a, the others from b; c: how many */
            RCC_Node *q = n->b;
            RCC_Type *t = RCC_xuq(S, n->ty->base);
            int64_t k = q->a ? q->a->ty->len : 0;
            RCC_Clean *m1 = S->x->fn.cl;
            if (k) { RCC_xgeninto(S, q->a, RCC_adr(v, 0)); RCC_xpushdtor(S, RCC_adr(v, 0), q->a->ty, 1); }
            w = RCC_bin(S, RCC_SUB, RCC_I64, RCC_gen(S, q->c), RCC_iconst(S, RCC_I64, k));
            RCC_xvecinit(S, RCC_addk(S, v, k * RCC_sizeof(S, t)), w, t, q->b);
            RCC_xdrop(S, m1, NULL);
        } else RCC_xgeninto(S, n->b, RCC_adr(v, 0));
        if (c) RCC_xdrop(S, m, c);
        return RCC_gen(S, n->a);
    }
    case RCC_N_XLET:
        RCC_xgenlet(S, n);
        return S->cur ? RCC_gen(S, n->b) : 0;
    case RCC_N_XFULL: return RCC_xfullexpr(S, n->a);
    case RCC_N_XSIMD: return !RCC_xvecok(S) ? RCC_gen(S, n->b) : RCC_vecop(S, RCC_V_MASK, RCC_xlanety(S, n->a->ty), RCC_I32, RCC_xvecpart(S, n->a, 0, 16), 0, 0);
    case RCC_N_XAWAIT: RCC_xgenawait(S, n); return 0;
    case RCC_N_XDTOR:
        { RCC_Clean *m = S->x->fn.cl;
        if (n->c && S->x->fn.ehon) { RCC_Clean *k = RCC_xpush(S, RCC_CL_FREE); k->node = n->c; k->ehonly = 1; }
        v = RCC_gen(S, n->a);
        if (n->u.d) RCC_xcallv(S, RCC_xvariant(S, n->u.d, n->sub ? n->sub : 1), RCC_xval(S, v, n->a->ty));
        else if (n->b) { w = RCC_gen(S, n->b); RCC_xvecdtor(S, v, w, n->a->ty->base->uq); }
        else RCC_xdestroy(S, v, n->a->ty->base);
        S->x->fn.cl = m; }
        return 0;
    case RCC_N_XVCALL: {
        RCC_Decl *d = n->u.d;
        int64_t o = RCC_xvslot(S, d->sc->cls, d) * (int64_t)8;
        if (d->sp == RCC_SP_DTOR && n->sub) o += 8; /* the deleting destructor follows */
        v = RCC_load(S, RCC_I64, RCC_gen(S, n->a), 0, 0);
        return RCC_load(S, RCC_I64, v, o, 0);
    }
    case RCC_N_XMCALL: { /* a: object address (void *), b: the pointer to member in memory; yields the function, and stores the adjusted object in slot u.i */
        int obj = RCC_gen(S, n->a), p = RCC_gen(S, n->b), f, adj, t, vt, dir, end, s, vb, arm = S->arch == RCC_ARM64;
        s = RCC_slotaddr(S, RCC_newslot(S, 8, 8));
        f = RCC_load(S, RCC_I64, p, 0, 0);
        adj = RCC_load(S, RCC_I64, p, 8, 0);
        t = RCC_bin(S, RCC_ADD, RCC_I64, obj, arm ? RCC_bin(S, RCC_SAR, RCC_I64, adj, RCC_iconst(S, RCC_I32, 1)) : adj);
        RCC_store(S, RCC_I64, RCC_slotaddr(S, (int)n->u.i), 0, t, 0);
        vt = RCC_newblk(S); dir = RCC_newblk(S); end = RCC_newblk(S);
        vb = RCC_bin(S, RCC_AND, RCC_I64, arm ? adj : f, RCC_iconst(S, RCC_I64, 1));
        RCC_br(S, vb, vt, dir);
        RCC_start(S, vt);
        v = RCC_load(S, RCC_I64, RCC_load(S, RCC_I64, RCC_slotaddr(S, (int)n->u.i), 0, 0), 0, 0);
        v = RCC_load(S, RCC_I64, RCC_bin(S, RCC_ADD, RCC_I64, v, arm ? f : RCC_addk(S, f, -1)), 0, 0);
        RCC_store(S, RCC_I64, s, 0, v, 0);
        RCC_jmp(S, end);
        RCC_start(S, dir);
        RCC_store(S, RCC_I64, s, 0, f, 0);
        RCC_jmp(S, end);
        RCC_start(S, end);
        return RCC_load(S, RCC_I64, s, 0, 0);
    }
    case RCC_N_XCEVAL: { /* a copy that the constant evaluator recognizes */
        v = RCC_op(S, RCC_COPY, RCC_I32, RCC_iconst(S, RCC_I32, 0), 0, 0);
        RCC_I(v)->fl |= RCC_CEVAL;
        return v;
    }
    case RCC_N_XTHROW: return RCC_xgenthrow(S, n);
    case RCC_N_XOVL: RCC_error(S, n->loc, "an overloaded function cannot be used like this");
    }
    RCC_error(S, n->loc, "unexpected expression");
    return 0;
}
