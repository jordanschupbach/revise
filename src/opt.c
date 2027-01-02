/* The optimizer: runs over the IR of one function at -O1 and above.

   A value that turns out to equal another becomes a NOP whose operand names the
   replacement; RCC_find follows these. Passes that change code walk the blocks
   in reverse postorder (S->ord) and rebuild each block's instruction list, so
   new instructions can simply be appended to the current block. */

static int RCC_find(RCC_State *S, int v) {
    RCC_Ins *ins = S->f->ins;
    int r = v, n;
    while (ins[r].op == RCC_NOP && ins[r].a) r = ins[r].a;
    while (v != r) { n = ins[v].a; ins[v].a = r; v = n; }
    return r;
}

/* Calls fn on every value operand of v. */
static void RCC_each(RCC_State *S, int v, void (*fn)(RCC_State *, int *)) {
    RCC_Func *f = S->f;
    RCC_Ins *i = &f->ins[v];
    int k;
    if (i->op == RCC_PHI) {
        for (k = 0; k < i->c; k++) fn(S, &f->pool[i->b + k]);
        return;
    }
    if (i->a) fn(S, &i->a);
    if (i->op == RCC_CALL || i->op == RCC_RET) {
        for (k = 0; k < i->c; k++) fn(S, &f->arg[i->b + k].v);
        return;
    }
    if (i->b) fn(S, &i->b);
    if (i->c) fn(S, &i->c);
}

/* A constant index of a load or store becomes part of the displacement. */
static void RCC_foldindex(RCC_State *S, RCC_Ins *i) {
    int64_t d;
    if (!i->b || RCC_I(i->b)->op != RCC_ICONST) return;
    d = i->imm + (int64_t)((uint64_t)RCC_I(i->b)->imm << i->sc);
    if (d != (int32_t)d || RCC_I(i->b)->imm != (int32_t)RCC_I(i->b)->imm) return;
    i->imm = d;
    i->b = i->sc = 0;
}

static void RCC_mapop(RCC_State *S, int *p) { *p = RCC_find(S, *p); }
static void RCC_replace(RCC_State *S, int v, int by) {
    RCC_Ins *i = RCC_I(v);
    i->op = RCC_NOP;
    i->a = by;
    i->b = i->c = 0;
}

/* Moves an existing instruction to the end of the current block. */
static void RCC_keep(RCC_State *S, int v) {
    RCC_I(v)->next = 0;
    RCC_append(S, S->cur, v);
}

/* ---- control flow ---- */

/* The i-th successor of b, or NULL after the last; entries may be 0. */
static int *RCC_succ(RCC_Func *f, int b, int i) {
    RCC_Blk *k = &f->blk[b];
    if (i < 2) return &k->succ[i];
    return i - 2 < k->ntab ? &f->pool[k->tab + i - 2] : NULL;
}

/* The final destination of a jump to b: skips blocks that only jump. */
static int RCC_thread(RCC_Func *f, int b) {
    int n;
    for (n = 0; n < 8; n++) {
        RCC_Blk *k = &f->blk[b];
        int s = k->succ[0], v = k->first;
        while (v && f->ins[v].op == RCC_NOP) v = f->ins[v].next;
        if (!v || f->ins[v].op != RCC_JMP || k->addrtaken || s == b || f->ins[f->blk[s].first].op == RCC_PHI) break;
        b = s;
    }
    return b;
}

static int RCC_dominates(RCC_Func *f, int a, int b) {
    while (f->blk[b].rpo > f->blk[a].rpo) b = f->blk[b].idom;
    return a == b;
}

/* Adds block k, or the loop around it, to loop h. Returns the block to go on
   from, or 0 if it was in the loop already. */
static int RCC_joinloop(RCC_Func *f, int h, int k) {
    if (!f->blk[k].loop) { f->blk[k].loop = h; return k; }
    for (k = f->blk[k].loop; k != h && f->blk[k].up; k = f->blk[k].up) {}
    if (k == h) return 0;
    f->blk[k].up = h;
    return k;
}

/* Recomputes everything about the control flow graph: folds constant branches,
   drops unreachable blocks, joins straight-line code, and sets the block order,
   predecessors, dominators and loops. */
static void RCC_cfg(RCC_State *S, RCC_Func *f) {
    int *stk, *it, *mark, n = 0, sp = 0, b, i, j, k, m, *p, v, changed;
    int nb = f->nblk;
    stk = RCC_alloc(S, &S->tmp, (size_t)nb * 4 * sizeof *stk);
    it = stk + nb;
    mark = it + nb;
    S->ord = mark + nb;
    for (b = 0; b < nb; b++) f->blk[b].live = 0;
    stk[sp++] = f->entry;
    f->blk[f->entry].live = 1;
    while (sp) {
        b = stk[sp - 1];
        if (!it[b]) {
            RCC_Blk *q = &f->blk[b];
            RCC_Ins *t = RCC_I(q->last);
            for (i = 0; (p = RCC_succ(f, b, i)) != NULL; i++) if (*p) *p = RCC_thread(f, *p);
            if (t->op == RCC_BR) t->a = RCC_find(S, t->a);
            if (t->op == RCC_BR && (RCC_I(t->a)->op == RCC_ICONST || q->succ[0] == q->succ[1])) {
                if (!RCC_I(t->a)->imm) q->succ[0] = q->succ[1];
                q->succ[1] = t->a = 0;
                t->op = RCC_JMP;
            }
        }
        while ((p = RCC_succ(f, b, it[b])) != NULL && (!*p || f->blk[*p].live)) it[b]++;
        if (p) { f->blk[*p].live = 1; stk[sp++] = *p; }
        else { stk[nb - ++n] = b; sp--; }
    }
    /* the postorder was stored backwards at the end of stk, which cannot overlap
       the stack: together they never hold more than nb blocks */
    for (i = 0; i < n; i++) { S->ord[i] = stk[nb - n + i]; f->blk[S->ord[i]].rpo = 0; }
    memset(it, 0, (size_t)nb * sizeof *it);
    for (i = 0; i < n; i++)
        for (j = 0; (p = RCC_succ(f, S->ord[i], j)) != NULL; j++)
            if (*p && mark[*p] != S->ord[i]) { mark[*p] = S->ord[i]; it[*p]++; }
    /* it: number of predecessors; stk: where they go */
    m = 0;
    for (i = 0; i < n; i++) { stk[S->ord[i]] = m; m += it[S->ord[i]]; }
    m = RCC_poolget(S, m);
    for (i = 0; i < n; i++) stk[S->ord[i]] += m;
    memset(mark, 0, (size_t)nb * sizeof *mark);
    for (i = 0; i < n; i++)
        for (j = 0; (p = RCC_succ(f, S->ord[i], j)) != NULL; j++)
            if (*p && mark[*p] != S->ord[i]) { mark[*p] = S->ord[i]; f->pool[stk[*p]++] = S->ord[i]; }
    for (i = 0; i < n; i++) {
        RCC_Blk *q = &f->blk[b = S->ord[i]];
        int np = it[b], at = stk[b] - np;
        for (v = q->first; v && RCC_I(v)->op == RCC_PHI; v = RCC_I(v)->next) { /* operands follow the predecessors */
            int o = RCC_poolget(S, np);
            for (j = 0; j < np; j++) {
                for (k = 0; k < q->npred && f->pool[q->pred + k] != f->pool[at + j]; k++) {}
                f->pool[o + j] = f->pool[RCC_I(v)->b + k];
            }
            RCC_I(v)->b = o;
            RCC_I(v)->c = np;
        }
        q->pred = at;
        q->npred = np;
    }
    for (i = 0; i < n; i++) { /* join blocks with the only successor of their only predecessor */
        b = S->ord[i];
        if (!f->blk[b].live) continue;
        for (;;) {
            RCC_Blk *q = &f->blk[b], *s = &f->blk[q->succ[0]];
            if (RCC_I(q->last)->op != RCC_JMP || s->npred != 1 || s->addrtaken || q->succ[0] == b) break;
            k = q->succ[0];
            for (v = s->first; v; v = RCC_I(v)->next) {
                if (RCC_I(v)->op == RCC_PHI) RCC_replace(S, v, f->pool[RCC_I(v)->b]);
                RCC_I(v)->bb = b;
            }
            RCC_I(q->last)->op = RCC_NOP;
            RCC_I(q->last)->a = 0;
            RCC_I(q->last)->next = s->first;
            q->last = s->last;
            q->succ[0] = s->succ[0];
            q->succ[1] = s->succ[1];
            q->tab = s->tab;
            q->ntab = s->ntab;
            s->live = 0;
            for (j = 0; (p = RCC_succ(f, b, j)) != NULL; j++)
                for (m = 0; *p && m < f->blk[*p].npred; m++)
                    if (f->pool[f->blk[*p].pred + m] == k) f->pool[f->blk[*p].pred + m] = b;
        }
    }
    for (i = j = 0; i < n; i++)
        if (f->blk[S->ord[i]].live) {
            RCC_Blk *q = &f->blk[S->ord[j] = S->ord[i]];
            q->rpo = 2 * ++j; /* leaves room for loop preheaders */
            q->idom = q->loop = q->up = q->depth = 0;
        }
    S->nord = n = j;
    f->blk[f->entry].idom = f->entry;
    do {
        changed = 0;
        for (i = 1; i < n; i++) {
            RCC_Blk *q = &f->blk[S->ord[i]];
            for (k = j = 0; j < q->npred; j++) {
                int x = f->pool[q->pred + j];
                if (!f->blk[x].idom) continue;
                if (!k) { k = x; continue; }
                while (k != x) {
                    while (f->blk[k].rpo > f->blk[x].rpo) k = f->blk[k].idom;
                    while (f->blk[x].rpo > f->blk[k].rpo) x = f->blk[x].idom;
                }
            }
            if (q->idom != k) { q->idom = k; changed = 1; }
        }
    } while (changed);
    for (i = n - 1; i >= 0; i--) { /* loops, inner ones first; loop: the innermost header */
        RCC_Blk *q = &f->blk[b = S->ord[i]];
        for (sp = j = 0; j < q->npred; j++) {
            k = f->pool[q->pred + j];
            if (f->blk[k].rpo < q->rpo || !RCC_dominates(f, b, k)) continue;
            q->loop = b;
            if ((m = RCC_joinloop(f, b, k)) != 0) stk[sp++] = m;
        }
        while (sp) /* everything that reaches the end of the loop without passing the header */
            for (k = stk[--sp], j = 0; j < f->blk[k].npred; j++)
                if ((m = RCC_joinloop(f, b, f->pool[f->blk[k].pred + j])) != 0) stk[sp++] = m;
    }
    for (i = 0; i < n; i++) {
        RCC_Blk *q = &f->blk[S->ord[i]];
        if (q->loop == S->ord[i]) q->depth = q->up ? f->blk[q->up].depth + 1 : 1;
        else if (q->loop) q->depth = f->blk[q->loop].depth;
    }
    for (b = f->entry, k = 0; b; b = f->blk[b].next) { /* layout */
        while (f->blk[b].next && !f->blk[f->blk[b].next].live) f->blk[b].next = f->blk[f->blk[b].next].next;
        v = f->blk[b].npred == 1 ? f->pool[f->blk[b].pred] : b;
        if (RCC_I(f->blk[b].last)->op == RCC_SWITCH && v != b && v != k) { /* put a jump table right after its bounds check */
            f->blk[k].next = f->blk[b].next;
            f->blk[b].next = f->blk[v].next;
            f->blk[v].next = b;
            b = k;
        }
        f->tail = k = b;
    }
}

