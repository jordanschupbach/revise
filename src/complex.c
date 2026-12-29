/* _Complex. Such a type is a struct with two members, so it is stored and passed
   like one, and its base is the type of the parts. A value is often an RCC_N_CPLX
   node: real part a, imaginary part b. */

static int RCC_isnumber(const RCC_Type *t) { return RCC_isarith(t) || t->cplx; }

static RCC_Type *RCC_cplxof(RCC_State *S, RCC_Type *base) {
    RCC_Type *t = S->cplx[base->kind];
    RCC_Field *f;
    if (t) return t;
    t = S->cplx[base->kind] = RCC_newtype(S, RCC_STRUCT, base->uq);
    t->cplx = 1;
    t->rec = RCC_alloc(S, &S->perm, sizeof *t->rec);
    f = t->rec->fields = RCC_alloc(S, &S->perm, 2 * sizeof *f);
    f->next = f + 1;
    f[0].ty = f[1].ty = base->uq;
    f[0].bitw = f[1].bitw = -1;
    f[1].off = RCC_sizeof(S, base);
    t->rec->size = 2 * f[1].off;
    t->rec->align = RCC_alignof(S, base);
    t->rec->complete = 1;
    return t;
}

/* One part of n, which is an lvalue if n is one. */
static RCC_Node *RCC_cpart(RCC_State *S, RCC_Node *n, int im) {
    RCC_Node *m;
    if (!n->ty->cplx) return im ? RCC_cast(S, RCC_num(S, &S->types[RCC_INT], 0), n->ty) : n;
    if (n->op == RCC_N_CPLX) return im ? n->b : n->a;
    m = RCC_node(S, RCC_N_MEMBER, RCC_qualify(S, n->ty->base, n->ty->quals), n, RCC_num(S, S->t_size, n->ty->rec->fields[im].off));
    m->u.fld = &n->ty->rec->fields[im];
    m->sub = !RCC_islval(n);
    return m;
}

static RCC_Node *RCC_cnode(RCC_State *S, RCC_Node *re, RCC_Node *im) {
    return RCC_node(S, RCC_N_CPLX, RCC_cplxof(S, re->ty), re, im);
}

static int RCC_isconst(const RCC_Node *n) {
    return n->op == RCC_N_CONST || n->op == RCC_N_FCONST || (n->op == RCC_N_CPLX && RCC_isconst(n->a) && RCC_isconst(n->b));
}

static RCC_Node *RCC_then(RCC_State *S, RCC_Node *a, RCC_Node *b) { return a ? RCC_node(S, RCC_N_COMMA, b->ty, a, b) : b; }

/* Puts *n into a temporary; returns pre and then that assignment. */
static RCC_Node *RCC_totemp(RCC_State *S, RCC_Node *pre, RCC_Node **n) {
    RCC_Type *t = (*n)->ty->uq;
    int slot;
    RCC_Node *a;
    if (!S->f) RCC_error(S, (*n)->loc, "expression is not constant");
    slot = RCC_newslot(S, RCC_ALIGN(RCC_sizeof(S, t), (int64_t)8), RCC_alignof(S, t) < 8 ? 8 : RCC_alignof(S, t));
    a = RCC_node(S, RCC_N_ASSIGN, t, RCC_slotnode(S, t, slot), *n);
    *n = RCC_slotnode(S, t, slot);
    return RCC_then(S, pre, a);
}

/* Prepares *n so that each of its parts can be used, or used several times. */
static RCC_Node *RCC_csplit(RCC_State *S, RCC_Node *pre, RCC_Node **n, int many) {
    RCC_Node *v = *n;
    if (RCC_isconst(v) || (v->op == RCC_N_VAR && !(v->ty->quals & RCC_VOLATILE)) || (!many && (v->op == RCC_N_CPLX || !v->ty->cplx))) return pre;
    return RCC_totemp(S, pre, n);
}

