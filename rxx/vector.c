/* GNU vector types: T __attribute__((vector_size(N))). libstdc++ builds <simd> on them.
   A vector is a struct of its elements, and an operation on it is one on every element. That
   is what the evaluation of constants sees, and what is left if the CPU has nothing better;
   otherwise RCC_xgenvec makes VEC instructions of it, for 16 bytes at a time. */

#define RCC_XVN(t) ((int)(t)->len)

static int RCC_xisvec(const RCC_Type *t) { return t->xk == RCC_XK_VEC && !t->ref; }

static RCC_Type *RCC_xvector(RCC_State *S, RCC_Type *el, int64_t bytes, uint32_t loc) {
    RCC_Type k = RCC_xkey(RCC_STRUCT), *t;
    int64_t sz;
    if (el->dep || bytes == -1) return RCC_xdeptype(S, RCC_XK_DEP);
    if ((!RCC_xisarith(el) && !el->isenum) || el->kind == RCC_BOOL || el->kind == RCC_LDOUBLE) RCC_error(S, loc, "no vector can have elements of type '%s'", RCC_xtystr(S, el));
    sz = RCC_sizeof(S, el);
    if (bytes < sz || bytes % sz || bytes & (bytes - 1) || bytes > 1 << 20) RCC_error(S, loc, "invalid size of a vector");
    k.xk = RCC_XK_VEC;
    k.base = el->uq;
    k.len = bytes / sz;
    t = RCC_xintern(S, &k);
    if (!t->rec) {
        RCC_Field *f = RCC_alloc(S, &S->perm, sizeof *f);
        t->rec = RCC_alloc(S, &S->perm, sizeof *t->rec);
        f->ty = RCC_xarray(S, t->base, t->len, NULL);
        f->bitw = -1;
        t->rec->fields = f;
        t->rec->size = bytes;
        t->rec->align = (int)bytes;
        t->rec->complete = 1;
    }
    return t;
}

/* t with a vector in the place of what it points to, returns and so on */
static RCC_Type *RCC_xvecof(RCC_State *S, RCC_Type *t, int64_t bytes, uint32_t loc) {
    if (t->ref) return RCC_xref(S, RCC_xvecof(S, t->base, bytes, loc), t->ref);
    if (RCC_xisptr(t)) return RCC_xqual(S, RCC_xptr(S, RCC_xvecof(S, t->base, bytes, loc)), t->quals);
    if (t->xk == RCC_XK_MEMPTR) return RCC_xqual(S, RCC_xmemptr(S, t->cls, RCC_xvecof(S, t->base, bytes, loc)), t->quals);
    if (t->kind == RCC_ARRAY) return RCC_xarray(S, RCC_xvecof(S, t->base, bytes, loc), t->len, t->args);
    if (t->kind == RCC_FUNC) return RCC_xfunc(S, RCC_xvecof(S, t->base, bytes, loc), t->params, t->variadic, t->fq, t->scoped);
    return RCC_xqual(S, RCC_xvector(S, t, bytes, loc), RCC_xcv(t));
}

/* The argument of vector_size; the current token is the '('. */
static void RCC_xvecsize(RCC_State *S, RCC_Decl *a) {
    RCC_expect(S, '(');
    a->vecsize = RCC_xconstexpr(S);
    if (S->x->cdep) a->vecsize = -1;
    else if (a->vecsize <= 0) RCC_error(S, S->tok.loc, "invalid size of a vector");
    RCC_expect(S, ')');
}

/* Element i of the vector in a slot. */
static RCC_Node *RCC_xvecelt(RCC_State *S, RCC_Type *t, int slot, int i) {
    RCC_Type *p = RCC_xptr(S, t->base);
    return RCC_xderef(S, RCC_xoffset(S, RCC_node(S, RCC_N_ADDR, p, RCC_slotnode(S, t, slot), NULL), i * RCC_sizeof(S, t->base), p), t->base, 1);
}

static int RCC_xvecslot(RCC_State *S, const RCC_Type *t) {
    int n = (int)RCC_sizeof(S, t);
    return S->f ? RCC_newslot(S, n < 8 ? 8 : n, n < 8 ? 8 : n > 16 ? 16 : n) : 0;
}

/* n, evaluated once into a slot, and then r */
static RCC_Node *RCC_xveclet(RCC_State *S, RCC_Node *n, int slot, RCC_Node *r) {
    r = RCC_node(S, RCC_N_XLET, r->ty, n, r);
    r->u.i = slot;
    return r;
}

/* Does n, the result of a comparison or of '?:', stand for a t with elements of the same size? */
static int RCC_xopaque(RCC_State *S, const RCC_Node *n, const RCC_Type *t) {
    const RCC_Type *f = n->ty;
    return n->op == RCC_N_XLET && n->sub == 7 && RCC_xisvec(t) && RCC_xisvec(f) && f->len == t->len && RCC_isflo(f->base) == RCC_isflo(t->base) && RCC_sizeof(S, f) == RCC_sizeof(S, t);
}

/* The vector of signed integers that a comparison of t gives. */
static RCC_Type *RCC_xvecmask(RCC_State *S, const RCC_Type *t, uint32_t loc) {
    int64_t n = RCC_sizeof(S, t->base);
    return RCC_xvector(S, &S->types[n == 1 ? RCC_SCHAR : n == 2 ? RCC_SHORT : n == 4 ? RCC_INT : S->longsize == 8 ? RCC_LONG : RCC_LLONG], RCC_sizeof(S, t), loc);
}