/* ---- dead code ---- */

static void RCC_count(RCC_State *S, int *p) {
    RCC_Ins *i = RCC_I(*p);
    if (!i->uses++ && !RCC_isleaf(i->op)) S->wl[S->nwl++] = *p;
}

/* Recounts all uses and removes instructions whose result nobody needs. */
static void RCC_dce(RCC_State *S, RCC_Func *f) {
    int i, v, next, n = 0, b;
    for (v = 0; v < f->nins; v++) f->ins[v].uses = 0;
    S->wl = RCC_alloc(S, &S->tmp, (size_t)f->nins * sizeof *S->wl);
    S->nwl = 0;
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next)
            if (f->ins[v].op >= RCC_PARAM || (f->ins[v].op == RCC_LOAD && f->ins[v].fl & RCC_VOL)) RCC_each(S, v, RCC_count);
    while (S->nwl) {
        v = S->wl[--S->nwl];
        if (f->ins[v].op < RCC_PARAM && !(f->ins[v].op == RCC_LOAD && f->ins[v].fl & RCC_VOL)) RCC_each(S, v, RCC_count);
    }
    for (b = f->entry; b; b = f->blk[b].next) {
        v = f->blk[b].first;
        f->blk[b].first = f->blk[b].last = 0;
        for (; v; v = next) {
            RCC_Ins *k = &f->ins[v];
            next = k->next;
            i = k->op >= RCC_PARAM || (k->op == RCC_LOAD && k->fl & RCC_VOL);
            if (k->op == RCC_NOP || (!i && !k->uses)) continue;
            k->next = 0;
            RCC_append(S, b, v);
            n++;
        }
    }
    f->size = n;
}

/* ---- memory to registers ---- */

static int RCC_mtsize(int mt) {
    static const uint8_t sz[] = {0, 1, 1, 2, 2, 4, 4, 8, 4, 8, 16, 16};
    return sz[mt];
}

/* What a load of type mt and result type ty yields when memory was last written
   from register value v. */
static int RCC_reload(RCC_State *S, int v, int mt, int ty) {
    static const uint8_t ext[] = {0, RCC_SX8, RCC_ZX8, RCC_SX16, RCC_ZX16};
    int t = RCC_valty(mt);
    if (RCC_I(v)->ty == RCC_I64 && t == RCC_I32) v = RCC_un(S, RCC_TRUNC, RCC_I32, v);
    if (RCC_I(v)->ty != t && RCC_isfp(t) != RCC_isfp(RCC_I(v)->ty)) v = RCC_un(S, RCC_BITCAST, t, v);
    if (mt <= RCC_U16) v = RCC_un(S, ext[mt], RCC_I32, v);
    if (ty == RCC_I64 && t == RCC_I32) v = RCC_un(S, mt == RCC_U32 ? RCC_ZX32 : RCC_SX32, RCC_I64, v);
    return v;
}

/* A promoted piece of a stack slot. Smaller parts of it may be accessed too;
   if some of these are in the upper half and none in the middle of 8 bytes,
   the halves become variables of their own, with the types in half. */
typedef struct RCC_Var { int64_t off; int size, ty, next; uint8_t hi, mid, pin, half[2]; } RCC_Var;

/* Notes that n bytes at off, relative to the variable, are used on their own. */
static void RCC_part(RCC_State *S, RCC_Var *x, int64_t off, int n, int ty) {
    int h = off >= 4;
    if (off < 4 && off + n > 4) x->mid = 1;
    if (h && !x->hi) x->hi = S->varchg = 1;
    if (n == 4 && !x->half[h]) x->half[h] = (uint8_t)ty;
}

/* Finds the variable for an access, or 0; with add, creates it. */
static int RCC_varat(RCC_State *S, int slot, int64_t off, int mt, int add) {
    RCC_SlotI *s = &S->f->slot[slot];
    int i, n = RCC_mtsize(mt), *p;
    RCC_Var w;
    for (i = s->var; i > 0; i = S->var[i].next) {
        RCC_Var *x = &S->var[i];
        if (off < x->off || off + n > x->off + x->size) continue;
        if (n == 16 && x->ty != mt) goto pin;
        if (n == x->size || (!add && x->size <= 8)) return i;
        if (x->size > 8) { if (x->ty == RCC_V128 && (off - x->off) % 8 + n <= 8) return i; goto pin; } /* or half of a vector, or less */
        if (x->size == 8) RCC_part(S, x, off - x->off, n, RCC_valty(mt));
        return i;
    }
    if (!add) return 0;
    memset(&w, 0, sizeof w);
    w.off = off;
    w.size = n;
    w.ty = RCC_valty(mt);
    if (off < 0 || off + n > s->size) goto pin;
    for (p = &s->var; *p > 0; ) {
        RCC_Var *x = &S->var[*p];
        if (off >= x->off + x->size || x->off >= off + n) { p = &x->next; continue; }
        if (x->off < off || x->off + x->size > off + n || mt == RCC_LD || (n == 16 && (x->off - off) % 8 + x->size > 8)) goto pin;
        if (n == 8) RCC_part(S, &w, x->off - off, x->size, x->ty); /* now a part of this one */
        *p = x->next;
    }
    S->varchg = 1;
    RCC_GROW(S, S->var, S->nvar, S->cvar);
    w.next = s->var;
    S->var[S->nvar] = w;
    return s->var = S->nvar++;
pin:
    s->var = -1;
    S->varchg = 1;
    return 0;
}

static void RCC_pinslot(RCC_State *S, int *p) { if (RCC_I(*p)->op == RCC_SLOT) S->f->slot[RCC_I(*p)->a].var = -1; }

/* A part of a block that is copied: where, relative to its start, and its type. */
typedef struct { int64_t off; int mt; } RCC_Piece;

/* Lists the variables in the bytes from off to off + size of a slot; with fill,
   also what is between them, with wide in pieces of 16 bytes: reading what was
   only just written in two halves as a whole is slow. Returns their number, or
   -1 if there are too many. */
static int RCC_pieces(RCC_State *S, int slot, int64_t off, int64_t size, int fill, int wide, RCC_Piece *p) {
    static const uint8_t mts[] = {0, RCC_U8, RCC_U16, 0, RCC_I32, 0, 0, 0, RCC_I64, 0, 0, 0, 0, 0, 0, 0, RCC_V128};
    int64_t o, e, end = off + size;
    int n = 0, i;
    for (o = off; o < end; o = e) {
        const RCC_Var *x = NULL;
        for (i = slot ? S->f->slot[slot].var : 0; i > 0; i = S->var[i].next)
            if (S->var[i].off + S->var[i].size > o && S->var[i].off < end && (!x || S->var[i].off < x->off)) x = &S->var[i];
        if (n == 32) return -1;
        if (x && (x->off <= o || !fill)) {
            if (x->off > o) o = x->off;
            e = x->off + x->size < end ? x->off + x->size : end;
            if (e - o != x->size && (e - o > 8 || !mts[e - o])) return -1;
            p[n].mt = e - o != x->size || (x->size < 4 && !RCC_isfp(x->ty)) ? mts[e - o] : x->ty;
        } else {
            if (!fill) break;
            for (i = wide ? 16 : 8; o % i || o + i > (x ? x->off : end); i /= 2) {}
            e = o + i;
            p[n].mt = mts[i];
        }
        p[n++].off = o - off;
    }
    return n;
}