/* RCC_cast where one of the types is complex. */
static RCC_Node *RCC_ccast(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Node *pre, *a, *b, *zero = RCC_num(S, &S->types[RCC_INT], 0);
    if (n->ty->uq == t->uq) return n;
    pre = RCC_csplit(S, NULL, &n, 0);
    a = RCC_cpart(S, n, 0);
    b = RCC_cpart(S, n, 1);
    if (t->cplx) a = RCC_cnode(S, RCC_cast(S, a, t->base), RCC_cast(S, b, t->base));
    else if (t->kind == RCC_BOOL) a = RCC_cast(S, RCC_binary(S, RCC_T_LOR, RCC_binary(S, RCC_T_NE, a, zero, n->loc), RCC_binary(S, RCC_T_NE, b, zero, n->loc), n->loc), t);
    else {
        if (n->op == RCC_N_CPLX && !RCC_isconst(b)) pre = RCC_then(S, pre, b); /* it may have side effects */
        a = RCC_cast(S, a, t);
    }
    return RCC_then(S, pre, a);
}

/* __mulXc3 or __divXc3 of the compiler's library, which get infinities right */
static RCC_Node *RCC_ccall(RCC_State *S, const char *op, RCC_Type *t, RCC_Node *a, RCC_Node *b) {
    RCC_Type *ft = RCC_newtype(S, RCC_FUNC, t);
    int k = t->base->kind;
    RCC_Decl *d = RCC_newdecl(S, RCC_D_FUNC, RCC_intern(S, RCC_fmt(S, "__%s%cc3", op, k == RCC_FLOAT ? 's' : k == RCC_DOUBLE || S->ld64 ? 'd' : S->arch == RCC_X64 ? 'x' : 't')), ft);
    RCC_Node *f = RCC_node(S, RCC_N_VAR, ft, NULL, NULL), *n;
    ft->oldstyle = 1;
    f->u.d = d;
    n = RCC_node(S, RCC_N_CALL, t, f, RCC_cpart(S, a, 0));
    n->b->next = RCC_cpart(S, a, 1);
    n->b->next->next = RCC_cpart(S, b, 0);
    n->b->next->next->next = RCC_cpart(S, b, 1);
    if (S->f) S->f->hascall = 1;
    return n;
}