static RCC_Node *RCC_xvecagg(RCC_State *S, RCC_Node *l, RCC_Type *t) { return RCC_node(S, RCC_N_XAGG, t, NULL, l); }

/* ... which is the operation k on vectors in slots */
static RCC_Node *RCC_xsimd(RCC_State *S, RCC_Node *agg, int k, RCC_Node *a, RCC_Node *b, RCC_Node *c) {
    RCC_Node *n = agg->a = RCC_node(S, RCC_N_XSIMD, a->ty, a, b);
    n->c = c;
    n->u.i = k;
    return agg;
}

static void RCC_xvecadd(RCC_State *S, RCC_Agg *g, RCC_Type *t, int i, RCC_Node *v) { RCC_xelt(S, g, RCC_xscalar(S, v, t->base), t->base, i * RCC_sizeof(S, t->base), NULL); }

/* a k b, where at least one is a vector; b is NULL for the operators with one operand. */
static RCC_Node *RCC_xvecop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    int cmp = k == '<' || k == '>' || (k >= RCC_T_LE && k <= RCC_T_NE) || k == RCC_T_LAND || k == RCC_T_LOR || k == '!', i, s[2] = {0, 0}, opaque = cmp;
    RCC_Type *t = RCC_xisvec(a->ty) ? a->ty->uq : b->ty->uq, *r;
    RCC_Node *v[2], *e, *l = NULL;
    RCC_Agg g;
    v[0] = a;
    v[1] = b;
    if (!cmp) opaque = a->op == RCC_N_XLET && a->sub == 7 && (!b || (b->op == RCC_N_XLET && b->sub == 7)); /* what comes of comparisons only */
    if (!b && (k == '~') && RCC_isflo(t->base)) RCC_xbadops(S, k, a, NULL, loc);
    for (i = 0; i < 2 && v[i]; i++) {
        if (!RCC_xisvec(v[i]->ty)) { /* a number stands for a vector of it */
            if (!RCC_xisarith(v[i]->ty) && !(v[i]->ty->isenum && !v[i]->ty->scoped)) RCC_xbadops(S, k, a, b, loc);
            v[i] = RCC_xprval(S, RCC_xscalar(S, v[i], t->base), t->base);
        } else if (v[i]->ty->uq != t && ((k != RCC_T_SHL && k != RCC_T_SHR) || v[i]->ty->len != t->len)) RCC_xbadops(S, k, a, b, loc);
        s[i] = RCC_xvecslot(S, v[i]->ty);
    }
    r = cmp ? RCC_xvecmask(S, t, loc) : t;
    memset(&g, 0, sizeof g);
    g.tail = &l;
    for (i = 0; i < RCC_XVN(t); i++) {
        RCC_Node *x[2];
        int j;
        for (j = 0; j < 2 && v[j]; j++) x[j] = RCC_xisvec(v[j]->ty) ? RCC_xvecelt(S, v[j]->ty->uq, s[j], i) : RCC_slotnode(S, v[j]->ty->uq, s[j]);
        if (b) e = RCC_xbuiltinop(S, k, x[0], x[1], loc);
        else if (k == '!') e = RCC_xbuiltinop(S, RCC_T_EQ, x[0], RCC_xscalar(S, RCC_num(S, RCC_INT_T(S), 0), t->base), loc);
        else {
            e = RCC_xoperand(S, x[0]);
            e = RCC_node(S, k == '~' ? RCC_NOT : RCC_isflo(e->ty) ? RCC_FNEG : RCC_NEG, e->ty->uq, e, NULL);
        }
        if (cmp) e = RCC_node(S, RCC_NEG, RCC_INT_T(S), RCC_cast(S, e, RCC_INT_T(S)), NULL);
        RCC_xvecadd(S, &g, r, i, e);
    }
    e = RCC_xsimd(S, RCC_xvecagg(S, l, r), k, RCC_slotnode(S, v[0]->ty->uq, s[0]), b ? RCC_slotnode(S, v[1]->ty->uq, s[1]) : NULL, NULL);
    if (b) e = RCC_xveclet(S, v[1], s[1], e);
    e = RCC_xveclet(S, v[0], s[0], e);
    if (opaque) e->sub = 7;
    return e;
}

/* a k= b, and a++ if post */
static RCC_Node *RCC_xvecassign(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, int post, uint32_t loc) {
    RCC_Type *t = a->ty->uq, *p = RCC_xptr(S, a->ty);
    int sa = S->f ? RCC_newslot(S, 8, 8) : 0, sb, so = post ? RCC_xvecslot(S, t) : 0;
    RCC_Node *lv = RCC_xderef(S, RCC_slotnode(S, p, sa), a->ty, 1), *n;
    if (!RCC_xisvec(t)) RCC_xbadops(S, k, a, b, loc);
    if (!RCC_xisvec(b->ty)) b = RCC_xoperand(S, b);
    b = RCC_xprval(S, b, b->ty->uq);
    sb = RCC_xvecslot(S, b->ty);
    n = RCC_xvecop(S, k, lv, RCC_slotnode(S, b->ty, sb), loc);
    n = RCC_node(S, RCC_N_ASSIGN, a->ty, lv, n);
    if (post) n = RCC_xveclet(S, RCC_xprval(S, lv, t), so, RCC_node(S, RCC_N_COMMA, t, n, RCC_xprval(S, RCC_slotnode(S, t, so), t)));
    return RCC_xveclet(S, b, sb, RCC_xveclet(S, RCC_xaddr(S, a, p), sa, n)); /* the right side comes first */
}