/* Finds out which slots, or parts of them, can be variables. */
static void RCC_findvars(RCC_State *S, RCC_Func *f) {
    int o, v, next, k, n = 0, i, j, *cp;
    RCC_Piece p[32];
    cp = RCC_alloc(S, &S->tmp, (size_t)f->nins * sizeof *cp);
    for (o = 0; o < S->nord; o++)
        for (v = f->blk[S->ord[o]].first; v; v = next) {
            RCC_Ins *q = &f->ins[v];
            next = q->next;
            RCC_each(S, v, RCC_mapop);
            if (q->op == RCC_ADD && RCC_I(q->a)->op == RCC_SLOT && RCC_I(q->b)->op == RCC_ICONST) {
                RCC_Ins t = *q;
                if ((k = RCC_simplify(S, &t)) != 0) RCC_replace(S, v, k);
                q = &f->ins[v];
            }
            if (q->op == RCC_LOAD || q->op == RCC_STORE) RCC_foldindex(S, q);
            if ((q->op == RCC_LOAD || q->op == RCC_STORE) && RCC_I(q->a)->op == RCC_SLOT && !q->b && !(q->fl & RCC_VOL)) {
                RCC_Ins *a = RCC_I(q->a);
                if (f->slot[a->a].var >= 0) RCC_varat(S, a->a, a->imm + q->imm, q->mt, 1);
                if (q->op == RCC_STORE) RCC_pinslot(S, &q->c);
            } else if (q->op == RCC_MCOPY || (q->op == RCC_MZERO && RCC_I(q->a)->op == RCC_SLOT)) {
                cp[n++] = v;
            } else {
                RCC_each(S, v, RCC_pinslot);
                if (q->op == RCC_CALL && q->imm) f->slot[q->imm - 1].var = -1;
            }
        }
    do { /* copies make the same variables on both sides */
        S->varchg = 0;
        for (i = 0; i < n; i++) {
            const RCC_Ins *q = &f->ins[cp[i]], *a[2];
            a[0] = RCC_I(q->a);
            a[1] = RCC_I(q->op == RCC_MZERO ? q->a : q->b);
            for (j = 0; j < 2; j++) {
                const RCC_Ins *x = a[j], *y = a[!j];
                int other = y->op == RCC_SLOT && f->slot[y->a].var >= 0;
                if (x->op != RCC_SLOT || f->slot[x->a].var < 0) continue;
                k = q->imm > 256 ? -1 : RCC_pieces(S, x->a, x->imm, q->imm, !other, q->op == RCC_MCOPY && q->fl & RCC_WIDE, p);
                if (k < 0 || k > 16) { f->slot[x->a].var = -1; S->varchg = 1; continue; }
                if (other) x = y;
                while (k-- && f->slot[x->a].var >= 0) RCC_varat(S, x->a, x->imm + p[k].off, p[k].mt, 1);
            }
        }
    } while (S->varchg);
    for (k = 1; k < f->nslot; k++)
        for (i = f->slot[k].var; i > 0; i = S->var[i].next) {
            RCC_Var x = S->var[i];
            if (x.size != 8 || !x.hi || x.mid) continue;
            RCC_GROW(S, S->var, S->nvar, S->cvar);
            x.size = 4;
            x.hi = 0;
            for (j = 0; j < 2; j++) if (!x.half[j]) x.half[j] = RCC_I32;
            x.ty = x.half[0];
            S->var[i] = x;
            x.off += 4;
            x.ty = x.half[1];
            S->var[S->nvar] = x;
            S->var[i].next = S->nvar++;
        }
}

/* The current value of each variable in each block: a hash table. */
static int *RCC_defat(RCC_State *S, int b, int var) {
    int h;
    if (S->ndef * 2 >= S->cdef) {
        struct RCC_Def *old = S->def;
        int i, n = S->cdef;
        S->cdef = n ? n * 2 : 256;
        S->def = RCC_alloc(S, &S->tmp, (size_t)S->cdef * sizeof *S->def);
        for (i = 0; i < n; i++) if (old[i].b) { S->ndef--; *RCC_defat(S, old[i].b, old[i].var) = old[i].v; }
    }
    for (h = (int)(((uint32_t)b * 0x9e3779b1u ^ (uint32_t)var * 0x85ebca6bu) >> 7) & (S->cdef - 1); S->def[h].b; h = (h + 1) & (S->cdef - 1))
        if (S->def[h].b == b && S->def[h].var == var) return &S->def[h].v;
    S->ndef++;
    S->def[h].b = b;
    S->def[h].var = var;
    return &S->def[h].v;
}

static int RCC_newphi(RCC_State *S, int b, int ty, int var) {
    RCC_Ins t;
    int v;
    memset(&t, 0, sizeof t);
    t.op = RCC_PHI;
    t.ty = (uint8_t)ty;
    t.imm = var;
    t.next = S->f->blk[b].first;
    t.bb = b;
    v = RCC_newins(S, &t);
    if (!S->f->blk[b].last) S->f->blk[b].last = v;
    return S->f->blk[b].first = v;
}

/* If all operands of a phi are the same value, that is what it is. */
static int RCC_trivial(RCC_State *S, int v) {
    RCC_Func *f = S->f;
    RCC_Ins *i = &f->ins[v];
    int k, x = 0;
    for (k = 0; k < i->c; k++) {
        int o = f->pool[i->b + k] = RCC_find(S, f->pool[i->b + k]);
        if (o == v || o == x) continue;
        if (x) return 0;
        x = o;
    }
    if (!x) return 0;
    RCC_replace(S, v, x);
    return 1;
}

static int RCC_readvar(RCC_State *S, int var, int b);

static int RCC_fillphi(RCC_State *S, int v, int var, int b) {
    int n = S->f->blk[b].npred, o = RCC_poolget(S, n), k, x;
    for (k = 0; k < n; k++) S->f->pool[o + k] = 0;
    RCC_I(v)->b = o;
    for (k = 0; k < n; k++) {
        x = RCC_readvar(S, var, S->f->pool[S->f->blk[b].pred + k]);
        S->f->pool[o + k] = x;
    }
    RCC_I(v)->c = n;
    RCC_trivial(S, v);
    return RCC_find(S, v);
}

/* The value of var at the end of block b (or so far, in the current block). */
static int RCC_readvar(RCC_State *S, int var, int b) {
    RCC_Func *f = S->f;
    int v, k, n, at = b;
    for (;;) { /* straight up through single predecessors */
        v = *RCC_defat(S, at, var);
        if (v) { v = RCC_find(S, v); break; }
        n = f->blk[at].npred;
        for (k = 0; k < n && f->blk[f->pool[f->blk[at].pred + k]].sealed; k++) {}
        if (k < n) { /* a loop whose end has not been seen: complete the phi later */
            v = RCC_newphi(S, at, S->var[var].ty, var);
            RCC_GROW(S, S->phis, S->nphis, S->cphis);
            S->phis[S->nphis++] = v;
            break;
        }
        if (!n) { /* never written */
            RCC_Ins t;
            memset(&t, 0, sizeof t);
            t.op = RCC_FCONST;
            t.ty = (uint8_t)S->var[var].ty;
            if (t.ty == RCC_LD) t.a = RCC_ldconst(S, 0);
            v = RCC_isfp(t.ty) ? RCC_newins(S, &t) : RCC_iconst(S, t.ty, 0);
            break;
        }
        if (n > 1) {
            v = RCC_newphi(S, at, S->var[var].ty, var);
            *RCC_defat(S, at, var) = v;
            v = RCC_fillphi(S, v, var, at);
            break;
        }
        at = f->blk[at].pred ? f->pool[f->blk[at].pred] : 0;
    }
    *RCC_defat(S, at, var) = v;
    *RCC_defat(S, b, var) = v;
    return v;
}

/* The value of a register as an integer. */
static int RCC_asint(RCC_State *S, int v) {
    int ty = RCC_I(v)->ty;
    return RCC_isfp(ty) ? RCC_un(S, RCC_BITCAST, ty == RCC_F32 ? RCC_I32 : RCC_I64, v) : v;
}

/* Two halves as one value of type ty, and the other way round. */
static int RCC_join(RCC_State *S, int lo, int hi, int ty) {
    lo = RCC_un(S, RCC_ZX32, RCC_I64, RCC_asint(S, lo));
    hi = RCC_un(S, RCC_ZX32, RCC_I64, RCC_asint(S, hi));
    lo = RCC_bin(S, RCC_OR, RCC_I64, lo, RCC_bin(S, RCC_SHL, RCC_I64, hi, RCC_iconst(S, RCC_I32, 32)));
    return RCC_isfp(ty) ? RCC_un(S, RCC_BITCAST, ty, lo) : lo;
}

static int RCC_upper(RCC_State *S, int v, int bits) {
    v = RCC_asint(S, v);
    if (bits) v = RCC_bin(S, RCC_SHR, RCC_I(v)->ty, v, RCC_iconst(S, RCC_I32, bits));
    return RCC_I(v)->ty == RCC_I64 ? RCC_un(S, RCC_TRUNC, RCC_I32, v) : v;
}

/* Loads from address a, which may be in a variable. */
static int RCC_getvar(RCC_State *S, int a, int64_t off, int mt, int ty) {
    RCC_Ins *i = RCC_I(a);
    int k, x;
    if (i->op == RCC_SLOT && S->f->slot[i->a].var > 0) {
        off += i->imm;
        k = RCC_varat(S, i->a, off, mt, 0);
        if (!k) {
            a = RCC_slotaddr(S, i->a);
            x = RCC_getvar(S, a, off, RCC_I32, RCC_I32);
            return RCC_join(S, x, RCC_getvar(S, a, off + 4, RCC_I32, RCC_I32), ty);
        }
        if (S->var[k].pin) return RCC_load(S, mt, RCC_slotaddr(S, i->a), off, 0);
        x = RCC_readvar(S, k, S->cur);
        if (S->var[k].size == 16 && RCC_mtsize(mt) < 16) { /* part of a vector */
            int n = RCC_mtsize(mt), o = (int)(off - S->var[k].off);
            x = RCC_vecop(S, RCC_V_LANE, n == 8 ? RCC_F64 : RCC_F32, n == 8 ? RCC_F64 : RCC_F32, x, 0, n == 8 ? o / 8 : o / 4);
            return RCC_reload(S, o & 3 ? RCC_upper(S, x, (o & 3) * 8) : x, mt, ty);
        }
        if (S->var[k].size != RCC_mtsize(mt)) x = RCC_upper(S, x, (int)(off - S->var[k].off) * 8);
        return RCC_reload(S, x, mt, ty);
    }
    return RCC_load(S, mt, a, off, 0);
}