/* RCC_binary where at least one operand is complex. */
static RCC_Node *RCC_cbinary(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    int ca = a->ty->cplx, cb = b->ty->cplx, md = k == '*' || k == '/';
    RCC_Type *e, *t;
    RCC_Node *pre, *ar, *ai, *br, *bi, *re, *im;
#define RCC_OP(k, a, b) RCC_binary(S, k, a, b, loc)
    if (!RCC_isnumber(a->ty) || !RCC_isnumber(b->ty)) RCC_error(S, loc, "invalid operands to binary operator");
    e = RCC_common(S, ca ? a->ty->base : a->ty, cb ? b->ty->base : b->ty);
    t = RCC_cplxof(S, e);
    pre = RCC_csplit(S, NULL, &a, md);
    pre = RCC_csplit(S, pre, &b, md);
    a = ca ? RCC_cast(S, a, t) : RCC_cast(S, a, e);
    b = cb ? RCC_cast(S, b, t) : RCC_cast(S, b, e);
    ar = RCC_cpart(S, a, 0); ai = RCC_cpart(S, a, 1);
    br = RCC_cpart(S, b, 0); bi = RCC_cpart(S, b, 1);
    switch (k) {
    case '+':
        re = RCC_OP('+', ar, br);
        im = !ca ? bi : !cb ? ai : RCC_OP('+', ai, bi);
        break;
    case '-':
        re = RCC_OP('-', ar, br);
        im = !cb ? ai : ca ? RCC_OP('-', ai, bi) : RCC_isflo(e) ? bi->op == RCC_N_FCONST ? RCC_flt(S, e, -*bi->u.f) : RCC_node(S, RCC_FNEG, e, bi, NULL) : RCC_OP('-', ai, bi);
        break;
    case '*':
        if (!ca || !cb) { re = RCC_OP('*', ar, br); im = ca ? RCC_OP('*', ai, br) : RCC_OP('*', ar, bi); break; }
        re = RCC_OP('-', RCC_OP('*', ar, br), RCC_OP('*', ai, bi));
        im = RCC_OP('+', RCC_OP('*', ar, bi), RCC_OP('*', ai, br));
        if (RCC_isflo(e) && !(RCC_isconst(re) && RCC_isconst(im))) {
            RCC_Node *n;
            pre = RCC_totemp(S, RCC_totemp(S, pre, &re), &im);
            n = RCC_node(S, RCC_N_COND, t, RCC_OP(RCC_T_LAND, RCC_OP(RCC_T_NE, re, re), RCC_OP(RCC_T_NE, im, im)), RCC_ccall(S, "mul", t, a, b));
            n->c = RCC_cnode(S, re, im);
            return RCC_then(S, pre, n);
        }
        break;
    case '/':
        if (!cb) { re = RCC_OP('/', ar, br); im = RCC_OP('/', ai, br); break; }
        if (RCC_isflo(e) && !(RCC_isconst(a) && RCC_isconst(b))) return RCC_then(S, pre, RCC_ccall(S, "div", t, a, b));
        if (RCC_isflo(e)) {
            RCC_Type *ld = &S->types[RCC_LDOUBLE];
            ar = RCC_cast(S, ar, ld); ai = RCC_cast(S, ai, ld); br = RCC_cast(S, br, ld); bi = RCC_cast(S, bi, ld);
        }
        {
            RCC_Node *d = RCC_OP('+', RCC_OP('*', br, br), RCC_OP('*', bi, bi));
            re = RCC_cast(S, RCC_OP('/', RCC_OP('+', RCC_OP('*', ar, br), RCC_OP('*', ai, bi)), d), e);
            im = RCC_cast(S, RCC_OP('/', RCC_OP('-', RCC_OP('*', ai, br), RCC_OP('*', ar, bi)), d), e);
        }
        break;
    case RCC_T_EQ: case RCC_T_NE:
        return RCC_then(S, pre, RCC_OP(k == RCC_T_EQ ? RCC_T_LAND : RCC_T_LOR, RCC_OP(k, ar, br), RCC_OP(k, ai, bi)));
    default:
        RCC_error(S, loc, "invalid operands to binary operator");
        return a;
    }
#undef RCC_OP
    return RCC_then(S, pre, RCC_cnode(S, re, im));
}

/* + - and ~, which is the conjugate */
static RCC_Node *RCC_cunary(RCC_State *S, int k, RCC_Node *n) {
    RCC_Node *pre = RCC_csplit(S, NULL, &n, 0), *p[2];
    int i;
    for (i = 0; i < 2; i++) {
        p[i] = RCC_cpart(S, n, i);
        if (k == '+' || (k == '~' && !i)) continue;
        if (p[i]->op == RCC_N_FCONST) p[i] = RCC_flt(S, p[i]->ty, -*p[i]->u.f);
        else p[i] = RCC_node(S, RCC_isflo(p[i]->ty) ? RCC_FNEG : RCC_NEG, p[i]->ty->uq, p[i], NULL);
    }
    return RCC_then(S, pre, RCC_cnode(S, p[0], p[1]));
}

/* a op= b, and a++ */
static RCC_Node *RCC_casgop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, int post, uint32_t loc) {
    RCC_Node *p = RCC_addrof(S, a), *old = NULL, *pre = RCC_totemp(S, NULL, &p);
    a = RCC_node(S, RCC_N_DEREF, a->ty, p, NULL);
    if (post) { old = a; pre = RCC_totemp(S, pre, &old); }
    b = RCC_node(S, RCC_N_ASSIGN, a->ty->uq, a, RCC_cast(S, RCC_cbinary(S, k, a, b, loc), a->ty->uq));
    b = RCC_then(S, pre, b);
    return post ? RCC_then(S, b, old) : b;
}