/* c ? a : b for every element */
static RCC_Node *RCC_xveccond(RCC_State *S, RCC_Node *c, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Type *m = c->ty->uq, *t = RCC_xisvec(a->ty) ? a->ty->uq : RCC_xisvec(b->ty) ? b->ty->uq : NULL;
    RCC_Node *v[3], *e, *l = NULL;
    RCC_Agg g;
    int i, j, s[3];
    if (!t) t = RCC_sizeof(S, a->ty) == RCC_sizeof(S, m->base) ? RCC_xvector(S, a->ty, RCC_sizeof(S, m), loc) : m;
    v[0] = c;
    v[1] = RCC_xisvec(a->ty) ? a : RCC_xprval(S, RCC_xscalar(S, a, t->base), t->base);
    v[2] = RCC_xisvec(b->ty) ? b : RCC_xprval(S, RCC_xscalar(S, b, t->base), t->base);
    if (t->len != m->len || (RCC_xisvec(a->ty) && a->ty->uq != t) || (RCC_xisvec(b->ty) && b->ty->uq != t)) RCC_error(S, loc, "'?:' with vectors that do not fit: '%s' and '%s'", RCC_xtystr(S, a->ty), RCC_xtystr(S, b->ty));
    for (j = 0; j < 3; j++) s[j] = RCC_xvecslot(S, v[j]->ty);
    memset(&g, 0, sizeof g);
    g.tail = &l;
    for (i = 0; i < RCC_XVN(t); i++) {
        RCC_Node *x[3];
        for (j = 0; j < 3; j++) x[j] = RCC_xisvec(v[j]->ty) ? RCC_xvecelt(S, v[j]->ty->uq, s[j], i) : RCC_slotnode(S, v[j]->ty->uq, s[j]);
        e = RCC_node(S, RCC_N_COND, t->base, RCC_xbool(S, x[0]), RCC_xprval(S, x[1], t->base));
        e->c = RCC_xprval(S, x[2], t->base);
        RCC_xvecadd(S, &g, t, i, e);
    }
    e = RCC_xsimd(S, RCC_xvecagg(S, l, t), RCC_SIMD_COND, RCC_slotnode(S, m, s[0]), RCC_slotnode(S, v[1]->ty->uq, s[1]), RCC_slotnode(S, v[2]->ty->uq, s[2]));
    for (j = 2; j >= 0; j--) e = RCC_xveclet(S, v[j], s[j], e);
    if ((!RCC_xisvec(a->ty) && !RCC_xisvec(b->ty)) || (RCC_xisvec(a->ty) && a->op == RCC_N_XLET && a->sub == 7) || (RCC_xisvec(b->ty) && b->op == RCC_N_XLET && b->sub == 7)) e->sub = 7;
    return e;
}

/* The same bytes as another type of that size. */
static RCC_Node *RCC_xvecbits(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    if (n->ty->uq == t->uq) return RCC_xprval(S, n, t->uq);
    if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
    return RCC_node(S, RCC_N_CAST, t->uq, RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, t->uq)), t->uq, 1), NULL);
}

/* __builtin_shufflevector(a, b, i...), __builtin_convertvector(a, T), __builtin_elementwise_sqrt(a), and what x86 has to gather sign bits.
   NULL if n is none of them; the current token is the '('. */