static void RCC_setvar(RCC_State *S, int a, int64_t off, int mt, int x) {
    RCC_Ins *i = RCC_I(a);
    int k, ty, n = RCC_mtsize(mt), y;
    if (i->op == RCC_SLOT && S->f->slot[i->a].var > 0) {
        off += i->imm;
        k = RCC_varat(S, i->a, off, mt, 0);
        if (!k) {
            y = i->a; /* i may move */
            x = RCC_asint(S, x);
            RCC_setvar(S, RCC_slotaddr(S, y), off, RCC_I32, RCC_upper(S, x, 0));
            RCC_setvar(S, RCC_slotaddr(S, y), off + 4, RCC_I32, RCC_upper(S, x, 32));
            return;
        }
        ty = S->var[k].ty;
        if (S->var[k].pin) { RCC_store(S, mt, RCC_slotaddr(S, i->a), off, x, 0); return; }
        if (S->var[k].size != n) { /* replace some of its bits */
            int64_t m = (int64_t)(~(uint64_t)0 >> (64 - n * 8));
            int w = S->var[k].size >= 8 ? RCC_I64 : RCC_I32, sh = (int)(off - S->var[k].off) % 8 * 8, whole = 0, at = (int)(off - S->var[k].off) / 8;
            if (ty == RCC_V128) {
                whole = RCC_readvar(S, k, S->cur);
                if (n == 8) { x = RCC_vecop(S, RCC_V_INS, RCC_F64, ty, whole, RCC_reload(S, x, RCC_F64, RCC_F64), at); *RCC_defat(S, S->cur, k) = x; return; }
            }
            x = RCC_asint(S, x);
            if (w == RCC_I64 && RCC_I(x)->ty == RCC_I32) x = RCC_un(S, RCC_ZX32, w, x);
            if (w == RCC_I32 && RCC_I(x)->ty == RCC_I64) x = RCC_un(S, RCC_TRUNC, w, x);
            if (n < 4) x = RCC_bin(S, RCC_AND, w, x, RCC_iconst(S, w, m));
            if (sh) x = RCC_bin(S, RCC_SHL, w, x, RCC_iconst(S, RCC_I32, sh));
            y = RCC_bin(S, RCC_AND, w, RCC_asint(S, whole ? RCC_vecop(S, RCC_V_LANE, RCC_F64, RCC_F64, whole, 0, at) : RCC_readvar(S, k, S->cur)), RCC_iconst(S, w, (int64_t)~((uint64_t)m << sh)));
            x = RCC_bin(S, RCC_OR, w, x, y);
            if (whole) x = RCC_vecop(S, RCC_V_INS, RCC_F64, ty, whole, RCC_un(S, RCC_BITCAST, RCC_F64, x), at);
        }
        if (RCC_I(x)->ty != ty) x = RCC_reload(S, x, ty, ty);
        *RCC_defat(S, S->cur, k) = x;
        return;
    }
    RCC_store(S, mt, a, off, x, 0);
}

/* With plain, only copies are expanded. */
static void RCC_mem2reg(RCC_State *S, RCC_Func *f, int plain) {
    int o, b, v, next, k, n, x, changed, in = 0;
    RCC_Piece p[32];
    S->nvar = 1;
    S->ndef = S->cdef = S->nphis = 0;
    S->def = NULL;
    for (k = 1; k < f->nslot; k++) f->slot[k].var = -plain;
    for (o = 0; o < S->nord; o++) f->blk[S->ord[o]].sealed = 0;
    RCC_findvars(S, f);
    RCC_EXT_PROMOTE(S, f)
    for (o = 0; o < S->nord; o++) {
        S->cur = b = S->ord[o];
        v = f->blk[b].first;
        f->blk[b].first = f->blk[b].last = 0;
        for (; v; v = next) {
            RCC_Ins *i = &f->ins[v], t;
            next = i->next;
            if (i->op == RCC_NOP) continue;
            if (!in && i->op != RCC_PARAM) /* parameters passed on the stack are read once, up front */
                for (in = k = 1; k < f->nslot; k++)
                    if (f->slot[k].fixed)
                        for (x = f->slot[k].var; x > 0; x = S->var[x].next) {
                            static const uint8_t mts[] = {0, RCC_U8, RCC_U16, 0, RCC_I32};
                            int ty = S->var[x].ty;
                            if (S->var[x].pin) continue;
                            n = RCC_load(S, S->var[x].size <= 4 && ty == RCC_I32 ? mts[S->var[x].size] : ty, RCC_slotaddr(S, k), S->var[x].off, 0);
                            *RCC_defat(S, b, x) = n;
                        }
            RCC_each(S, v, RCC_mapop);
            t = f->ins[v];
            k = RCC_I(t.a)->op == RCC_SLOT ? RCC_I(t.a)->a : 0;
            if ((t.op == RCC_LOAD || t.op == RCC_STORE) && k && f->slot[k].var > 0) {
                x = 0;
                if (t.op == RCC_LOAD) x = RCC_getvar(S, t.a, t.imm, t.mt, t.ty);
                else RCC_setvar(S, t.a, t.imm, t.mt, t.c);
                RCC_replace(S, v, x);
                continue;
            }
            if (t.op == RCC_MCOPY || t.op == RCC_MZERO) {
                int s = t.op == RCC_MCOPY && RCC_I(t.b)->op == RCC_SLOT ? RCC_I(t.b)->a : 0;
                if (k && f->slot[k].var < 0) k = 0;
                if (s && f->slot[s].var < 0) s = 0;
                if (k || s || t.imm <= (t.op == RCC_MCOPY ? 64 : 32)) {
                    n = RCC_pieces(S, k ? k : s, k ? RCC_I(t.a)->imm : s ? RCC_I(t.b)->imm : 0, t.imm, !k && !s, t.op == RCC_MCOPY && t.fl & RCC_WIDE, p);
                    for (k = 0; k < n; k++) {
                        int ty = RCC_valty(p[k].mt);
                        if (t.op == RCC_MCOPY) x = RCC_getvar(S, t.b, p[k].off, p[k].mt, ty);
                        else if (ty == RCC_LD) x = RCC_leaf(S, RCC_FCONST, RCC_LD, RCC_ldconst(S, 0), 0);
                        else if (ty == RCC_V128) x = RCC_veck(S, 0);
                        else x = RCC_iconst(S, RCC_mtsize(p[k].mt) == 8 ? RCC_I64 : RCC_I32, 0);
                        RCC_setvar(S, t.a, p[k].off, p[k].mt, x);
                    }
                    RCC_replace(S, v, 0);
                    continue;
                }
            }
            RCC_keep(S, v);
        }
        f->blk[b].sealed = 1;
    }
    for (k = 0; k < S->nphis; k++) RCC_fillphi(S, S->phis[k], (int)RCC_I(S->phis[k])->imm, RCC_I(S->phis[k])->bb);
    do {
        changed = 0;
        for (o = 0; o < S->nord; o++)
            for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next)
                if (f->ins[v].op == RCC_PHI) changed |= RCC_trivial(S, v);
                else if (f->ins[v].op != RCC_NOP) break;
    } while (changed);
}

/* ---- aliasing ---- */

/* The object that an address points into: the leaf that names it, 0 if it is
   not known to be derived from one, -1 if the expression is too deep to tell. */
static int RCC_root(RCC_State *S, int v, int depth) {
    RCC_Ins *i = RCC_I(v = RCC_find(S, v));
    int r;
    if (i->op == RCC_SLOT || i->op == RCC_ADDR || i->op == RCC_OUTARG) return v;
    if (i->op == RCC_COPY) return RCC_root(S, i->a, depth);
    if (i->op != RCC_ADD && i->op != RCC_SUB && i->op != RCC_LEA) return 0;
    if (depth > 6) return -1;
    r = RCC_root(S, i->a, depth + 1);
    return r || !i->b ? r : RCC_root(S, i->b, depth + 1);
}

static void RCC_escape(RCC_State *S, int *p) {
    int r = RCC_root(S, *p, 0);
    if (r < 0) S->allesc = 1;
    else if (RCC_I(r)->op == RCC_SLOT) S->f->slot[RCC_I(r)->a].esc = 1;
}

typedef struct { int a, b, v; uint8_t sc, mt, loaded; int64_t imm, size; } RCC_Avail;

/* Finds the slots whose address may be known to someone else. */
static void RCC_escapes(RCC_State *S, RCC_Func *f) {
    int o, v;
    S->allesc = 0;
    for (v = 1; v < f->nslot; v++) f->slot[v].esc = 0;
    for (o = 0; o < S->nord; o++)
        for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v];
            switch (i->op) {
            case RCC_LOAD: case RCC_MZERO: case RCC_MCOPY: break;
            case RCC_ADD: case RCC_SUB: case RCC_LEA: /* derived addresses are tracked, if there is only one */
                if (i->b && RCC_root(S, i->a, 0) && RCC_root(S, i->b, 0)) { RCC_escape(S, &i->a); RCC_escape(S, &i->b); }
                if (RCC_root(S, v, 0) < 0) { RCC_escape(S, &i->a); if (i->b) RCC_escape(S, &i->b); }
                break;
            case RCC_STORE: RCC_escape(S, &i->c); break;
            case RCC_CALL: if (i->imm) f->slot[i->imm - 1].esc = 1; /* it writes there */
                /* fall through */
            default: if (!RCC_iscmp(i->op)) RCC_each(S, v, RCC_escape);
            }
        }
}