static RCC_Node *RCC_xvecbuiltin(RCC_State *S, const char *n, uint32_t loc) {
    static const char *const ops[] = {"ia32_andnps", "ia32_andnpd", "ia32_pandn128", "ia32_packsswb128", "ia32_psrldqi128", "ia32_pslldqi128"};
    static const struct { const char *name; uint8_t bytes, elt; } sign[] = {{"ia32_movmskps", 16, 4}, {"ia32_movmskpd", 16, 8}, {"ia32_pmovmskb128", 16, 1}};
    RCC_Node *a, *b, *e, *r, *l = NULL;
    RCC_Type *t;
    RCC_Agg g;
    int i, k, s[2];
    memset(&g, 0, sizeof g);
    g.tail = &l;
    if (!strcmp(n, "convertvector")) {
        RCC_expect(S, '(');
        a = RCC_xassign(S);
        RCC_expect(S, ',');
        t = RCC_xtypeid(S)->uq;
        RCC_expect(S, ')');
        if (RCC_xisdep(a) || t->dep) return RCC_xdepnode(S);
        if (!RCC_xisvec(a->ty) || !RCC_xisvec(t) || a->ty->len != t->len) RCC_error(S, loc, "invalid conversion of a vector");
        s[0] = RCC_xvecslot(S, a->ty);
        for (i = 0; i < RCC_XVN(t); i++) RCC_xvecadd(S, &g, t, i, RCC_xvecelt(S, a->ty->uq, s[0], i));
        return RCC_xveclet(S, a, s[0], RCC_xsimd(S, RCC_xvecagg(S, l, t), RCC_SIMD_CVT, RCC_slotnode(S, a->ty->uq, s[0]), NULL, NULL));
    }
    if (!strcmp(n, "elementwise_sqrt")) { /* of a vector or a number */
        RCC_expect(S, '(');
        a = RCC_xassign(S);
        RCC_expect(S, ')');
        if (RCC_xisdep(a)) return RCC_xdepnode(S);
        t = a->ty->uq;
        if (!RCC_isflo(RCC_xisvec(t) ? t->base : t)) RCC_error(S, loc, "invalid argument of __builtin_elementwise_sqrt");
        if (!RCC_xisvec(t)) return RCC_xbn(S, RCC_B_sqrt, RCC_xprval(S, a, t), t);
        s[0] = RCC_xvecslot(S, t);
        for (i = 0; i < RCC_XVN(t); i++) RCC_xvecadd(S, &g, t, i, RCC_xbn(S, RCC_B_sqrt, RCC_xprval(S, RCC_xvecelt(S, t, s[0], i), t->base), t->base));
        return RCC_xveclet(S, a, s[0], RCC_xsimd(S, RCC_xvecagg(S, l, t), RCC_SIMD_SQRT, RCC_slotnode(S, t, s[0]), NULL, NULL));
    }
    if (!strcmp(n, "shufflevector")) {
        int64_t *at;
        int dep;
        RCC_expect(S, '(');
        a = RCC_xassign(S);
        RCC_expect(S, ',');
        b = RCC_xassign(S);
        RCC_expect(S, ',');
        RCC_xpushfn(S); /* the rest is constant */
        RCC_xevalfn(S);
        e = RCC_xarglist(S, ')');
        dep = RCC_xanydep(e);
        for (k = 0, r = e; r; r = r->next) k++;
        at = RCC_alloc(S, &S->perm, (size_t)(k + 1) * sizeof *at);
        for (i = 0, r = e; r && !dep; r = r->next) {
            RCC_Targ c;
            at[i++] = RCC_xconstant(S, r, S->t_ptrdiff, &c) && c.k == RCC_A_VAL ? c.v : -2;
        }
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        if (dep || RCC_xisdep(a) || RCC_xisdep(b)) return RCC_xdepnode(S);
        if (!k || !RCC_xisvec(a->ty) || !RCC_xisvec(b->ty) || a->ty->base != b->ty->base) RCC_error(S, loc, "invalid arguments of __builtin_shufflevector");
        t = RCC_xvector(S, a->ty->base, k * RCC_sizeof(S, a->ty->base), loc);
        s[0] = RCC_xvecslot(S, a->ty);
        s[1] = RCC_xvecslot(S, b->ty);
        for (e = NULL, i = k; i--; e = r) { r = RCC_num(S, S->t_ptrdiff, at[i]); r->next = e; }
        for (i = 0; i < k; i++) {
            int64_t v = at[i];
            if (v < -1 || v >= a->ty->len + b->ty->len) RCC_error(S, loc, "invalid index of __builtin_shufflevector");
            if (v < 0) v = 0; /* any value will do */
            RCC_xvecadd(S, &g, t, i, v < a->ty->len ? RCC_xvecelt(S, a->ty->uq, s[0], (int)v) : RCC_xvecelt(S, b->ty->uq, s[1], (int)(v - a->ty->len)));
        }
        r = RCC_xsimd(S, RCC_xvecagg(S, l, t), RCC_SIMD_SHUF, RCC_slotnode(S, a->ty->uq, s[0]), RCC_slotnode(S, b->ty->uq, s[1]), e);
        return RCC_xveclet(S, a, s[0], RCC_xveclet(S, b, s[1], r));
    }
    if (S->arch == RCC_X64) for (k = 0; k < 6; k++) if (!strcmp(n, ops[k])) {
        RCC_Type *u, *o;
        RCC_expect(S, '(');
        a = RCC_xarglist(S, ')');
        if (RCC_xanydep(a)) return RCC_xdepnode(S);
        b = a ? a->next : NULL;
        if (!b || b->next || !RCC_xisvec(a->ty) || RCC_sizeof(S, a->ty) != 16 || (k < 4 && b->ty->uq != a->ty->uq)) RCC_error(S, loc, "invalid arguments of __builtin_%s", n);
        a->next = NULL;
        o = a->ty->uq;
        if (k < 3) { /* ~a & b */
            u = RCC_xvecmask(S, o, loc);
            return RCC_xvecbits(S, RCC_xvecop(S, '&', RCC_xvecop(S, '~', RCC_xvecbits(S, a, u), NULL, loc), RCC_xvecbits(S, b, u), loc), o);
        }
        u = RCC_xvector(S, &S->types[RCC_SCHAR], 16, loc);
        s[0] = RCC_xvecslot(S, o);
        if (k > 3) { /* the bytes move by a constant */
            RCC_Targ c;
            int by;
            if (!RCC_xconstant(S, b, S->t_ptrdiff, &c) || c.k != RCC_A_VAL || c.v & 7) RCC_error(S, loc, "invalid arguments of __builtin_%s", n);
            by = c.v < 0 || c.v > 128 ? 16 : (int)c.v / 8;
            for (i = 0; i < 16; i++) {
                int from = k == 4 ? i + by : i - by;
                RCC_xvecadd(S, &g, u, i, from >= 0 && from < 16 ? RCC_xvecelt(S, u, s[0], from) : RCC_num(S, RCC_INT_T(S), 0));
            }
            return RCC_xvecbits(S, RCC_xveclet(S, RCC_xvecbits(S, a, u), s[0], RCC_xsimd(S, RCC_xvecagg(S, l, u), k == 4 ? RCC_SIMD_BSHR : RCC_SIMD_BSHL, RCC_slotnode(S, u, s[0]), RCC_num(S, RCC_INT_T(S), by), NULL)), o);
        }
        s[1] = RCC_xvecslot(S, o);
        for (i = 0; i < 16; i++) { /* limited to the range of the smaller type */
            RCC_Node *x = RCC_xvecelt(S, o, s[i / 8], i % 8), *hi = RCC_num(S, RCC_INT_T(S), 127), *lo = RCC_num(S, RCC_INT_T(S), -128);
            e = RCC_node(S, RCC_N_COND, RCC_INT_T(S), RCC_xbuiltinop(S, '<', x, lo, loc), lo);
            e->c = RCC_cast(S, x, RCC_INT_T(S));
            r = RCC_node(S, RCC_N_COND, RCC_INT_T(S), RCC_xbuiltinop(S, '>', x, hi, loc), hi);
            r->c = e;
            RCC_xvecadd(S, &g, u, i, r);
        }
        r = RCC_xsimd(S, RCC_xvecagg(S, l, u), RCC_SIMD_PACK, RCC_slotnode(S, o, s[0]), RCC_slotnode(S, o, s[1]), NULL);
        return RCC_xveclet(S, a, s[0], RCC_xveclet(S, b, s[1], r));
    }
    if (S->arch == RCC_X64) for (k = 0; k < 3; k++) if (!strcmp(n, sign[k].name)) {
        RCC_Type *u = &S->types[RCC_UINT];
        RCC_expect(S, '(');
        a = RCC_xarglist(S, ')');
        if (RCC_xanydep(a)) return RCC_xdepnode(S);
        if (!a || a->next || !RCC_xisvec(a->ty) || RCC_sizeof(S, a->ty) != sign[k].bytes || RCC_sizeof(S, a->ty->base) != sign[k].elt) RCC_error(S, loc, "invalid argument of __builtin_%s", n);
        t = RCC_xvecmask(S, a->ty, loc);
        s[0] = RCC_xvecslot(S, t);
        for (r = NULL, i = 0; i < RCC_XVN(t); i++) {
            e = RCC_cast(S, RCC_xbuiltinop(S, '<', RCC_xvecelt(S, t, s[0], i), RCC_num(S, RCC_INT_T(S), 0), loc), u);
            e = RCC_node(S, RCC_SHL, u, e, RCC_num(S, RCC_INT_T(S), i));
            r = r ? RCC_node(S, RCC_OR, u, r, e) : e;
        }
        r = RCC_node(S, RCC_N_XSIMD, RCC_INT_T(S), RCC_slotnode(S, a->ty->uq, s[0]), RCC_cast(S, r, RCC_INT_T(S)));
        return RCC_xveclet(S, RCC_xvecbits(S, a, t), s[0], r);
    }
    return NULL;
}