/* Removes what is written to slots that nobody reads. */
static void RCC_deadstores(RCC_State *S, RCC_Func *f) {
    int o, v;
    RCC_escapes(S, f);
    if (S->allesc) return;
    for (o = 0; o < S->nord; o++)
        for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v];
            if (i->op == RCC_LOAD) RCC_escape(S, &i->a);
            if ((i->op == RCC_LOAD || i->op == RCC_MCOPY) && i->b) RCC_escape(S, &i->b);
        }
    for (o = 0; o < S->nord && !S->allesc; o++)
        for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next) {
            const RCC_Ins *i = &f->ins[v];
            int r;
            if ((i->op != RCC_STORE && i->op != RCC_MCOPY && i->op != RCC_MZERO) || i->fl & RCC_VOL) continue;
            r = RCC_root(S, i->a, 0);
            if (r > 0 && RCC_I(r)->op == RCC_SLOT && !f->slot[RCC_I(r)->a].esc) RCC_replace(S, v, 0);
        }
}

/* The object a memory access is in; either part
 of the address may be the pointer. */
static int RCC_object(RCC_State *S, const RCC_Avail *m) {
    int r = RCC_root(S, m->a, 0);
    return r || !m->b ? r : RCC_root(S, m->b, 0);
}

/* May code we cannot see touch the object r? */
static int RCC_shared(RCC_State *S, int r) {
    return r <= 0 || S->allesc || RCC_I(r)->op != RCC_SLOT || S->f->slot[RCC_I(r)->a].esc;
}


static void RCC_place(const RCC_Ins *i, RCC_Avail *m) {
    int block = i->op == RCC_MCOPY || i->op == RCC_MZERO;
    m->a = i->a;
    m->b = block ? 0 : i->b;
    m->sc = i->sc;
    m->mt = i->mt;
    m->imm = block ? 0 : i->imm;
    m->size = block ? i->imm : RCC_mtsize(i->mt);
}

static int RCC_mayalias(RCC_State *S, const RCC_Avail *x, const RCC_Avail *y) {
    RCC_Ins *a = RCC_I(x->a), *b = RCC_I(y->a);
    int64_t p = x->imm, q = y->imm;
    int r, s;
    if (x->a == y->a && x->b == y->b && x->sc == y->sc) return p < q + y->size && q < p + x->size;
    if (RCC_isleaf(a->op) && a->op == b->op && a->a == b->a && !x->b && !y->b) return p + a->imm < q + b->imm + y->size && q + b->imm < p + a->imm + x->size;
    r = RCC_object(S, x);
    s = RCC_object(S, y);
    if (r < 0 || s < 0) return 1;
    a = RCC_I(r);
    b = RCC_I(s);
    if (r && s) return a->op == b->op && (a->a == b->a || (a->op == RCC_ADDR && S->aliases));
    return (r ? RCC_shared(S, r) && a->op != RCC_OUTARG : !s || (RCC_shared(S, s) && b->op != RCC_OUTARG));
}

/* ---- arithmetic by constants ---- */

/* Expands a division into cheaper instructions; returns 0 if it cannot. */
static int RCC_divide(RCC_State *S, const RCC_Ins *t) {
    int ty = t->ty, w = ty == RCC_I32 ? 32 : 64, x = t->a, s, l, q, y, sgn = t->op == RCC_DIVS || t->op == RCC_REMS;
    int rem = t->op == RCC_REMS || t->op == RCC_REMU;
    int64_t d = RCC_I(t->b)->imm;
    uint64_t m, u;
#define RCC_K32(k) RCC_iconst(S, RCC_I32, k)
    if (RCC_I(t->b)->op != RCC_ICONST || !d) return 0;
    if (sgn) {
        u = d < 0 ? 0 - (uint64_t)d : (uint64_t)d;
        if (u == 1) return rem ? RCC_iconst(S, ty, 0) : RCC_un(S, RCC_NEG, ty, x);
        if ((l = RCC_log2(u)) > 0) { /* add d - 1 to negative numbers, then shift */
            y = RCC_bin(S, RCC_SHR, ty, RCC_bin(S, RCC_SAR, ty, x, RCC_K32(w - 1)), RCC_K32(w - l));
            q = RCC_bin(S, RCC_ADD, ty, x, y);
            if (rem) return RCC_bin(S, RCC_SUB, ty, RCC_bin(S, RCC_AND, ty, q, RCC_iconst(S, ty, (int64_t)(u - 1))), y);
            q = RCC_bin(S, RCC_SAR, ty, q, RCC_K32(l));
            return d < 0 ? RCC_un(S, RCC_NEG, ty, q) : q;
        }
        if (w == 64) return 0;
        for (l = 1; (uint64_t)1 << l < u; l++) {}
        m = ((uint64_t)1 << (31 + l)) / u + 1;
        if (S->quot[0] == x && S->quot[1] == t->b && S->quot[2] == S->cur && S->quot[3]) { q = S->quot[4]; goto have; }
        q = RCC_bin(S, RCC_MUL, RCC_I64, RCC_un(S, RCC_SX32, RCC_I64, x), RCC_iconst(S, RCC_I64, (int64_t)m));
        q = RCC_un(S, RCC_TRUNC, ty, RCC_bin(S, RCC_SAR, RCC_I64, q, RCC_K32(31 + l)));
        y = RCC_bin(S, RCC_SAR, ty, x, RCC_K32(31));
        q = d < 0 ? RCC_bin(S, RCC_SUB, ty, y, q) : RCC_bin(S, RCC_SUB, ty, q, y);
    } else {
        u = w == 32 ? (uint32_t)d : (uint64_t)d;
        if (w == 64 || u > 0x7fffffff) return 0;
        if (S->quot[0] == x && S->quot[1] == t->b && S->quot[2] == S->cur && !S->quot[3]) { q = S->quot[4]; goto have; }
        for (l = 1; (uint64_t)1 << l < u; l++) {}
        for (s = 0; s <= l; s++) { /* the smallest multiplier that is exact for 32 bits */
            m = (((uint64_t)1 << (32 + s)) + u - 1) / u;
            if (m * u - ((uint64_t)1 << (32 + s)) <= (uint64_t)1 << s) break;
        }
        x = RCC_un(S, RCC_ZX32, RCC_I64, x);
        q = RCC_bin(S, RCC_MUL, RCC_I64, x, RCC_iconst(S, RCC_I64, (int64_t)(m & 0xffffffff)));
        if (m >> 32) { q = RCC_bin(S, RCC_ADD, RCC_I64, x, RCC_bin(S, RCC_SHR, RCC_I64, q, RCC_K32(32))); s -= 32; }
        q = RCC_un(S, RCC_TRUNC, ty, RCC_bin(S, RCC_SHR, RCC_I64, q, RCC_K32(32 + s)));
        x = t->a;
    }
    /* x / d and x % d often come together */
    S->quot[0] = x;
    S->quot[1] = t->b;
    S->quot[2] = S->cur;
    S->quot[3] = sgn;
    S->quot[4] = q;
have:
    if (!rem) return q;
    return RCC_bin(S, RCC_SUB, ty, x, RCC_bin(S, RCC_MUL, ty, q, t->b));
#undef RCC_K32
}

/* ---- common subexpressions ---- */

#define RCC_NAVAIL 24
typedef struct { int n; RCC_Avail e[RCC_NAVAIL]; } RCC_MemState;

static void RCC_forget(RCC_State *S, RCC_MemState *m, const RCC_Avail *w) {
    int i, j;
    for (i = j = 0; i < m->n; i++)
        if (w ? !RCC_mayalias(S, &m->e[i], w) : !RCC_shared(S, RCC_object(S, &m->e[i]))) m->e[j++] = m->e[i];
    m->n = j;
}

static int RCC_sameplace(const RCC_Avail *x, const RCC_Avail *y) {
    return x->a == y->a && x->b == y->b && x->sc == y->sc && x->imm == y->imm && x->size == y->size;
}

static void RCC_remember(RCC_MemState *m, const RCC_Avail *e) {
    if (m->n == RCC_NAVAIL) memmove(m->e, m->e + 1, (size_t)--m->n * sizeof *m->e);
    m->e[m->n++] = *e;
}

/* Simplifies everything once more with all operands known, reuses values that
   were already computed, and forwards stored and loaded values to loads. */
static void RCC_gvn(RCC_State *S, RCC_Func *f) {
    int bits = 6, o, b, v, next, k, x, *tab;
    RCC_MemState m, **out;
    while (1 << bits < f->nins) bits++;
    tab = RCC_alloc(S, &S->tmp, sizeof *tab << bits);
    out = RCC_alloc(S, &S->tmp, (size_t)f->nblk * sizeof *out);
    for (v = 1; v < f->nins; v++) /* leaves may have been duplicated by inlining */
        if (RCC_isleaf(f->ins[v].op) && (f->ins[v].op != RCC_FCONST || f->ins[v].ty != RCC_LD)) {
            RCC_Ins *i = &f->ins[v];
            uint32_t h = ((uint32_t)i->imm * 31u + (uint32_t)(i->imm >> 32) + (uint32_t)i->a * 131u + i->op * 7u + i->ty) * 2654435769u >> (32 - bits);
            RCC_Ins *j = &f->ins[tab[h]];
            if (tab[h] && j->op == i->op && j->ty == i->ty && j->a == i->a && j->imm == i->imm) RCC_replace(S, v, tab[h]);
            else tab[h] = v;
        }
    memset(tab, 0, sizeof *tab << bits);
    S->quot[0] = 0;
    for (o = 0; o < S->nord; o++) {
        RCC_Blk *q;
        S->cur = b = S->ord[o];
        q = &f->blk[b];
        v = q->first;
        q->first = q->last = 0;
        m.n = 0; /* what memory is known to hold: what all predecessors agree on */
        if (q->npred && out[f->pool[q->pred]]) {
            m.n = out[f->pool[q->pred]]->n;
            memcpy(m.e, out[f->pool[q->pred]]->e, (size_t)m.n * sizeof *m.e);
            for (k = 1; k < q->npred && m.n; k++) {
                RCC_MemState *p = out[f->pool[q->pred + k]];
                int i, j, n = 0;
                if (!p) { m.n = 0; break; }
                for (i = 0; i < m.n; i++)
                    for (j = 0; j < p->n; j++)
                        if (RCC_sameplace(&m.e[i], &p->e[j]) && m.e[i].v == p->e[j].v && m.e[i].mt == p->e[j].mt) { m.e[n++] = m.e[i]; break; }
                m.n = n;
            }
        }
        for (; v; v = next) {
            RCC_Ins *i = &f->ins[v], t;
            next = i->next;
            if (i->op == RCC_NOP) continue;
            if (i->op == RCC_PHI) { if (!RCC_trivial(S, v)) RCC_keep(S, v); continue; }
            RCC_each(S, v, RCC_mapop);
            if (i->op < RCC_LOAD) {
                uint32_t h;
                t = *i;
                if (t.op == RCC_LEA) {
                    RCC_foldindex(S, &t);
                    if (!t.b) { t.op = RCC_ADD; k = RCC_iconst(S, RCC_I64, t.imm); t.b = k; t.imm = 0; }
                }
                x = RCC_simplify(S, &t);
                if (!x && t.op >= RCC_DIVS && t.op <= RCC_REMU) x = RCC_divide(S, &t);
                if (x) { RCC_replace(S, v, x); continue; }
                i = &f->ins[v];
                t.next = 0;
                *i = t;
                h = ((uint32_t)i->a * 0x9e3779b1u ^ (uint32_t)i->b * 0x85ebca6bu ^ (uint32_t)i->c * 0xc2b2ae35u ^ (uint32_t)i->imm * 31u ^ i->op * 0x27d4eb2fu ^ (i->mt + i->sc * 16u) * 77u) * 2654435769u >> (32 - bits);
                k = tab[h];
                if (k) {
                    RCC_Ins *j = &f->ins[k];
                    if (j->op == i->op && j->ty == i->ty && j->mt == i->mt && j->sc == i->sc && j->a == i->a && j->b == i->b && j->c == i->c && j->imm == i->imm && RCC_dominates(f, j->bb, b)) {
                        RCC_replace(S, v, k);
                        continue;
                    }
                }
                tab[h] = v;
                RCC_keep(S, v);
                continue;
            }
            if (i->op == RCC_LOAD || i->op == RCC_STORE || i->op == RCC_MCOPY || i->op == RCC_MZERO) {
                RCC_Avail e;
                if (i->op <= RCC_STORE) RCC_foldindex(S, i);
                RCC_place(i, &e);
                e.loaded = i->op == RCC_LOAD;
                e.v = e.loaded ? v : i->c;
                if (i->op == RCC_LOAD) {
                    if (i->fl & RCC_VOL) { RCC_keep(S, v); continue; }
                    for (k = 0; k < m.n && !(RCC_sameplace(&m.e[k], &e) && ((!m.e[k].loaded && (e.size < 16 || m.e[k].mt == e.mt)) || (m.e[k].mt == e.mt && RCC_I(m.e[k].v)->ty == i->ty))); k++) {}
                    if (k < m.n) {
                        int ty = i->ty;
                        x = m.e[k].v;
                        if (!m.e[k].loaded) x = RCC_reload(S, x, e.mt, ty);
                        RCC_replace(S, v, x);
                        continue;
                    }
                } else {
                    RCC_forget(S, &m, &e);
                }
                if (i->op <= RCC_STORE && !(i->fl & RCC_VOL)) RCC_remember(&m, &e);
            } else if (i->op == RCC_CALL || i->op == RCC_FENCE || i->op == RCC_ATOM) {
                RCC_forget(S, &m, NULL);
            } else if (i->op == RCC_BR && RCC_I(i->a)->op == RCC_NE && RCC_I(RCC_I(i->a)->b)->op == RCC_ICONST && !RCC_I(RCC_I(i->a)->b)->imm) {
                i->a = RCC_I(i->a)->a;
            }
            RCC_keep(S, v);
        }
        out[b] = RCC_alloc(S, &S->tmp, offsetof(RCC_MemState, e) + (size_t)m.n * sizeof *m.e);
        memcpy(out[b], &m, offsetof(RCC_MemState, e) + (size_t)m.n * sizeof *m.e);
    }
}

/* ---- addressing modes ---- */

/* Folds additions and small shifts into the addresses of loads and stores, and
   sums of three into LEA. The address of a global that is used with an index
   needs a register: it is computed once, by a copy that can move out of loops. */
static void RCC_address(RCC_State *S, RCC_Func *f) {
    int o, v, n, prev, base[64] = {0};
    for (o = 0; o < S->nord; o++) /* removed branches may have left phis with one operand */
        for (v = f->blk[S->ord[o]].first; v && f->ins[v].op <= RCC_PHI; v = f->ins[v].next)
            if (f->ins[v].op == RCC_PHI) RCC_trivial(S, v);
    for (o = 0; o < S->nord; o++)
        for (prev = 0, v = f->blk[S->ord[o]].first; v; prev = v, v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v], *a, *b;
            RCC_each(S, v, RCC_mapop);
            if (i->op == RCC_ADD && i->ty == RCC_I64 && S->arch == RCC_X64) { /* x + (y << k) + d */
                RCC_Ins t = *i;
                t.op = RCC_LEA;
                t.imm = t.b = 0;
                b = RCC_I(i->b);
                a = RCC_I(i->a);
                if (b->op == RCC_ICONST && b->imm == (int32_t)b->imm && a->op == RCC_ADD) { t.imm = b->imm; b = RCC_I(a->b); }
                else a = i;
                if (b->op == RCC_ICONST) continue;
                t.a = a->a;
                t.b = a->b;
                if (b->op != RCC_SHL) { t.a = a->b; t.b = a->a; b = RCC_I(a->a); }
                if (b->op == RCC_SHL && RCC_I(b->b)->op == RCC_ICONST && RCC_I(b->b)->imm <= 3) { t.sc = (uint8_t)RCC_I(b->b)->imm; t.b = b->a; }
                else if (!t.imm || RCC_isleaf(b->op)) continue;
                if (RCC_isleaf(RCC_I(t.b)->op)) continue;
                *i = t;
                continue;
            }
            if (i->op != RCC_LOAD && i->op != RCC_STORE) continue;
            if (i->op == RCC_STORE && i->mt <= RCC_U16) /* only the low bits matter */
                for (a = RCC_I(i->c); (a->op >= RCC_SX16 && a->op <= RCC_TRUNC) || (a->op >= RCC_SX8 && a->op <= RCC_ZX8 && i->mt <= RCC_U8); a = RCC_I(i->c)) i->c = a->a;
            for (;;) {
                int64_t d;
                a = RCC_I(i->a);
                if ((a->op != RCC_ADD && a->op != RCC_LEA) || a->ty != RCC_I64) break;
                b = RCC_I(a->b);
                if (a->op == RCC_ADD && b->op == RCC_ICONST) {
                    d = i->imm + b->imm;
                    if (b->imm != (int32_t)b->imm || d != (int32_t)d || !S->A->addr(i->b != 0, i->sc, d, RCC_mtsize(i->mt))) break;
                    i->imm = d;
                    i->a = a->a;
                    continue;
                }
                if (i->b) break;
                if (a->op == RCC_LEA) {
                    d = i->imm + a->imm;
                    if (d != (int32_t)d || !S->A->addr(a->b != 0, a->sc, d, RCC_mtsize(i->mt))) break;
                    i->imm = d;
                    i->b = a->b;
                    i->sc = a->sc;
                    i->a = a->a;
                    continue;
                }
                if (RCC_isleaf(b->op) && !RCC_isleaf(RCC_I(a->a)->op)) { n = a->a; a->a = a->b; a->b = n; b = RCC_I(n); }
                if (RCC_I(a->a)->op == RCC_SHL && b->op != RCC_SHL) { n = a->a; a->a = a->b; a->b = n; b = RCC_I(n); }
                if (b->op == RCC_SHL && RCC_I(b->b)->op == RCC_ICONST && RCC_I(b->b)->imm <= 3 && !RCC_isleaf(RCC_I(b->a)->op) &&
                    S->A->addr(1, (int)RCC_I(b->b)->imm, i->imm, RCC_mtsize(i->mt))) {
                    i->sc = (uint8_t)RCC_I(b->b)->imm;
                    i->b = b->a;
                } else if (!RCC_isleaf(b->op) && S->A->addr(1, 0, i->imm, RCC_mtsize(i->mt))) {
                    i->sc = 0;
                    i->b = a->b;
                } else {
                    break;
                }
                i->a = a->a;
            }
            if (!i->b || RCC_I(i->a)->op != RCC_ADDR) continue;
            n = base[i->a & 63];
            if (!n || RCC_I(n)->a != i->a || !RCC_dominates(f, RCC_I(n)->bb, S->ord[o])) {
                RCC_Ins t;
                memset(&t, 0, sizeof t);
                t.op = RCC_COPY;
                t.ty = RCC_I64;
                t.a = i->a;
                t.bb = S->ord[o];
                t.next = v;
                n = base[i->a & 63] = RCC_newins(S, &t);
                if (prev) RCC_I(prev)->next = n;
                else f->blk[S->ord[o]].first = n;
            }
            RCC_I(v)->a = n;
        }
}