/* ---- vector instructions ---- */

/* Is there a vector of at least 16 bytes in a t? */
static int RCC_xwide(RCC_State *S, const RCC_Type *t) {
    const RCC_Field *f;
    if (!S->x || S->x->fn.ev || t->ref) return 0;
    while (t->kind == RCC_ARRAY && t->xk != RCC_XK_VEC) t = t->base;
    if (!t->rec || RCC_alignof(S, t) < 16) return 0;
    if (t->xk == RCC_XK_VEC) return 1;
    for (f = t->rec->fields; f; f = f->next) if (RCC_xwide(S, f->ty)) return 1;
    return 0;
}

/* The register type of a vector that is passed in a register for floating-point numbers, or 0. */
static int RCC_xvecty(RCC_State *S, const RCC_Type *t) {
    int64_t n = RCC_sizeof(S, t);
    return n == 16 ? RCC_V128 : n == 8 ? RCC_F64 : 0;
}

/* May there be vector instructions in this function? The evaluation of constants does not know them. */
static int RCC_xvecok(RCC_State *S) {
    int ok = !S->x->fn.ev;
    if (ok) S->x->nvec++;
    else S->x->nelt++;
    return ok;
}

/* The lanes of a vector, as the backends know them. */
static int RCC_xlanety(RCC_State *S, const RCC_Type *t) {
    int mt = RCC_memty(S, t->base);
    return mt == RCC_U8 ? RCC_I8 : mt == RCC_U16 ? RCC_I16 : mt == RCC_U32 ? RCC_I32 : mt;
}

static int RCC_xv(RCC_State *S, int k, int mt, int a, int b) { return RCC_vecop(S, k, mt, RCC_V128, a, b, 0); }
static int RCC_xvhas(RCC_State *S, int k, int mt) { return S->A->vec(k, mt) != 0; }
static int RCC_xvlogic(RCC_State *S, int k, int a, int b) { return RCC_xv(S, k, RCC_I64, a, b); }
static int RCC_xvnot(RCC_State *S, int a) { return RCC_xvlogic(S, RCC_V_XOR, a, RCC_veck(S, -1)); }
static int RCC_xvsplat(RCC_State *S, int mt, int64_t v) { return RCC_veck(S, RCC_repeat(v, RCC_lanesize(mt))); }

/* sz bytes, 16 or 8, from off on of the vector n, or that many copies of the number n. */
static int RCC_xvecpart(RCC_State *S, RCC_Node *n, int64_t off, int64_t sz) {
    RCC_Adr a = RCC_genaddr(S, n);
    if (!RCC_xisvec(n->ty)) {
        int mt = RCC_memty(S, n->ty);
        return RCC_xv(S, RCC_V_SPLAT, mt == RCC_U8 ? RCC_I8 : mt == RCC_U16 ? RCC_I16 : mt == RCC_U32 ? RCC_I32 : mt, RCC_load(S, mt, a.v, a.off, 0), 0);
    }
    if (sz == 16) return RCC_load(S, RCC_V128, a.v, a.off + off, 0);
    return RCC_vecop(S, RCC_V_INS, RCC_F64, RCC_V128, RCC_veck(S, 0), RCC_load(S, RCC_F64, a.v, a.off + off, 0), 0);
}

static void RCC_xvecstore(RCC_State *S, RCC_Adr d, int64_t off, int64_t sz, int v) {
    if (sz == 16) RCC_store(S, RCC_V128, d.v, d.off + off, v, d.vol);
    else RCC_store(S, RCC_F64, d.v, d.off + off, RCC_vecop(S, RCC_V_LANE, RCC_F64, RCC_F64, v, 0, 0), d.vol);
}