/* ---- loop-invariant code ---- */

static int RCC_inloop(RCC_Func *f, int b, int h) {
    for (b = f->blk[b].loop; b && f->blk[b].depth > f->blk[h].depth; b = f->blk[b].up) {}
    return b == h;
}

/* Gives loop h a block of its own to run before it is entered. */
static int RCC_preheader(RCC_State *S, RCC_Func *f, int h) {
    int p = RCC_newblk(S), k, n = 0, v, in = 0, j, *s, b;
    RCC_Blk *q = &f->blk[h], *z = &f->blk[p];
    for (k = 0; k < q->npred; k++) {
        b = f->pool[q->pred + k];
        if (RCC_inloop(f, b, h)) continue;
        n++;
        for (j = 0; (s = RCC_succ(f, b, j)) != NULL; j++) if (*s == h) *s = p;
    }
    z->pred = RCC_poolget(S, n);
    for (k = j = 0; k < q->npred; k++)
        if (!RCC_inloop(f, f->pool[q->pred + k], h)) f->pool[z->pred + j++] = f->pool[q->pred + k];
    z->npred = n;
    for (v = q->first; v && RCC_I(v)->op == RCC_PHI; v = RCC_I(v)->next) {
        int x = n > 1 ? RCC_newphi(S, p, RCC_I(v)->ty, 0) : 0, o = RCC_poolget(S, n + q->npred);
        for (in = j = k = 0; k < q->npred; k++) {
            int y = f->pool[RCC_I(v)->b + k];
            if (RCC_inloop(f, f->pool[q->pred + k], h)) f->pool[o + n + ++in] = y;
            else f->pool[o + j++] = y;
        }
        f->pool[o + n] = x ? x : f->pool[o];
        if (x) { RCC_I(x)->b = o; RCC_I(x)->c = n; }
        RCC_I(v)->b = o + n;
        RCC_I(v)->c = in + 1;
    }
    for (k = in = 0, j = RCC_poolget(S, q->npred); k < q->npred; k++)
        if (RCC_inloop(f, f->pool[q->pred + k], h)) f->pool[j + ++in] = f->pool[q->pred + k];
    f->pool[j] = p;
    q->pred = j;
    q->npred = in + 1;
    z->succ[0] = h;
    z->live = 1;
    z->loop = q->up;
    z->depth = q->depth - 1;
    z->rpo = q->rpo - 1;
    z->idom = q->idom;
    q->idom = p;
    for (b = f->entry; f->blk[b].next != h; b = f->blk[b].next) {}
    f->blk[b].next = p;
    z->next = h;
    return p;
}

/* Can the load v move out of loop h? */
static int RCC_loadmoves(RCC_State *S, RCC_Func *f, int v, int h) {
    int o, w, b = f->ins[v].bb, j, *s, budget = 100;
    RCC_Avail x, y;
    RCC_place(&f->ins[v], &x);
    for (o = f->blk[h].rpo / 2 - 1; o < S->nord; o++) {
        int q = S->ord[o];
        if (!RCC_inloop(f, q, h)) continue;
        /* it must be certain to run once the loop is entered */
        if (!RCC_dominates(f, b, q))
            for (j = 0; (s = RCC_succ(f, q, j)) != NULL; j++) if (*s && (*s == h || !RCC_inloop(f, *s, h))) return 0;
        for (w = f->blk[q].first; w; w = f->ins[w].next) {
            RCC_Ins *i = &f->ins[w];
            if (!--budget) return 0;
            if (i->op == RCC_CALL || i->op == RCC_FENCE || i->op == RCC_ATOM) { if (RCC_shared(S, RCC_object(S, &x))) return 0; }
            else if (i->op == RCC_STORE || i->op == RCC_MCOPY || i->op == RCC_MZERO) {
                RCC_place(i, &y);
                if (RCC_mayalias(S, &x, &y)) return 0;
            }
        }
    }
    return 1;
}

static void RCC_licm(RCC_State *S, RCC_Func *f) {
    int o, b, v, next, h, to, last, n = f->nblk, *pre = RCC_alloc(S, &S->tmp, (size_t)n * 2 * sizeof *pre), *calls = pre + n, k;
    for (o = 0; f->hascall && o < S->nord; o++) /* loops with calls */
        for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next)
            if (f->ins[v].op == RCC_CALL) { for (h = f->blk[S->ord[o]].loop; h; h = f->blk[h].up) calls[h] = 1; break; }
    for (o = 0; o < S->nord; o++) {
        b = S->ord[o];
        if (!f->blk[b].loop) continue;
        for (last = 0, v = f->blk[b].first; v; v = next) {
            RCC_Ins *i = &f->ins[v];
            next = i->next;
            to = 0;
            if (i->op != RCC_NOP && i->op != RCC_PHI && i->op <= RCC_LOAD && !RCC_iscmp(i->op) && !(i->fl & RCC_VOL) &&
                !(i->op >= RCC_DIVS && i->op <= RCC_REMU && (f->ins[i->b].op != RCC_ICONST || !f->ins[i->b].imm || f->ins[i->b].imm == -1)))
                for (h = f->blk[b].loop; h && !f->blk[h].lpad; to = h, h = f->blk[h].up) {
                    if ((i->a && RCC_inloop(f, f->ins[i->a].bb, h)) || (i->b && RCC_inloop(f, f->ins[i->b].bb, h)) || (i->c && RCC_inloop(f, f->ins[i->c].bb, h))) break;
                    if (i->op == RCC_LOAD && !RCC_loadmoves(S, f, v, h)) break;
                    /* registers that survive calls are too rare for cheap things */
                    if (calls[h] && (i->op == RCC_COPY || (i->op >= RCC_SX8 && i->op <= RCC_TRUNC) || (i->op <= RCC_XOR && i->op != RCC_MUL && RCC_I(i->b)->op == RCC_ICONST))) break;
                }
            if (!to) { last = v; continue; }
            if (last) f->ins[last].next = next;
            else f->blk[b].first = next;
            if (!pre[to]) { k = RCC_preheader(S, f, to); pre[to] = k; }
            f->ins[v].next = 0;
            RCC_append(S, pre[to], v);
        }
    }
    for (b = 1; b < n; b++)
        if (pre[b]) { S->cur = pre[b]; RCC_jmp(S, b); }
}

/* ---- small improvements for the register allocator ---- */

static int RCC_opnds(RCC_State *S, int v, int *out, int max);

static void RCC_tidy(RCC_State *S, RCC_Func *f) {
    int b, v, next, k, n = 0, start, prev, changed = 0, ops[300], *pos, *first, *last, *at;
    pos = RCC_alloc(S, &S->tmp, ((size_t)f->nins * 3 + (size_t)f->size + 2) * sizeof *pos);
    first = pos + f->nins;
    last = first + f->nins;
    at = last + f->nins;
    for (b = f->entry; b; b = f->blk[b].next) /* loads can extend to 64 bits by themselves */
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v], *a = &f->ins[i->a];
            if ((i->op != RCC_SX32 && i->op != RCC_ZX32) || a->op != RCC_LOAD || a->mt != RCC_I32 || a->ty != RCC_I32 || a->uses != 1 || a->fl & RCC_VOL) continue;
            if (i->op == RCC_ZX32) a->mt = RCC_U32;
            a->ty = RCC_I64;
            a->uses = i->uses;
            k = i->a;
            RCC_replace(S, v, k);
            changed = 1;
        }
    if (changed)
        for (b = f->entry; b; b = f->blk[b].next)
            for (v = f->blk[b].first; v; v = f->ins[v].next) if (f->ins[v].op != RCC_NOP) RCC_each(S, v, RCC_mapop);
    /* Code like *p++ computes the next p before the last use of the old one, so
       that they need two registers. Move the addition down, but not between a
       call and the jump for when it throws, whose target may need the sum. */
    for (b = f->entry; b; b = f->blk[b].next) {
        start = n + 1;
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            at[pos[v] = ++n] = v;
            for (k = RCC_opnds(S, v, ops, 290); k--; last[ops[k]] = n) if (first[ops[k]] < start) first[ops[k]] = n;
        }
        for (prev = 0, v = f->blk[b].first; v; v = next) {
            RCC_Ins *i = &f->ins[v];
            next = i->next;
            k = i->op == RCC_ADD && f->ins[i->b].op == RCC_ICONST ? last[i->a] : 0;
            if (!pos[v] || k <= pos[v] || k == n || (first[v] >= start && first[v] <= k) || !pos[at[k]] || (k == n - 1 && f->ins[at[n]].op == RCC_INVOKE)) { prev = v; continue; }
            if (prev) f->ins[prev].next = next;
            else f->blk[b].first = next;
            i->next = f->ins[at[k]].next;
            f->ins[at[k]].next = v;
            pos[v] = 0; /* moved */
        }
    }
}

/* Are there slots now that only direct loads and stores use? Their address was
   in a variable or in another object before. */
static int RCC_morevars(RCC_State *S, RCC_Func *f) {
    int o, v;
    if (S->allesc) return 0;
    RCC_escapes(S, f);
    for (o = 0; o < S->nord; o++)
        for (v = f->blk[S->ord[o]].first; v; v = f->ins[v].next) {
            const RCC_Ins *i = &f->ins[v];
            int r;
            if (i->op != RCC_LOAD || i->b || i->fl & RCC_VOL) continue;
            r = RCC_find(S, i->a);
            if (RCC_I(r)->op == RCC_SLOT && !f->slot[RCC_I(r)->a].esc && f->slot[RCC_I(r)->a].var < 0) return 1;
        }
    return 0;
}

/* ---- driver ---- */

static void RCC_optimize(RCC_State *S, RCC_Func *f) {
    int v, plain = 0;
    const char *name;
    S->f = f;
    for (v = 1; v < f->nins; v++) {
        RCC_Ins *i = &f->ins[v];
        if (i->op == RCC_IGOTO) plain = 1;
        if (i->op != RCC_CALL || RCC_I(RCC_find(S, i->a))->op != RCC_ADDR) continue;
        /* calls that return twice need all variables in memory */
        name = S->lsym[RCC_I(RCC_find(S, i->a))->a].name;
        if (strstr(name, "setjmp") || strstr(name, "vfork")) plain = f->twice = 1;
    }
    RCC_cfg(S, f);
    RCC_mem2reg(S, f, plain);
    if (!plain) {
        RCC_escapes(S, f);
        RCC_gvn(S, f);
        RCC_cfg(S, f);
        if (RCC_morevars(S, f)) {
            RCC_mem2reg(S, f, 0);
            RCC_escapes(S, f);
            RCC_gvn(S, f);
            RCC_cfg(S, f);
        }
        RCC_address(S, f);

        RCC_deadstores(S, f);
        RCC_licm(S, f);
    }
    RCC_dce(S, f);
    if (!plain) RCC_tidy(S, f);
    if (plain || f->asmloc) f->size = 0;
    S->cur = 0;
    S->f = NULL;
}

/* ---- inlining ---- */

typedef struct { int v, b, s, p, a; } RCC_Graft;

/* Appends the code of function c to S->f. Every index in the copy is the old
   one plus a constant, which goes to *at. */
static void RCC_graft(RCC_State *S, const RCC_Func *c, RCC_Graft *at) {
    RCC_Func *f = S->f;
    int i, v, b, vb = at->v = f->nins - 1, bb = at->b = f->nblk - 1, sb = at->s = f->nslot - 1, pb = at->p = f->npool, ab = at->a = f->narg;
#define RCC_COPYARR(arr, n, cap, cnt) \
    while (f->n + (cnt) + 1 > f->cap) f->arr = RCC_grow(S, f->arr, &f->cap, sizeof *f->arr); \
    if (cnt) memcpy(f->arr + f->n, c->arr + (c->n - (cnt)), (size_t)(cnt) * sizeof *f->arr); \
    f->n += (cnt)
    RCC_COPYARR(ins, nins, cins, c->nins - 1);
    RCC_COPYARR(blk, nblk, cblk, c->nblk - 1);
    RCC_COPYARR(slot, nslot, cslot, c->nslot - 1);
    RCC_COPYARR(pool, npool, cpool, c->npool);
    RCC_COPYARR(arg, narg, carg, c->narg);
#undef RCC_COPYARR
    for (i = 1; i < c->nslot; i++) if (f->slot[sb + i].leaf) f->slot[sb + i].leaf += vb;
    for (i = 1; i < c->narg; i++) if (f->arg[ab + i].v) f->arg[ab + i].v += vb;
    for (v = 1; v < c->nins; v++) {
        RCC_Ins *q = &f->ins[vb + v];
        if (q->next) q->next += vb;
        if (q->bb) q->bb += bb;
        q->fl &= (uint8_t)~RCC_FOLDED;
        switch (q->op) {
        case RCC_ICONST: case RCC_FCONST: case RCC_ADDR: case RCC_OUTARG: case RCC_PARAM: break;
        case RCC_SLOT: q->a += sb; break;
        case RCC_CALL:
            q->a += vb;
            if (q->imm) q->imm += sb;
            /* fall through */
        case RCC_RET: q->b += ab; break;
        case RCC_PHI:
            for (i = 0; i < q->c; i++) f->pool[pb + q->b + i] += vb;
            q->b += pb;
            break;
        default:
            if (q->a) q->a += vb;
            if (q->b) q->b += vb;
            if (q->c) q->c += vb;
        }
    }
    for (b = 1; b < c->nblk; b++) {
        RCC_Blk *q = &f->blk[bb + b];
        if (q->first) { q->first += vb; q->last += vb; }
        if (q->next) q->next += bb;
        for (i = 0; i < 2; i++) if (q->succ[i]) q->succ[i] += bb;
        q->tab += pb;
        q->pred += pb;
        if (!q->live) { q->npred = q->ntab = 0; continue; }
        for (i = 0; i < q->ntab; i++) f->pool[q->tab + i] += bb;
        for (i = 0; i < q->npred; i++) f->pool[q->pred + i] += bb;
    }
}

/* Replaces a call to d by a copy of its body. Returns 0 if it should not. */
static int RCC_try_inline(RCC_State *S, RCC_Decl *d, RCC_GArg *g, int n, RCC_Type *ret, int *res) {
    RCC_Func *c = d->fn, *f = S->f;
    RCC_PassState ps = {0, 0, 0};
    RCC_Pass r;
    RCC_Field *p = d->ty->params;
    RCC_Graft at;
    int vb, bb, sb, i, j, k, b, v, slot = 0, cont, np = 0, sret = 0;
    int max = d->forced & 1 ? 2000 : d->is_inline ? 30 : 8;
    for (; p; p = p->next) np++;
    if (!c->size || d->noinl || c->size > max + 2 * n || c->variadic || c->hasalloca || c->nlab || d == S->curfn || np != n || (n && d->ty->oldstyle) || f->nins > 40000) return 0;
    RCC_passret(S, ret, &r);
    if (r.ref && RCC_sretreg(S) < 0) ps.gp = 1;
    for (i = 0; i < n; i++) RCC_pass(S, g[i].ty, 0, &ps, &g[i].p);
    if (ret->kind != RCC_VOID) slot = RCC_newslot(S, RCC_ALIGN(RCC_sizeof(S, ret) + !RCC_sizeof(S, ret), (int64_t)8), RCC_alignof(S, ret) < 8 ? 8 : RCC_alignof(S, ret));
    if (slot) sret = RCC_slotaddr(S, slot);
    for (i = 0; i < n; i++) { /* structs are passed as copies */
        int64_t sz = RCC_sizeof(S, g[i].ty);
        if (RCC_isrec(g[i].ty)) {
            int s = RCC_newslot(S, RCC_ALIGN(sz + !sz, (int64_t)8), RCC_alignof(S, g[i].ty) < 8 ? 8 : RCC_alignof(S, g[i].ty));
            RCC_copy(S, RCC_adr(RCC_slotaddr(S, s), 0), RCC_adr(g[i].v, 0), sz, 0);
            g[i].v = RCC_slotaddr(S, s);
        } else if (g[i].p.ref) {
            int s = RCC_newslot(S, 16, 16);
            RCC_store(S, RCC_memty(S, g[i].ty), RCC_slotaddr(S, s), 0, g[i].v, 0);
            g[i].v = RCC_slotaddr(S, s);
        }
    }
    RCC_graft(S, c, &at);
    vb = at.v;
    bb = at.b;
    sb = at.s;
    for (v = 1; v < c->nins; v++) {
        RCC_Ins *q = &f->ins[vb + v];
        if (q->op != RCC_PARAM) continue;
        i = q->depth;
        q->op = RCC_NOP;
        if (i == 0xffff) q->a = sret;
        else if (!RCC_isrec(g[i].ty) || g[i].p.ref) q->a = g[i].v;
        else q->a = -i - 1; /* a piece of a struct: loaded below */
    }
    for (v = 1; v < c->nins; v++)
        if (f->ins[vb + v].op == RCC_NOP && f->ins[vb + v].a < 0) {
            i = -f->ins[vb + v].a - 1;
            k = RCC_load(S, c->ins[v].ty, g[i].v, c->ins[v].pad, 0);
            f->ins[vb + v].a = k;
        }
    for (i = 1; i < c->nslot; i++) { /* arguments that would be passed on the stack */
        RCC_SlotI *s = &f->slot[sb + i];
        if (!s->fixed) continue;
        s->fixed = 0;
        for (j = 0; j < n && g[j].p.stack != s->off; j++) {}
        if (j == n) continue;
        k = RCC_slotaddr(S, sb + i);
        if (g[j].p.ref) RCC_store(S, RCC_I64, k, 0, g[j].v, 0);
        else if (RCC_isrec(g[j].ty)) RCC_copy(S, RCC_adr(k, 0), RCC_adr(g[j].v, 0), RCC_sizeof(S, g[j].ty), 0);
        else RCC_store(S, RCC_memty(S, g[j].ty), k, 0, g[j].v, 0);
    }
    if (c->outsize > f->outsize) f->outsize = c->outsize;
    f->hascall |= c->hascall;
    RCC_jmp(S, bb + c->entry);
    f->blk[f->tail].next = bb + c->entry;
    f->tail = bb + c->tail;
    cont = RCC_newblk(S);
    for (b = 1; b < c->nblk; b++) {
        v = f->blk[bb + b].last;
        if (!c->blk[b].live || f->ins[v].op != RCC_RET || f->ins[v].fl & RCC_NORET) continue;
        j = f->ins[v].b;
        k = f->ins[v].c;
        RCC_replace(S, v, 0);
        S->cur = bb + b;
        if (!r.ref)
            for (i = 0; i < k; i++) {
                RCC_Arg *a = &f->arg[j + i];
                int mt = RCC_isrec(ret) ? r.p[i].ty : RCC_memty(S, ret);
                RCC_store(S, mt, RCC_slotaddr(S, slot), RCC_isrec(ret) ? r.p[i].off : 0, a->v, 0);
            }
        RCC_jmp(S, cont);
    }
    RCC_start(S, cont);
    *res = !slot ? 0 : RCC_isrec(ret) ? RCC_slotaddr(S, slot) : RCC_load(S, RCC_memty(S, ret), RCC_slotaddr(S, slot), 0, 0);
    return 1;
}