/* a << n, or a >> n */
static int RCC_xvshift(RCC_State *S, int k, int mt, int a, int n) {
    int m, bits = RCC_lanesize(mt) * 8;
#define RCC_I32OP(op, x, y) RCC_bin(S, op, RCC_I32, x, y)
    if (RCC_xvhas(S, k, mt)) return RCC_xv(S, k, mt, a, n);
    if (k == RCC_V_SAR) { /* move the sign bit down as well, and extend it */
        if (mt == RCC_I8) n = RCC_I32OP(RCC_AND, RCC_I32OP(RCC_OR, n, RCC_I32OP(RCC_SAR, RCC_I32OP(RCC_SUB, RCC_iconst(S, RCC_I32, 7), n), RCC_iconst(S, RCC_I32, 31))), RCC_iconst(S, RCC_I32, 7)); /* 7 if it is more: only the sign is left, like for wider lanes */
        m = mt == RCC_I8 ? RCC_xv(S, RCC_V_SPLAT, RCC_I8, RCC_I32OP(RCC_SHR, RCC_iconst(S, RCC_I32, 128), n), 0) : RCC_xvshift(S, RCC_V_SHR, mt, RCC_xvsplat(S, mt, (int64_t)((uint64_t)1 << (bits - 1))), n);
        return RCC_xv(S, RCC_V_SUB, mt, RCC_xvlogic(S, RCC_V_XOR, RCC_xvshift(S, RCC_V_SHR, mt, a, n), m), m);
    }
    m = RCC_xv(S, RCC_V_SPLAT, RCC_I8, RCC_I32OP(k == RCC_V_SHL ? RCC_SHL : RCC_SHR, RCC_iconst(S, RCC_I32, 255), n), 0); /* bytes: drop what came from the next one */
    return RCC_xvlogic(S, RCC_V_AND, RCC_xv(S, k, RCC_I16, a, n), m);
#undef RCC_I32OP
}

static int RCC_xvmul(RCC_State *S, int mt, int a, int b) {
    int bits = RCC_lanesize(mt) * 4, n = RCC_iconst(S, RCC_I32, mt == RCC_I8 ? 8 : 32), x, y;
    if (RCC_xvhas(S, RCC_V_MUL, mt)) return RCC_xv(S, RCC_V_MUL, mt, a, b);
    if (mt == RCC_I64) { /* the products of the halves that matter */
        x = RCC_xv(S, RCC_V_MULU, mt, RCC_xv(S, RCC_V_SHR, mt, a, n), b);
        y = RCC_xv(S, RCC_V_MULU, mt, a, RCC_xv(S, RCC_V_SHR, mt, b, n));
        return RCC_xv(S, RCC_V_ADD, mt, RCC_xv(S, RCC_V_MULU, mt, a, b), RCC_xv(S, RCC_V_SHL, mt, RCC_xv(S, RCC_V_ADD, mt, x, y), n));
    }
    /* the even lanes and the odd ones, in lanes of twice the size */
    mt = mt == RCC_I8 ? RCC_I16 : RCC_I64;
    y = mt == RCC_I16 ? RCC_V_MUL : RCC_V_MULU;
    x = RCC_xvlogic(S, RCC_V_AND, RCC_xv(S, y, mt, a, b), RCC_xvsplat(S, mt, (int64_t)(((uint64_t)1 << bits * 2) - 1)));
    y = RCC_xv(S, y, mt, RCC_xv(S, RCC_V_SHR, mt, a, n), RCC_xv(S, RCC_V_SHR, mt, b, n));
    return RCC_xvlogic(S, RCC_V_OR, x, RCC_xv(S, RCC_V_SHL, mt, y, n));
}

static int RCC_xveq(RCC_State *S, int mt, int a, int b) {
    if (RCC_xvhas(S, RCC_V_EQ, mt)) return RCC_xv(S, RCC_V_EQ, mt, a, b);
    a = RCC_xv(S, RCC_V_EQ, RCC_I32, a, b); /* both halves must be equal */
    return RCC_xvlogic(S, RCC_V_AND, a, RCC_vecop(S, RCC_V_SHUF, RCC_I32, RCC_V128, a, 0, 0xb1));
}

/* a k b, a comparison; u: of unsigned integers */
static int RCC_xvcmp(RCC_State *S, int k, int mt, int u, int a, int b) {
    int t;
    if (k == RCC_T_EQ) return RCC_xveq(S, mt, a, b);
    if (k == RCC_T_NE) return RCC_xvnot(S, RCC_xveq(S, mt, a, b));
    if (k == '<' || k == RCC_T_LE) { t = a; a = b; b = t; }
    if (RCC_isfp(mt)) return RCC_xv(S, k == '<' || k == '>' ? RCC_V_GT : RCC_V_GE, mt, a, b);
    if (k == RCC_T_LE || k == RCC_T_GE) return RCC_xvnot(S, RCC_xvcmp(S, '>', mt, u, b, a));
    if (u) { /* the order of signed integers, with the sign bits inverted */
        t = RCC_xvsplat(S, mt, (int64_t)((uint64_t)1 << (RCC_lanesize(mt) * 8 - 1)));
        a = RCC_xvlogic(S, RCC_V_XOR, a, t);
        b = RCC_xvlogic(S, RCC_V_XOR, b, t);
    }
    if (RCC_xvhas(S, RCC_V_GT, mt)) return RCC_xv(S, RCC_V_GT, mt, a, b);
    /* the upper halves decide, or if they are equal the sign of the whole difference */
    t = RCC_xvlogic(S, RCC_V_AND, RCC_xv(S, RCC_V_EQ, RCC_I32, a, b), RCC_xv(S, RCC_V_SUB, RCC_I64, b, a));
    t = RCC_xvlogic(S, RCC_V_OR, t, RCC_xv(S, RCC_V_GT, RCC_I32, a, b));
    t = RCC_xv(S, RCC_V_SAR, RCC_I32, t, RCC_iconst(S, RCC_I32, 31));
    return RCC_vecop(S, RCC_V_SHUF, RCC_I32, RCC_V128, t, 0, 0xf5);
}

/* Moves whole halves, or lanes of 4 bytes, of the two operands of o; returns 0 if that is not enough. */
static int RCC_xgenshuffle(RCC_State *S, RCC_Node *o, RCC_Adr d, const RCC_Type *t) {
    int n = (int)RCC_sizeof(S, t), el = (int)RCC_sizeof(S, t->base), half, i, k, v, from[16];
    int64_t na = RCC_sizeof(S, o->a->ty);
    RCC_Node *q = o->c;
    if (n < 8 || n > 16 * 4 || el > 8) return 0;
    for (i = 0; i < n / 4; i++) from[i] = -1; /* where these 4 bytes come from */
    for (i = 0; i < n; i += el, q = q->next) {
        int at = (int)q->u.i * el;
        if (at < 0) continue;
        for (k = 0; k < el; k += el < 4 ? el : 4) {
            int w = i + k, src = at + k - w % 4;
            if (src < 0 || src % 4 || (from[w / 4] >= 0 && from[w / 4] != src)) return 0;
            from[w / 4] = src;
        }
    }
    half = na >= 8;
    for (i = 0; i < n / 4; i++) if (from[i] >= 0 && (from[i ^ 1] < 0 ? from[i] % 8 != i % 2 * 4 : from[i] / 8 != from[i ^ 1] / 8 || from[i] % 8 != i % 2 * 4)) half = 0;
    if (half || n < 16 || na < 16 || !RCC_xvhas(S, RCC_V_SHUF, RCC_I32)) { /* moves */
        RCC_Adr a;
        if (!half) for (i = 0; i < n / 4; i++) if ((v = from[i]) >= 0) {
            a = RCC_genaddr(S, v < na ? o->a : o->b);
            RCC_store(S, RCC_I32, d.v, d.off + i * 4, RCC_load(S, RCC_I32, a.v, a.off + (v < na ? v : v - na), 0), d.vol);
        }
        if (half) for (i = 0; i < n / 8; i++) {
            v = from[2 * i] >= 0 ? from[2 * i] : from[2 * i + 1] >= 0 ? from[2 * i + 1] - 4 : 0;
            a = RCC_genaddr(S, v < na ? o->a : o->b);
            RCC_store(S, RCC_F64, d.v, d.off + i * 8, RCC_load(S, RCC_F64, a.v, a.off + (v < na ? v : v - na), 0), d.vol);
        }
        return 1;
    }
    for (i = 0; i < n / 4; i += 4) { /* each pair must come from one part */
        for (k = 0; k < 4; k++) if (from[i + k] < 0) from[i + k] = from[i + (k ^ 1)] < 0 ? 0 : from[i + (k ^ 1)];
        if (from[i] / 16 != from[i + 1] / 16 || from[i + 2] / 16 != from[i + 3] / 16) return 0;
    }
    for (i = 0; i < n / 4; i += 4) {
        int p[2], ctl = 0;
        for (k = 0; k < 4; k++) ctl |= from[i + k] % 16 / 4 << k * 2;
        for (k = 0; k < 2; k++) { v = from[i + 2 * k] & ~15; p[k] = RCC_xvecpart(S, v < na ? o->a : o->b, v < na ? v : v - na, 16); }
        if (from[i] / 16 == from[i + 2] / 16) v = RCC_vecop(S, RCC_V_SHUF, RCC_I32, RCC_V128, p[0], 0, ctl);
        else v = RCC_vecop(S, RCC_V_SHUF2, RCC_I32, RCC_V128, p[0], p[1], ctl);
        RCC_xvecstore(S, d, i * 4, 16, v);
    }
    return 1;
}

/* A vector of constants. */
static int RCC_xgenveck(RCC_State *S, RCC_Node *n, RCC_Adr d) {
    int64_t sz = RCC_sizeof(S, n->ty), i;
    uint8_t *b;
    RCC_Node *e;
    int el = (int)RCC_sizeof(S, n->ty->base);
    if (sz < 16 || sz > 256 || n->c) return 0;
    for (e = n->b; e; e = e->next) if (e->sub || !e->a || (e->a->op != RCC_N_CONST && e->a->op != RCC_N_FCONST)) return 0;
    b = RCC_alloc(S, &S->tmp, (size_t)sz);
    for (e = n->b; e; e = e->next) {
        int v = RCC_gen(S, e->a);
        if (!RCC_isleaf(RCC_I(v)->op)) return 0;
        RCC_wr(b + e->u.i, (uint64_t)RCC_I(v)->imm, el);
    }
    for (i = 0; i < sz; i += 16) {
        uint64_t lo = RCC_rd(b + i, 8);
        if (lo == RCC_rd(b + i + 8, 8)) RCC_store(S, RCC_V128, d.v, d.off + i, RCC_veck(S, (int64_t)lo), d.vol);
        else RCC_store(S, RCC_V128, d.v, d.off + i, RCC_leaf(S, RCC_FCONST, RCC_V128, RCC_blob(S, RCC_RODATA, b + i, 16, 16), 0), d.vol);
    }
    return 1;
}

/* Puts the vector n, a XAGG, at d with vector instructions; returns 0 if it has to be made element by element. */
static int RCC_xgenvec(RCC_State *S, RCC_Node *n, RCC_Adr d) {
    RCC_Node *o = n->a, *w;
    RCC_Type *t = n->ty;
    int64_t sz = RCC_sizeof(S, t), off, step;
    int k, mt, u, v, x, y, cmp, fp;
    if (!o) return RCC_xgenveck(S, n, d);
    if (o->op != RCC_N_XSIMD) return 0;
    k = (int)o->u.i;
    if (k == RCC_SIMD_SHUF) return RCC_xgenshuffle(S, o, d, t);
    w = RCC_xisvec(o->a->ty) ? o->a : o->b; /* the operand that says what the lanes are */
    if (k == RCC_SIMD_COND && !RCC_xisvec(w->ty)) return 0;
    mt = RCC_xlanety(S, w->ty);
    fp = RCC_isfp(mt);
    u = !fp && RCC_isunsigned(S, w->ty->base);
    if (sz < 8 || mt > RCC_F64 || RCC_sizeof(S, w->ty) != sz) return 0;
    if ((k == '/' && (!fp || sz < 16)) || k == '%') return 0;
    if ((k == RCC_T_SHL || k == RCC_T_SHR) && (RCC_xisvec(o->b->ty) || !RCC_xisvec(o->a->ty))) return 0;
    if (k == RCC_SIMD_CVT && RCC_xlanety(S, t) != mt && !(RCC_lanesize(mt) == 4 && !u && !RCC_isunsigned(S, t->base))) return 0;
    cmp = k == '<' || k == '>' || (k >= RCC_T_LE && k <= RCC_T_NE);
    step = sz < 16 ? sz : 16;
    for (off = 0; off < sz; off += step) {
        x = RCC_xvecpart(S, o->a, off, step);
        if (k == RCC_T_SHL || k == RCC_T_SHR) {
            RCC_Adr a = RCC_genaddr(S, o->b);
            y = RCC_load(S, RCC_memty(S, o->b->ty), a.v, a.off, 0);
            if (RCC_I(y)->ty == RCC_I64) y = RCC_un(S, RCC_TRUNC, RCC_I32, y);
        } else y = o->b && k < RCC_SIMD_BSHL ? RCC_xvecpart(S, o->b, off, step) : 0;
        if (cmp) v = RCC_xvcmp(S, k, mt, u, x, y);
        else switch (k) {
        case '+': v = RCC_xv(S, RCC_V_ADD, mt, x, y); break;
        case '*': v = RCC_xvmul(S, mt, x, y); break;
        case '/': v = RCC_xv(S, RCC_V_DIV, mt, x, y); break;
        case '&': v = RCC_xvlogic(S, RCC_V_AND, x, y); break;
        case '|': v = RCC_xvlogic(S, RCC_V_OR, x, y); break;
        case '^': v = RCC_xvlogic(S, RCC_V_XOR, x, y); break;
        case '~': v = RCC_xvnot(S, x); break;
        case '!': v = RCC_xveq(S, mt, x, RCC_veck(S, 0)); break;
        case '-':
            if (y) v = RCC_xv(S, RCC_V_SUB, mt, x, y);
            else if (fp) v = RCC_xvlogic(S, RCC_V_XOR, x, RCC_xvsplat(S, mt, (int64_t)((uint64_t)1 << (RCC_lanesize(mt) * 8 - 1))));
            else v = RCC_xv(S, RCC_V_SUB, mt, RCC_veck(S, 0), x);
            break;
        case RCC_T_SHL: v = RCC_xvshift(S, RCC_V_SHL, mt, x, y); break;
        case RCC_T_SHR: v = RCC_xvshift(S, u ? RCC_V_SHR : RCC_V_SAR, mt, x, y); break;
        case RCC_T_LAND: case RCC_T_LOR: /* one is zero, or both are */
            v = RCC_xvnot(S, RCC_xvlogic(S, k == RCC_T_LAND ? RCC_V_OR : RCC_V_AND, RCC_xveq(S, mt, x, RCC_veck(S, 0)), RCC_xveq(S, mt, y, RCC_veck(S, 0))));
            break;
        case RCC_SIMD_COND:
            x = RCC_xveq(S, mt, x, RCC_veck(S, 0));
            v = RCC_xvlogic(S, RCC_V_ANDN, x, y);
            v = RCC_xvlogic(S, RCC_V_OR, RCC_xvlogic(S, RCC_V_AND, x, RCC_xvecpart(S, o->c, off, step)), v);
            break;
        case RCC_SIMD_SQRT: v = RCC_xv(S, RCC_V_SQRT, mt, x, 0); break;
        case RCC_SIMD_CVT: v = RCC_xlanety(S, t) == mt ? x : RCC_xv(S, RCC_V_CVT, mt, x, 0); break;
        case RCC_SIMD_PACK: v = RCC_xv(S, RCC_V_PACK, mt, x, y); break;
        case RCC_SIMD_BSHL: case RCC_SIMD_BSHR: v = RCC_vecop(S, k == RCC_SIMD_BSHL ? RCC_V_BSHL : RCC_V_BSHR, RCC_I64, RCC_V128, x, 0, o->b->u.i); break;
        default: return 0;
        }
        RCC_xvecstore(S, d, off, step, v);
    }
    return 1;
}
