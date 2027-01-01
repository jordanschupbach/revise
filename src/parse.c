/* Parser. Expressions become small typed trees; statements are lowered to IR
   as soon as they are read, so no tree outlives its statement. */

static RCC_Node *RCC_expr(RCC_State *S);
static RCC_Node *RCC_assign(RCC_State *S);
static RCC_Node *RCC_unary(RCC_State *S);
static RCC_Node *RCC_cond(RCC_State *S);
static RCC_Type *RCC_typename(RCC_State *S);
static void RCC_block(RCC_State *S, RCC_Node **last);
static void RCC_stmt(RCC_State *S, RCC_Node **last);
static int RCC_localdecl(RCC_State *S);
static void RCC_vmeval(RCC_State *S, RCC_Type *t);
static RCC_Node *RCC_compound(RCC_State *S, RCC_Type *t, const RCC_Decl *a);
static RCC_Type *RCC_declspec(RCC_State *S, RCC_Decl *a);
static RCC_Type *RCC_declarator(RCC_State *S, RCC_Type *t, RCC_Sym **name, RCC_Decl *attr);
static int RCC_newsym(RCC_State *S, const char *name, int sec, uint64_t val, uint64_t size, int bind, int type);
static void RCC_addrel(RCC_State *S, int sec, uint64_t off, int type, int sym, int64_t add);

/* Added to a complaint about the unknown name y. */
static const char *RCC_notdec(const RCC_Sym *y) { return strncmp(y->name, "_Decimal", 8) ? "" : ": decimal floating point is not supported"; }

/* ---- tokens ---- */

static void RCC_next(RCC_State *S) {
    if (S->haspeek) { S->tok = S->peek; S->haspeek = 0; return; }
    if (S->replay) {
        if (S->replay < S->replayend) S->tok = *S->replay++;
        else S->tok.k = RCC_T_EOF;
        return;
    }
    RCC_pp(S, &S->tok);
}

static int RCC_peek(RCC_State *S) {
    if (!S->haspeek) {
        RCC_Tok t = S->tok;
        RCC_next(S);
        S->peek = S->tok;
        S->tok = t;
        S->haspeek = 1;
    }
    return S->peek.k;
}

static int RCC_accept(RCC_State *S, int k) {
    if (S->tok.k != k) return 0;
    RCC_next(S);
    return 1;
}

static const char *RCC_tokname(RCC_State *S, char *buf) {
    RCC_Tok t = S->tok;
    const char *s;
    int n;
    if (t.k == RCC_T_EOF) return "end of file";
    if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
    n = RCC_spell(&t, &s);
    sprintf(buf, "'%.*s'", n > 60 ? 60 : n, s);
    return buf;
}

static void RCC_expect(RCC_State *S, int k) {
    char b[80];
    if (S->tok.k != k) RCC_error(S, S->tok.loc, "expected '%c' before %s", k, RCC_tokname(S, b));
    RCC_next(S);
}

/* ---- scopes and link symbols ---- */

static void RCC_bind(RCC_State *S, RCC_Sym *y, void *v, int kind) {
    RCC_Scope *c;
    if (S->level) {
        RCC_GROW(S, S->scope, S->nscope, S->cscope);
        c = &S->scope[S->nscope++];
        c->sym = y;
        c->kind = kind;
        c->old = kind ? (void *)y->tag : (void *)y->decl;
    }
    if (kind) y->tag = v;
    else y->decl = v;
}

static void RCC_unbind(RCC_State *S, int to) {
    while (S->nscope > to) {
        RCC_Scope *c = &S->scope[--S->nscope];
        if (c->kind) c->sym->tag = c->old;
        else c->sym->decl = c->old;
    }
}

static RCC_Decl *RCC_newdecl(RCC_State *S, int kind, RCC_Sym *name, RCC_Type *ty) {
    RCC_Decl *d = RCC_alloc(S, &S->perm, sizeof *d);
    d->kind = (uint8_t)kind;
    d->name = name;
    d->ty = ty;
    d->loc = S->tok.loc;
    d->scope = S->level;
    return d;
}

/* A function that generated code calls. C names start with '_' on macOS. */
static int RCC_libsym(RCC_State *S, const char *name) { return RCC_global(S, S->os == RCC_MACOS ? RCC_fmt(S, "_%s", name) : name); }

/* The link symbol of a function or a variable with static storage. */
static int RCC_link(RCC_State *S, RCC_Decl *d) {
    if (!d->link) {
        const char *n;
        int type, k;
        RCC_EXT_LINK(S, d)
        n = d->asmname ? d->asmname : !d->name ? ".L" : S->os == RCC_MACOS ? RCC_fmt(S, "_%s", d->name->name) : d->name->name;
        type = d->kind == RCC_D_FUNC ? RCC_ST_FUNC : d->tls ? RCC_ST_TLS : RCC_ST_OBJ;
        if (d->is_static) k = RCC_newsym(S, n, RCC_SEC_UNDEF, 0, 0, RCC_LOCAL, type);
        else k = RCC_global(S, n);
        if (!S->lsym[k].type) S->lsym[k].type = (uint8_t)type;
        if (d->weak) S->lsym[k].bind = RCC_WEAK;
        if (d->hidden) S->lsym[k].hidden = 1;
        if (d->dllexport) S->lsym[k].exported = 1;
        if (!S->lsym[k].decl || !(S->lsym[k].decl->defined & 1)) S->lsym[k].decl = d;
        d->link = k + 1;
    }
    return d->link - 1;
}

/* Called when emitted code or data refers to a symbol: functions whose output
   was delayed must now be written. */
static void RCC_need(RCC_State *S, RCC_Decl *d) {
    RCC_EXT_NEED(S, d)
    if (d && !d->used) {
        d->used = 1;
        if (d->body || d->fn) { d->next = S->pending; S->pending = d; }
    }
}

/* ---- tree construction ---- */

static RCC_Node *RCC_node(RCC_State *S, int op, RCC_Type *ty, RCC_Node *a, RCC_Node *b) {
    RCC_Node *n = RCC_alloc(S, &S->tmp, sizeof *n);
    n->op = (uint8_t)op;
    n->ty = ty;
    n->a = a;
    n->b = b;
    n->loc = a ? a->loc : S->tok.loc;
    return n;
}

static RCC_Node *RCC_num(RCC_State *S, RCC_Type *ty, int64_t v) {
    RCC_Node *n = RCC_node(S, RCC_N_CONST, ty, NULL, NULL);
    n->u.i = v;
    return n;
}

static RCC_Node *RCC_flt(RCC_State *S, RCC_Type *ty, long double v) {
    RCC_Node *n = RCC_node(S, RCC_N_FCONST, ty, NULL, NULL);
    n->u.f = RCC_alloc(S, &S->tmp, sizeof v);
    if (ty->kind == RCC_FLOAT) v = (float)v;
    else if (ty->kind == RCC_DOUBLE || S->ld64) v = (double)v;
    *n->u.f = v;
    return n;
}

static RCC_Node *RCC_slotnode(RCC_State *S, RCC_Type *ty, int slot) {
    RCC_Node *n = RCC_node(S, RCC_N_SLOT, ty, NULL, NULL);
    n->u.i = slot;
    return n;
}

static int64_t RCC_wrap(RCC_State *S, const RCC_Type *t, int64_t v) {
    if (t->bits) {
        int w = 64 - t->bits;
        v = (int64_t)((uint64_t)v << w);
        return RCC_isunsigned(S, t) ? (int64_t)((uint64_t)v >> w) : v >> w;
    }
    switch (RCC_memty(S, t)) {
    case RCC_I8: return (int8_t)v;
    case RCC_U8: return t->kind == RCC_BOOL ? v != 0 : (uint8_t)v;
    case RCC_I16: return (int16_t)v;
    case RCC_U16: return (uint16_t)v;
    case RCC_I32: return RCC_isunsigned(S, t) ? (int64_t)(uint32_t)v : (int32_t)v;
    default: return v;
    }
}

static RCC_Node *RCC_ccast(RCC_State *S, RCC_Node *n, RCC_Type *t);
static RCC_Node *RCC_cbinary(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc);
static RCC_Node *RCC_casgop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, int post, uint32_t loc);
static RCC_Node *RCC_cunary(RCC_State *S, int k, RCC_Node *n);
static RCC_Node *RCC_cpart(RCC_State *S, RCC_Node *n, int im);
static RCC_Node *RCC_cnode(RCC_State *S, RCC_Node *re, RCC_Node *im);
static RCC_Type *RCC_cplxof(RCC_State *S, RCC_Type *base);
static int RCC_isnumber(const RCC_Type *t);

/* Converts without checking that the conversion is allowed. */
static RCC_Node *RCC_cast(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Node *r;
    if ((t->cplx || n->ty->cplx) && t->kind != RCC_VOID) return RCC_ccast(S, n, t);
    if (n->ty->kind == t->kind && n->ty->bits == t->bits && t->kind != RCC_VOID && t->kind < RCC_PTR) {
        if (n->ty == t) return n;
        if (n->op == RCC_N_CONST) { n->ty = t; return n; }
    }
    if (n->op == RCC_N_CONST) {
        if (RCC_isflo(t)) return RCC_flt(S, t, RCC_isunsigned(S, n->ty) ? (long double)(uint64_t)n->u.i : (long double)n->u.i);
        if (RCC_isint(t) || t->kind == RCC_PTR) { r = RCC_num(S, t, RCC_wrap(S, t, n->u.i)); r->loc = n->loc; return r; }
    }
    if (n->op == RCC_N_FCONST) {
        long double f = *n->u.f;
        if (RCC_isflo(t)) return RCC_flt(S, t, f);
        if (t->kind == RCC_BOOL) return RCC_num(S, t, f != 0);
        if (RCC_isint(t)) return RCC_num(S, t, RCC_wrap(S, t, f >= 9223372036854775808.0L ? (int64_t)(uint64_t)f : (int64_t)f));
    }
    r = RCC_node(S, RCC_N_CAST, t, n, NULL);
    return r;
}

static int RCC_islval(const RCC_Node *n) {
    return n->op == RCC_N_VAR || n->op == RCC_N_DEREF || n->op == RCC_N_SLOT || (n->op == RCC_N_MEMBER && !n->sub) ||
           (n->op == RCC_N_REGION && n->sub);
}

static RCC_Node *RCC_addrof(RCC_State *S, RCC_Node *n) {
    if (n->op == RCC_N_DEREF) return RCC_node(S, RCC_N_CAST, RCC_ptrto(S, n->ty), n->a, NULL);
    return RCC_node(S, RCC_N_ADDR, RCC_ptrto(S, n->ty), n, NULL);
}

/* Folds a member of a constexpr structure. */
static RCC_Node *RCC_cexprmember(RCC_State *S, RCC_Node *n) {
    int64_t off = 0, v;
    RCC_Node *r = n;
    RCC_Decl *d;
    const RCC_LSym *y;
    const char *p;
    int z;
    for (; r->op == RCC_N_MEMBER; r = r->a) off += r->b->u.i;
    if (r->op != RCC_N_VAR || !((d = r->u.d)->forced & 8) || !d->link || !RCC_isscalar(n->ty) || n->ty->kind == RCC_LDOUBLE) return n;
    y = &S->lsym[d->link - 1];
    if (y->sec <= 0 || S->sec[y->sec].flags & RCC_S_BSS) return n;
    p = S->sec[y->sec].d.p + y->val + off;
    z = (int)RCC_sizeof(S, n->ty);
    if (n->ty->kind == RCC_FLOAT) { float f; memcpy(&f, p, 4); return RCC_flt(S, n->ty->uq, f); }
    if (n->ty->kind == RCC_DOUBLE) { double f; memcpy(&f, p, 8); return RCC_flt(S, n->ty->uq, f); }
    v = (int64_t)RCC_rd(p, z);
    if (n->u.fld->bitw >= 0) {
        int w = 64 - n->u.fld->bitw;
        v = (int64_t)((uint64_t)v >> n->u.fld->bitpos << w);
        v = RCC_isunsigned(S, n->ty) ? (int64_t)((uint64_t)v >> w) : v >> w;
    }
    r = RCC_num(S, n->ty->uq, RCC_wrap(S, n->ty, v));
    r->loc = n->loc;
    return r;
}

/* Arrays and functions become pointers when used as values. */
static RCC_Node *RCC_decay(RCC_State *S, RCC_Node *n) {
    if (n->ty->kind == RCC_ARRAY) {
        RCC_Node *r = RCC_addrof(S, n);
        r->ty = RCC_ptrto(S, n->ty->base);
        return r;
    }
    if (n->ty->kind == RCC_FUNC) return RCC_addrof(S, n);
    if (n->op == RCC_N_VAR && n->u.d->cval) {
        RCC_Node *r = RCC_node(S, RCC_N_CONST, n->ty, NULL, NULL);
        *r = *n->u.d->cval;
        r->loc = n->loc;
        return r;
    }
    return n->op == RCC_N_MEMBER ? RCC_cexprmember(S, n) : n;
}

/* The type a bit-field promotes to, or NULL if it is too wide for that. The
   value of an assignment to one counts as a bit-field too. */
static RCC_Type *RCC_bfpromo(RCC_State *S, const RCC_Node *n) {
    int w;
    while (n->op == RCC_N_COMMA || n->op == RCC_N_ASSIGN || n->op == RCC_N_ASGOP || n->op == RCC_N_POSTOP) n = n->op == RCC_N_COMMA ? n->b : n->a;
    w = n->op == RCC_N_MEMBER ? n->u.fld->bitw : -1;
    if (w < 0 || w > 32 || n->ty->bits) return NULL;
    return &S->types[w == 32 && RCC_isunsigned(S, n->ty) ? RCC_UINT : RCC_INT];
}

/* A value whose truth is asked for. */
static RCC_Node *RCC_truth(RCC_State *S, RCC_Node *n, uint32_t loc) {
    n = RCC_decay(S, n);
    if (n->ty->cplx) n = RCC_cast(S, n, &S->types[RCC_BOOL]);
    if (!RCC_isscalar(n->ty)) RCC_error(S, loc, "condition is not a scalar");
    return n;
}

static RCC_Node *RCC_promote(RCC_State *S, RCC_Node *n) {
    RCC_Type *t = RCC_bfpromo(S, n);
    if (t) return RCC_cast(S, n, t);
    if (n->ty->kind >= RCC_BOOL && n->ty->kind < RCC_INT && !n->ty->bits) return RCC_cast(S, n, &S->types[RCC_INT]);
    return n;
}

static RCC_Type *RCC_common(RCC_State *S, const RCC_Type *a, const RCC_Type *b) {
    int x = a->kind, y = b->kind, k;
    if (RCC_isflo(a) || RCC_isflo(b)) return &S->types[x > y ? x : y];
    if (a->bits || b->bits) {
        if (!a->bits && x < RCC_INT) return RCC_common(S, &S->types[RCC_INT], b);
        if (!b->bits && y < RCC_INT) return RCC_common(S, a, &S->types[RCC_INT]);
    }
    if (a->bits || b->bits) { /* the wider one; of equal ones, the ordinary one, and unsigned if either is */
        int p = a->bits ? a->bits : (int)RCC_sizeof(S, a) * 8, q = b->bits ? b->bits : (int)RCC_sizeof(S, b) * 8, u = RCC_isunsigned(S, a) || RCC_isunsigned(S, b);
        if (p != q) return p > q ? a->uq : b->uq;
        if (!a->bits) return &S->types[x - RCC_isunsigned(S, a) + u];
        if (!b->bits) return &S->types[y - RCC_isunsigned(S, b) + u];
        return RCC_isunsigned(S, a) ? a->uq : b->uq;
    }
    if (x < RCC_INT) x = RCC_INT;
    if (y < RCC_INT) y = RCC_INT;
    k = x > y ? x : y;
    if (x > y) x = y;
    /* a signed type that cannot hold the other, unsigned, operand */
    if (!RCC_isunsigned(S, &S->types[k]) && RCC_isunsigned(S, &S->types[x]) && RCC_sizeof(S, &S->types[k]) == RCC_sizeof(S, &S->types[x])) k++;
    return &S->types[k];
}

/* A folded integer operation on operands of type t. */
static RCC_Node *RCC_arith(RCC_State *S, int op, RCC_Type *t, RCC_Node *a, RCC_Node *b) {
    int ok = 0, cmp = RCC_iscmp(op);
    RCC_Type *rt = cmp ? &S->types[RCC_INT] : t;
    if (a->op == RCC_N_CONST && b->op == RCC_N_CONST && !(op >= RCC_FADD && op <= RCC_FNEG) && !(op >= RCC_FEQ && op <= RCC_FGE)) {
        int ty = RCC_irty(S, t);
        int64_t x = ty == RCC_I32 ? (int32_t)a->u.i : a->u.i, y = ty == RCC_I32 ? (int32_t)b->u.i : b->u.i;
        int64_t v = RCC_fold(op, ty, x, y, &ok);
        if (ok && !RCC_EXT_NOFOLD(S, op, t, x, y)) { RCC_Node *r = RCC_num(S, rt, cmp ? v : RCC_wrap(S, t, v)); r->loc = a->loc; return r; }
    }
    if (a->op == RCC_N_FCONST && b->op == RCC_N_FCONST) {
        long double x = *a->u.f, y = *b->u.f;
        int d = t->kind != RCC_LDOUBLE || S->ld64;
        ok = 1;
        switch (op) {
        case RCC_FADD: x = d ? (double)x + (double)y : x + y; break;
        case RCC_FSUB: x = d ? (double)x - (double)y : x - y; break;
        case RCC_FMUL: x = d ? (double)x * (double)y : x * y; break;
        case RCC_FDIV: if (y == 0 && !S->scope) ok = 0; else x = d ? (double)x / (double)y : x / y; break;
        case RCC_FEQ: ok = x == y; return RCC_num(S, rt, ok);
        case RCC_FNE: ok = x != y; return RCC_num(S, rt, ok);
        case RCC_FLT: ok = x < y; return RCC_num(S, rt, ok);
        case RCC_FLE: ok = x <= y; return RCC_num(S, rt, ok);
        case RCC_FGT: ok = x > y; return RCC_num(S, rt, ok);
        case RCC_FGE: ok = x >= y; return RCC_num(S, rt, ok);
        default: ok = 0;
        }
        if (ok) return RCC_flt(S, t, x);
    }
    if (rt->bits) return RCC_node(S, RCC_N_CAST, rt, RCC_node(S, op, RCC_bitbase(S, rt), a, b), NULL);
    return RCC_node(S, op, rt, a, b);
}

static RCC_Node *RCC_sizenode(RCC_State *S, RCC_Type *t) {
    if (t->vla) {
        RCC_Node *n = RCC_node(S, RCC_N_VLASIZE, S->t_size, NULL, NULL);
        n->u.i = t->vlaslot;
        return n;
    }
    return RCC_num(S, S->t_size, t->kind == RCC_VOID ? 1 : RCC_sizeof(S, t));
}

static void RCC_needcomplete(RCC_State *S, const RCC_Type *t, uint32_t loc) {
    if (!RCC_complete(t) && t->kind != RCC_VOID && t->kind != RCC_FUNC) RCC_error(S, loc, "incomplete type");
}

/* pointer + integer */
static RCC_Node *RCC_ptradd(RCC_State *S, RCC_Node *p, RCC_Node *i, int neg) {
    RCC_Type *sz = &S->types[RCC_LLONG];
    RCC_needcomplete(S, p->ty->base, p->loc);
    i = RCC_arith(S, RCC_MUL, sz, RCC_cast(S, i, sz), RCC_cast(S, RCC_sizenode(S, p->ty->base), sz));
    if (neg) i = RCC_arith(S, RCC_SUB, sz, RCC_num(S, sz, 0), i);
    if (p->op == RCC_N_CONST && i->op == RCC_N_CONST) return RCC_num(S, p->ty, p->u.i + i->u.i);
    if (i->op == RCC_N_CONST && p->op == RCC_ADD && p->b->op == RCC_N_CONST) { i->u.i += p->b->u.i; p = RCC_node(S, RCC_N_CAST, p->ty, p->a, NULL); }
    return RCC_node(S, RCC_ADD, p->ty, p, i);
}

static int RCC_isnull(const RCC_Node *n) {
    if (n->op == RCC_N_CAST && n->ty->kind == RCC_PTR && n->ty->base->kind == RCC_VOID) n = n->a;
    return n->op == RCC_N_CONST && !n->u.i;
}

static RCC_Node *RCC_binary(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Type *t, *ti = &S->types[RCC_INT];
    int u, f, op = 0;
    a = RCC_decay(S, a);
    b = RCC_decay(S, b);
    if (k == RCC_T_LAND || k == RCC_T_LOR) {
        RCC_Node *n;
        a = RCC_truth(S, a, loc);
        b = RCC_truth(S, b, loc);
        if (a->op == RCC_N_CONST) {
            if ((k == RCC_T_LAND) == !a->u.i) return RCC_num(S, ti, k == RCC_T_LOR);
            if (b->op == RCC_N_CONST) return RCC_num(S, ti, b->u.i != 0);
        }
        n = RCC_node(S, k == RCC_T_LAND ? RCC_N_LAND : RCC_N_LOR, ti, a, b);
        return n;
    }
    if (a->ty->cplx || b->ty->cplx) return RCC_cbinary(S, k, a, b, loc);
    if (k == RCC_T_SHL || k == RCC_T_SHR) {
        if (!RCC_isint(a->ty) || !RCC_isint(b->ty)) goto bad;
        a = RCC_promote(S, a);
        t = a->ty->uq;
        b = RCC_cast(S, b, ti);
        return RCC_arith(S, k == RCC_T_SHL ? RCC_SHL : RCC_isunsigned(S, t) ? RCC_SHR : RCC_SAR, t, a, b);
    }
    if (a->ty->kind == RCC_PTR || b->ty->kind == RCC_PTR) {
        if (k == '+' && RCC_isint(b->ty)) return RCC_ptradd(S, a, b, 0);
        if (k == '+' && RCC_isint(a->ty)) return RCC_ptradd(S, b, a, 0);
        if (k == '-' && RCC_isint(b->ty)) return RCC_ptradd(S, a, b, 1);
        if (k == '-' && a->ty->kind == b->ty->kind) {
            RCC_needcomplete(S, a->ty->base, loc);
            t = S->t_ptrdiff;
            return RCC_arith(S, RCC_DIVS, t, RCC_arith(S, RCC_SUB, t, RCC_cast(S, a, t), RCC_cast(S, b, t)), RCC_cast(S, RCC_sizenode(S, a->ty->base), t));
        }
        if (k == '<' || k == '>' || (k >= RCC_T_LE && k <= RCC_T_NE)) {
            if (!RCC_isscalar(a->ty) || !RCC_isscalar(b->ty) || RCC_isflo(a->ty) || RCC_isflo(b->ty)) goto bad;
            if (a->ty->kind != b->ty->kind ? !RCC_isnull(a) && !RCC_isnull(b)
                : !RCC_same(a->ty->base, b->ty->base, 0) && a->ty->base->kind != RCC_VOID && b->ty->base->kind != RCC_VOID && !RCC_isnull(a) && !RCC_isnull(b))
                RCC_warn(S, loc, a->ty->kind != b->ty->kind ? "comparison between pointer and integer" : "comparison of distinct pointer types");
            t = S->t_size;
            a = RCC_cast(S, a, t);
            b = RCC_cast(S, b, t);
            goto cmp;
        }
        goto bad;
    }
    if (!RCC_isarith(a->ty) || !RCC_isarith(b->ty)) goto bad;
    a = RCC_promote(S, a);
    b = RCC_promote(S, b);
    t = RCC_common(S, a->ty, b->ty);
    a = RCC_cast(S, a, t);
    b = RCC_cast(S, b, t);
cmp:
    u = RCC_isunsigned(S, t);
    f = RCC_isflo(t);
    switch (k) {
    case '+': op = f ? RCC_FADD : RCC_ADD; break;
    case '-': op = f ? RCC_FSUB : RCC_SUB; break;
    case '*': op = f ? RCC_FMUL : RCC_MUL; break;
    case '/': op = f ? RCC_FDIV : u ? RCC_DIVU : RCC_DIVS; break;
    case '%': op = u ? RCC_REMU : RCC_REMS; break;
    case '&': op = RCC_AND; break;
    case '|': op = RCC_OR; break;
    case '^': op = RCC_XOR; break;
    case '<': op = f ? RCC_FLT : u ? RCC_LTU : RCC_LTS; break;
    case '>': op = f ? RCC_FGT : u ? RCC_GTU : RCC_GTS; break;
    case RCC_T_LE: op = f ? RCC_FLE : u ? RCC_LEU : RCC_LES; break;
    case RCC_T_GE: op = f ? RCC_FGE : u ? RCC_GEU : RCC_GES; break;
    case RCC_T_EQ: op = f ? RCC_FEQ : RCC_EQ; break;
    case RCC_T_NE: op = f ? RCC_FNE : RCC_NE; break;
    }
    if (f && (k == '%' || k == '&' || k == '|' || k == '^')) goto bad;
    if ((k == '/' || k == '%') && b->op == RCC_N_CONST && !b->u.i) RCC_warn(S, loc, "division by zero");
    a = RCC_arith(S, op, t, a, b);
    a->loc = loc;
    return a;
bad:
    RCC_error(S, loc, "invalid operands to binary operator");
    return a;
}

/* Implicit conversion, as if by assignment. */
static RCC_Node *RCC_coerce(RCC_State *S, RCC_Node *n, RCC_Type *t, const char *what) {
    RCC_Type *f;
    n = RCC_decay(S, n);
    f = n->ty;
    if (t->cplx || f->cplx) {
        if (!RCC_isnumber(t) || !RCC_isnumber(f)) RCC_error(S, n->loc, "incompatible types in %s", what);
        return RCC_cast(S, n, t->uq);
    }
    if (RCC_isrec(t) || RCC_isrec(f)) {
        if (!RCC_same(t, f, 0)) RCC_error(S, n->loc, "incompatible types in %s", what);
        return n;
    }
    if ((t->kind == RCC_PTR && t->isenum) ? !((f->kind == RCC_PTR && f->isenum) || (n->op == RCC_N_CONST && !n->u.i)) : f->kind == RCC_PTR && f->isenum && t->kind != RCC_PTR && t->kind != RCC_BOOL)
        RCC_error(S, n->loc, "incompatible types in %s", what);
    if (f->kind == RCC_VOID || t->kind == RCC_VOID || t->kind == RCC_ARRAY) RCC_error(S, n->loc, "invalid use of void or array in %s", what);
    if (t->kind == RCC_PTR && f->kind == RCC_PTR) {
        RCC_Type *a = t->base, *b = f->base;
        if (a->kind != RCC_VOID && b->kind != RCC_VOID && !RCC_same(a, b, 0) &&
            !(RCC_isint(a) && RCC_isint(b) && RCC_sizeof(S, a) == RCC_sizeof(S, b) && !S->wall))
            RCC_warn(S, n->loc, "incompatible pointer types in %s", what);
        else if (RCC_quals(b) & ~RCC_quals(a) & (RCC_CONST | RCC_VOLATILE))
            RCC_warn(S, n->loc, "%s discards qualifiers from pointer target", what);
    } else if (t->kind == RCC_PTR ? !(n->op == RCC_N_CONST && !n->u.i) : f->kind == RCC_PTR && t->kind != RCC_BOOL) {
        if (RCC_isflo(t) || RCC_isflo(f)) RCC_error(S, n->loc, "incompatible types in %s", what);
        RCC_warn(S, n->loc, "%s converts between pointer and integer without a cast", what);
    }
    return RCC_cast(S, n, t->uq);
}

/* ---- initializer-independent helpers ---- */

static RCC_Node *RCC_constnode(RCC_State *S) {
    RCC_Node *n = RCC_decay(S, RCC_cond(S));
    if (n->op != RCC_N_CONST || !(RCC_isint(n->ty) || n->ty->kind == RCC_PTR)) RCC_error(S, n->loc, "expected an integer constant expression");
    return n;
}

static int64_t RCC_constexpr(RCC_State *S) {
    RCC_EXT_CONST(S)
    return RCC_constnode(S)->u.i;
}

/* Runs code generation in blocks that are detached from the current position
   until the resulting node is evaluated. */
typedef struct { int cur, tail, first; } RCC_Region;

static RCC_Region RCC_region(RCC_State *S) {
    RCC_Region r;
    r.cur = S->cur;
    r.tail = S->f->tail;
    r.first = RCC_newblk(S);
    S->f->tail = S->cur = r.first;
    return r;
}

static RCC_Node *RCC_endregion(RCC_State *S, RCC_Region r, RCC_Node *val, RCC_Type *ty) {
    RCC_Node *n = RCC_node(S, RCC_N_REGION, ty, val, NULL);
    if (!S->cur) RCC_start(S, RCC_newblk(S));
    n->u.r.first = r.first;
    n->u.r.last = S->f->tail;
    n->u.r.val = S->cur;
    S->f->tail = r.tail;
    S->cur = r.cur;
    return n;
}

/* ---- literals ---- */

/* Joins adjacent string literals. Returns the bytes (with terminator) in the
   target encoding and sets the element type and count. */
static char *RCC_strlit(RCC_State *S, RCC_Type **elem, int64_t *len) {
    RCC_Buf b = {0};
    RCC_Tok parts[16], *p = parts, *big;
    int n = 0, cap = 16, i, kind = 0, w, raw;
    char *r;
    while (S->tok.k == RCC_T_STR || S->tok.k == RCC_K___func__ || S->tok.k == RCC_K___FUNCTION__) {
        if (S->tok.k != RCC_T_STR) break;
        if (n == cap) {
            big = RCC_alloc(S, &S->tmp, (size_t)cap * 2 * sizeof *big);
            memcpy(big, p, (size_t)cap * sizeof *big);
            p = big;
            cap *= 2;
        }
        i = RCC_litprefix(&S->tok);
        if (i && (i != '8' || (S->std >= 2023 && !kind && !RCC_CXX(S)))) kind = i;
        p[n++] = S->tok;
        RCC_next(S);
    }
    *elem = &S->types[RCC_CHAR];
    if (kind == 'L') *elem = S->t_wchar;
    if (kind == 'u') *elem = &S->types[RCC_USHORT];
    if (kind == 'U') *elem = &S->types[RCC_UINT];
    if (kind == '8') { *elem = &S->types[RCC_UCHAR]; kind = 0; }
    w = (int)RCC_sizeof(S, *elem);
    for (i = 0; i < n; i++) {
        const char *s = p[i].u.s + 1, *e = p[i].u.s + p[i].len - 1;
        int pre = RCC_litprefix(&p[i]);
        if (pre) s += pre == '8' ? 2 : 1;
        while (s < e) {
            uint32_t c;
            if (!kind && *s != '\\') {
                const char *q = memchr(s, '\\', (size_t)(e - s));
                if (!q) q = e;
                RCC_put(S, &b, s, (size_t)(q - s));
                s = q;
                continue;
            }
            raw = s[1] == 'u' || s[1] == 'U';
            c = RCC_getchar(S, &s, kind != 0, &raw, p[i].loc);
            if (kind) {
                if (w == 2 && c > 0xffff) { RCC_putint(S, &b, 0xd800 + ((c - 0x10000) >> 10), 2); c = 0xdc00 + (c & 0x3ff); }
                RCC_putint(S, &b, c, w);
            } else if (raw || c < 128) {
                RCC_putint(S, &b, c, 1);
            } else RCC_pututf8(S, &b, c); /* \u escape */
        }
    }
    RCC_putint(S, &b, 0, w);
    *len = (int64_t)b.n / w;
    r = RCC_alloc(S, &S->tmp, b.n);
    memcpy(r, b.p, b.n);
    free(b.p);
    return r;
}

/* Puts constant data in a section and returns its link symbol. */
static int RCC_blob(RCC_State *S, int sec, const void *p, size_t n, int align) {
    RCC_Sec *s = &S->sec[sec];
    if (align > s->align) s->align = align;
    RCC_padto(S, &s->d, RCC_ALIGN(s->d.n, (size_t)align));
    RCC_put(S, &s->d, p, n);
    return RCC_newsym(S, ".L", sec, s->d.n - n, n, RCC_LOCAL, RCC_ST_OBJ);
}

static RCC_Node *RCC_strnode(RCC_State *S, const char *s, RCC_Type *elem, int64_t len) {
    RCC_Decl *d = RCC_newdecl(S, RCC_D_VAR, NULL, RCC_arrayof(S, elem, len));
    RCC_Node *n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
    int w = (int)RCC_sizeof(S, elem);
    d->link = RCC_blob(S, RCC_RODATA, s, (size_t)(len * w), w) + 1;
    n->u.d = d;
    return n;
}

static RCC_Node *RCC_number(RCC_State *S) {
    RCC_Tok *t = &S->tok;
    uint64_t v;
    int suf, dec, k;
    char small[128], *b = small, *e;
    for (k = t->len; k > 1 && (t->u.s[k - 1] | 32) >= 'f'; k--) /* GNU: 1.0i, 2if, 3Li */
        if (((t->u.s[k - 1] | 32) == 'i' && (k == t->len || t->u.s[k] != '6')) || (t->u.s[k - 1] | 32) == 'j') {
            RCC_Tok save = *t;
            RCC_Node *n;
            memcpy(b, t->u.s, (size_t)(k = t->len < 120 ? t->len : 120));
            for (dec = suf = 0; dec < k; dec++) if ((b[dec] | 32) != 'i' && (b[dec] | 32) != 'j') b[suf++] = b[dec];
            t->u.s = b;
            t->len = suf;
            n = RCC_number(S);
            *t = save;
            return RCC_cnode(S, RCC_cast(S, RCC_num(S, &S->types[RCC_INT], 0), n->ty), n);
        }
    if (RCC_intconst(S, t, &v, &suf, &dec)) {
        int u = suf & 1, l = suf >> 1;
        if (suf & 8) { /* the narrowest that holds the value */
            for (k = 1; k < 64 && v >> k; k++) {}
            if (!u && k == 64 && v >> 63) RCC_error(S, t->loc, "no _BitInt can hold this number");
            return RCC_num(S, RCC_bitint(S, u ? k : k + 1, u, t->loc), (int64_t)v);
        }
        /* the first type in the list that can hold the value */
        k = l >= 2 ? RCC_LLONG : l ? RCC_LONG : RCC_INT;
        for (;; k += 2) {
            uint64_t max = RCC_sizeof(S, &S->types[k]) == 4 ? 0x7fffffff : INT64_MAX;
            if (!u && v <= max) break;
            if ((u || !dec) && v <= max * 2 + 1) { k++; break; }
            if (k >= RCC_LLONG) { k = RCC_ULLONG; break; }
        }
        return RCC_num(S, &S->types[k], (int64_t)v);
    }
    if (t->len > 1 && (t->u.s[1] | 32) == 'x') RCC_since(S, t->loc, 1999, 2017, 1, "a hexadecimal floating constant");
    if (t->len > 120) b = RCC_alloc(S, &S->tmp, (size_t)t->len + 1);
    memcpy(b, t->u.s, (size_t)t->len);
    b[t->len] = 0;
    k = b[t->len - 1] | 32;
    if (k == 'f' && !(b[1] == 'x' || b[1] == 'X')) k = RCC_FLOAT;
    else if (k == 'f') k = strpbrk(b, "pP") ? RCC_FLOAT : RCC_DOUBLE;
    else k = k == 'l' ? RCC_LDOUBLE : RCC_DOUBLE;
    if (k != RCC_DOUBLE) b[t->len - 1] = 0;
    {
        long double f = k == RCC_LDOUBLE ? strtold(b, &e) : k == RCC_FLOAT ? (long double)strtof(b, &e) : (long double)strtod(b, &e);
        if (*e) RCC_error(S, t->loc, "invalid number '%.*s'", t->len, t->u.s);
        return RCC_flt(S, &S->types[k], f);
    }
}

/* ---- builtins ---- */

enum {
    RCC_B_NONE, RCC_B_va_start, RCC_B_va_end, RCC_B_va_arg, RCC_B_va_copy, RCC_B_offsetof, RCC_B_expect, RCC_B_constant_p,
    RCC_B_alloca, RCC_B_unreachable, RCC_B_trap, RCC_B_types_compatible_p, RCC_B_choose_expr,
    RCC_B_frame_address, RCC_B_return_address, RCC_B_prefetch, RCC_B_object_size, RCC_B_atomic,
    RCC_B_inf, RCC_B_inff, RCC_B_infl, RCC_B_nan, RCC_B_nanf, RCC_B_nanl, RCC_B_real, RCC_B_imag, RCC_B_complex, RCC_B_pause,
    /* from here on: evaluated by RCC_genbuiltin */
    RCC_B_bswap16, RCC_B_bswap32, RCC_B_bswap64, RCC_B_clz, RCC_B_clzll, RCC_B_ctz, RCC_B_ctzll,
    RCC_B_add_overflow, RCC_B_sub_overflow, RCC_B_mul_overflow,
    RCC_B_popcount, RCC_B_popcountll, RCC_B_parity, RCC_B_parityll, RCC_B_ffs, RCC_B_abs, RCC_B_labs, RCC_B_llabs, RCC_B_isnan, RCC_B_isinf, RCC_B_isfinite, RCC_B_signbit, RCC_B_fabs, RCC_B_sqrt
};

static const struct { const char *name; int id; } RCC_builtins[] = {
    {"complex", RCC_B_complex}, {"va_start", RCC_B_va_start}, {"va_end", RCC_B_va_end}, {"va_arg", RCC_B_va_arg}, {"va_copy", RCC_B_va_copy},
    {"offsetof", RCC_B_offsetof}, {"expect", RCC_B_expect}, {"constant_p", RCC_B_constant_p}, {"alloca", RCC_B_alloca},
    {"unreachable", RCC_B_unreachable}, {"trap", RCC_B_trap}, {"types_compatible_p", RCC_B_types_compatible_p},
    {"choose_expr", RCC_B_choose_expr}, {"frame_address", RCC_B_frame_address}, {"return_address", RCC_B_return_address},
    {"prefetch", RCC_B_prefetch}, {"object_size", RCC_B_object_size}, {"ia32_pause", RCC_B_pause},
    {"inf", RCC_B_inf}, {"inff", RCC_B_inff}, {"infl", RCC_B_infl}, {"huge_val", RCC_B_inf}, {"huge_valf", RCC_B_inff},
    {"huge_vall", RCC_B_infl}, {"nan", RCC_B_nan}, {"nanf", RCC_B_nanf}, {"nanl", RCC_B_nanl},
    {"bswap16", RCC_B_bswap16}, {"bswap32", RCC_B_bswap32}, {"bswap64", RCC_B_bswap64}, {"clz", RCC_B_clz},
    {"clzl", RCC_B_clzll}, {"clzll", RCC_B_clzll}, {"ctz", RCC_B_ctz}, {"ctzl", RCC_B_ctzll}, {"ctzll", RCC_B_ctzll},
    {"popcount", RCC_B_popcount}, {"popcountl", RCC_B_popcountll}, {"popcountll", RCC_B_popcountll}, {"parity", RCC_B_parity}, {"parityl", RCC_B_parityll}, {"parityll", RCC_B_parityll}, {"ffs", RCC_B_ffs},
    {"abs", RCC_B_abs}, {"labs", RCC_B_labs}, {"llabs", RCC_B_llabs},
    {"isnan", RCC_B_isnan}, {"isinf", RCC_B_isinf}, {"isinf_sign", RCC_B_isinf}, {"isfinite", RCC_B_isfinite}, {"signbit", RCC_B_signbit},
    {"signbitf", RCC_B_signbit}, {"signbitl", RCC_B_signbit}, {"fabs", RCC_B_fabs}, {"fabsf", RCC_B_fabs}, {"fabsl", RCC_B_fabs},
    {"add_overflow", RCC_B_add_overflow}, {"sub_overflow", RCC_B_sub_overflow}, {"mul_overflow", RCC_B_mul_overflow},
    {"sqrt", RCC_B_sqrt}, {"sqrtf", RCC_B_sqrt}, {"sqrtl", RCC_B_sqrt}};

/* Library functions that __builtin_X may name without a declaration of X.
   Signature letters: result first; p pointer, z size_t, i int, l long, L long long, v void, d double. */
static const char *const RCC_libfns[] = {
    "memcpy\0pppz", "memmove\0pppz", "memset\0ppiz", "memcmp\0ippz", "memchr\0ppiz", "strlen\0zp", "strcmp\0ipp", "strncmp\0ippz",
    "strcpy\0ppp", "strncpy\0pppz", "strcat\0ppp", "strchr\0ppi", "strrchr\0ppi", "strstr\0ppp", "strpbrk\0ppp", "index\0ppi", "rindex\0ppi", "abort\0v", "exit\0vi", "malloc\0pz", "free\0vp", "calloc\0pzz",
    "realloc\0ppz", "printf\0ip.", "sprintf\0ipp.", "snprintf\0ipzp.", "alloca\0pz", "puts\0ip", "putchar\0ii", "floor\0dd", "ceil\0dd", "pow\0ddd", "sin\0dd", "cos\0dd", "exp\0dd", "log\0dd", "copysign\0ddd",
    "acos\0dd", "asin\0dd", "atan\0dd", "cosh\0dd", "sinh\0dd", "tanh\0dd", "tan\0dd", "acosh\0dd", "asinh\0dd", "atanh\0dd", "exp2\0dd", "expm1\0dd", "log10\0dd", "log1p\0dd", "log2\0dd", "logb\0dd",
    "cbrt\0dd", "erf\0dd", "erfc\0dd", "tgamma\0dd", "lgamma\0dd", "rint\0dd", "nearbyint\0dd", "round\0dd", "trunc\0dd", "atan2\0ddd", "fmod\0ddd", "hypot\0ddd", "remainder\0ddd", "nextafter\0ddd",
    "fdim\0ddd", "fmax\0ddd", "fmin\0ddd", "fma\0dddd", "frexp\0ddp", "modf\0ddp", "remquo\0dddp", "ldexp\0ddi", "scalbn\0ddi", "scalbln\0ddl", "ilogb\0id", "lrint\0ld", "lround\0ld", "llrint\0Ld", "llround\0Ld"};

static int RCC_find_builtin(const RCC_Sym *y) {
    size_t i;
    const char *n = y->name;
    if (!strncmp(n, "__builtin_", 10)) {
        for (i = 0; i < sizeof RCC_builtins / sizeof *RCC_builtins; i++)
            if (!strcmp(n + 10, RCC_builtins[i].name)) return RCC_builtins[i].id;
    } else if (!strcmp(n, "alloca")) {
        return RCC_B_alloca;
    } else if (!strcmp(n, "__real__") || !strcmp(n, "__real")) {
        return RCC_B_real;
    } else if (!strcmp(n, "__imag__") || !strcmp(n, "__imag")) {
        return RCC_B_imag;
    } else if (!strncmp(n, "__atomic_", 9) || !strncmp(n, "__sync_", 7)) {
        return RCC_B_atomic;
    }
    return 0;
}

/* The signature of the function, or NULL. *fl: what d stands for, in the versions for float and long double. */
static const char *RCC_libsig(const char *name, int *fl) {
    size_t i, n;
    for (i = 0; i < sizeof RCC_libfns / sizeof *RCC_libfns; i++) {
        const char *s = RCC_libfns[i];
        n = strlen(s);
        if (strncmp(s, name, n)) continue;
        s += n + 1;
        *fl = name[n] == 'f' ? RCC_FLOAT : name[n] == 'l' ? RCC_LDOUBLE : RCC_DOUBLE;
        if (!name[n] || (!name[n + 1] && *fl != RCC_DOUBLE && strchr(s, 'd'))) return s;
    }
    return NULL;
}

static RCC_Type *RCC_sigtype(RCC_State *S, int c, int fl) {
    return c == 'p' ? S->t_voidp : c == 'z' ? S->t_size : &S->types[c == 'i' ? RCC_INT : c == 'd' ? fl : c == 'l' ? RCC_LONG : c == 'L' ? RCC_LLONG : RCC_VOID];
}

static RCC_Decl *RCC_libdecl(RCC_State *S, RCC_Sym *y) {
    RCC_Decl *d;
    const char *s;
    int fl;
    if (y->decl) return y->decl;
    if ((s = RCC_libsig(y->name, &fl)) != NULL) {
        {
            RCC_Type *t = RCC_newtype(S, RCC_FUNC, NULL);
            RCC_Field **pf = &t->params;
            int j;
            for (j = 0; s[j]; j++) {
                RCC_Type *p = RCC_sigtype(S, s[j], fl);
                if (s[j] == '.') { t->variadic = 1; break; }
                if (!j) { t->base = p; continue; }
                *pf = RCC_alloc(S, &S->perm, sizeof **pf);
                (*pf)->ty = p;
                (*pf)->bitw = -1;
                pf = &(*pf)->next;
            }
            d = RCC_newdecl(S, RCC_D_FUNC, y, t);
            return d;
        }
    }
    return NULL;
}

static RCC_Node *RCC_member_node(RCC_State *S, RCC_Node *a, RCC_Sym *name, uint32_t loc) {
    int64_t off = 0;
    RCC_Field *f;
    RCC_Node *n;
    if (!RCC_isrec(a->ty)) RCC_error(S, loc, "member '%s' of something that is not a struct or union", name->name);
    if (!a->ty->rec->complete) RCC_error(S, loc, "incomplete type");
    f = RCC_member(a->ty->rec, name, &off);
    if (!f) RCC_error(S, loc, "no member named '%s'", name->name);
    n = RCC_node(S, RCC_N_MEMBER, RCC_qualify(S, f->ty, a->ty->quals & (RCC_CONST | RCC_VOLATILE)), a, RCC_num(S, S->t_size, off));
    n->u.fld = f;
    n->sub = !RCC_islval(a);
    n->loc = loc;
    return n;
}

static RCC_Node *RCC_bnode(RCC_State *S, int id, RCC_Node *a) {
    RCC_Node *n = RCC_node(S, RCC_N_BUILTIN, &S->types[RCC_INT], a, NULL);
    n->sub = (uint8_t)id;
    return n;
}

/* va_list is an array type on x64 Linux, so it may already be a pointer. */
static RCC_Node *RCC_vaptr(RCC_State *S, RCC_Node *n) {
    if (n->ty->kind == RCC_ARRAY) return RCC_decay(S, n);
    if (S->t_valist->kind == RCC_ARRAY) return n;
    return RCC_addrof(S, n);
}

static RCC_Node *RCC_builtin(RCC_State *S, int id, uint32_t loc) {
    RCC_Node *a = NULL, *b, *n;
    RCC_Type *t, *ti = &S->types[RCC_INT];
    RCC_expect(S, '(');
    switch (id) {
    case RCC_B_va_start: case RCC_B_va_end:
        a = RCC_vaptr(S, RCC_assign(S));
        if (id == RCC_B_va_start) {
            if (!S->f || !S->f->variadic) RCC_error(S, loc, "va_start in a function without '...'");
            if (RCC_accept(S, ',')) RCC_assign(S);
        }
        n = id == RCC_B_va_start ? RCC_node(S, RCC_N_VASTART, &S->types[RCC_VOID], a, NULL) : RCC_cast(S, a, &S->types[RCC_VOID]);
        break;
    case RCC_B_va_copy:
        a = RCC_vaptr(S, RCC_assign(S));
        RCC_expect(S, ',');
        b = RCC_vaptr(S, RCC_assign(S));
        n = RCC_node(S, RCC_N_VACOPY, &S->types[RCC_VOID], a, b);
        break;
    case RCC_B_va_arg:
        a = RCC_vaptr(S, RCC_assign(S));
        RCC_expect(S, ',');
        t = RCC_typename(S);
        n = RCC_node(S, RCC_N_VAARG, t, a, NULL);
        break;
    case RCC_B_offsetof: {
        t = RCC_typename(S);
        a = RCC_node(S, RCC_N_DEREF, t, RCC_num(S, RCC_ptrto(S, t), 0), NULL);
        n = RCC_num(S, S->t_size, 0);
        RCC_expect(S, ',');
        for (;;) {
            if (S->tok.k == RCC_T_ID) {
                a = RCC_member_node(S, a, S->tok.u.id, loc);
                n->u.i += a->b->u.i;
                RCC_next(S);
            }
            if (RCC_accept(S, '[')) {
                b = RCC_expr(S);
                RCC_expect(S, ']');
                if (a->ty->kind != RCC_ARRAY) RCC_error(S, loc, "invalid offsetof");
                a = RCC_node(S, RCC_N_DEREF, a->ty->base, a, NULL);
                b = RCC_binary(S, '*', RCC_cast(S, b, S->t_size), RCC_sizenode(S, a->ty), loc);
                if (b->op == RCC_N_CONST) n->u.i += b->u.i;
                else { RCC_expect(S, ')'); return RCC_binary(S, '+', n, b, loc); }
            } else if (!RCC_accept(S, '.')) {
                break;
            }
        }
        break;
    }
    case RCC_B_expect:
        n = RCC_cast(S, RCC_assign(S), &S->types[RCC_LONG]);
        RCC_expect(S, ',');
        a = RCC_assign(S);
        if (a->op != RCC_N_CONST) n = RCC_node(S, RCC_N_COMMA, n->ty, a, n);
        break;
    case RCC_B_constant_p:
        a = RCC_assign(S);
        n = RCC_num(S, ti, a->op == RCC_N_CONST || a->op == RCC_N_FCONST || (a->op == RCC_N_VAR && a->u.d->kind == RCC_D_VAR && !a->u.d->name));
        break;
    case RCC_B_alloca:
        n = RCC_node(S, RCC_N_ALLOCA, S->t_voidp, RCC_cast(S, RCC_assign(S), &S->types[RCC_ULLONG]), NULL);
        break;
    case RCC_B_complex:
        a = RCC_assign(S);
        RCC_expect(S, ',');
        b = RCC_assign(S);
        t = RCC_common(S, a->ty, b->ty);
        n = RCC_cnode(S, RCC_cast(S, a, t), RCC_cast(S, b, t));
        break;
    case RCC_B_types_compatible_p:
        t = RCC_typename(S);
        RCC_expect(S, ',');
        n = RCC_num(S, ti, RCC_same(t, RCC_typename(S), 0));
        break;
    case RCC_B_choose_expr: {
        int64_t v = RCC_constexpr(S);
        RCC_expect(S, ',');
        a = RCC_assign(S);
        RCC_expect(S, ',');
        b = RCC_assign(S);
        n = v ? a : b;
        break;
    }
    case RCC_B_prefetch: case RCC_B_object_size:
        a = RCC_assign(S);
        n = id == RCC_B_prefetch ? RCC_cast(S, a, &S->types[RCC_VOID]) : RCC_num(S, S->t_size, -1);
        while (RCC_accept(S, ',')) RCC_assign(S);
        break;
    case RCC_B_inf: case RCC_B_inff: case RCC_B_infl: {
        double zero = 0;
        n = RCC_flt(S, &S->types[id == RCC_B_inf ? RCC_DOUBLE : id == RCC_B_inff ? RCC_FLOAT : RCC_LDOUBLE], 1 / zero);
        break;
    }
    case RCC_B_nan: case RCC_B_nanf: case RCC_B_nanl: {
        double zero = 0;
        RCC_assign(S);
        n = RCC_flt(S, &S->types[id == RCC_B_nan ? RCC_DOUBLE : id == RCC_B_nanf ? RCC_FLOAT : RCC_LDOUBLE], -(zero / zero));
        break;
    }
    case RCC_B_unreachable: case RCC_B_trap: case RCC_B_pause:
        n = RCC_bnode(S, id, NULL);
        n->ty = &S->types[RCC_VOID];
        break;
    case RCC_B_frame_address: case RCC_B_return_address:
        RCC_assign(S);
        n = RCC_bnode(S, id, NULL);
        n->ty = S->t_voidp;
        break;
    case RCC_B_add_overflow: case RCC_B_sub_overflow: case RCC_B_mul_overflow: { /* (a, b, pointer to the result) */
        RCC_Node *c;
        a = RCC_assign(S);
        RCC_expect(S, ',');
        b = RCC_assign(S);
        RCC_expect(S, ',');
        c = RCC_decay(S, RCC_assign(S));
        if (!RCC_isint(a->ty) || !RCC_isint(b->ty) || c->ty->kind != RCC_PTR || !RCC_isint(c->ty->base)) RCC_error(S, loc, "invalid arguments");
        n = RCC_bnode(S, id, RCC_cast(S, a, &S->types[RCC_LLONG]));
        n->b = RCC_cast(S, b, &S->types[RCC_LLONG]);
        n->c = c;
        n->sub2 = (uint8_t)((RCC_sizeof(S, a->ty) == 8 && RCC_isunsigned(S, a->ty)) || (RCC_sizeof(S, b->ty) == 8 && RCC_isunsigned(S, b->ty)));
        n->paren = RCC_sizeof(S, a->ty) > 4 || RCC_sizeof(S, b->ty) > 4 || RCC_sizeof(S, c->ty->base) > 4; /* needs 64 bits */
        break;
    }
    default:
        a = RCC_decay(S, RCC_assign(S));
        n = RCC_bnode(S, id, a);
        if (id == RCC_B_bswap16) n->ty = &S->types[RCC_USHORT];
        if (id == RCC_B_bswap32) n->ty = &S->types[RCC_UINT];
        if (id == RCC_B_bswap64) n->ty = &S->types[RCC_ULLONG];
        if (id == RCC_B_fabs || id == RCC_B_sqrt) n->ty = RCC_isflo(a->ty) ? a->ty->uq : &S->types[RCC_DOUBLE];
        if (id >= RCC_B_abs && id <= RCC_B_llabs) n->ty = &S->types[id == RCC_B_abs ? RCC_INT : id == RCC_B_labs ? RCC_LONG : RCC_LLONG];
        t = id >= RCC_B_abs && id <= RCC_B_llabs ? n->ty : id == RCC_B_bswap64 || id == RCC_B_clzll || id == RCC_B_ctzll || id == RCC_B_popcountll || id == RCC_B_parityll ? &S->types[RCC_ULLONG]
            : id >= RCC_B_isnan ? (RCC_isflo(a->ty) ? a->ty->uq : &S->types[RCC_DOUBLE]) : &S->types[RCC_UINT];
        n->a = RCC_cast(S, a, t);
    }
    RCC_expect(S, ')');
    n->loc = loc;
    return n;
}

static int RCC_popcount(RCC_State *S, int v, int ty) {
    static const uint64_t m[] = {0x5555555555555555u, 0x3333333333333333u, 0x0f0f0f0f0f0f0f0fu, 0x0101010101010101u};
    int w = ty == RCC_I64 ? 64 : 32, k[4], i, x;
#define RCC_SH(x, n) RCC_bin(S, RCC_SHR, ty, x, RCC_iconst(S, RCC_I32, n))
#define RCC_MASK(x, i) RCC_bin(S, RCC_AND, ty, x, k[i])
    for (i = 0; i < 4; i++) k[i] = RCC_iconst(S, ty, (int64_t)m[i]);
    x = RCC_bin(S, RCC_SUB, ty, v, RCC_MASK(RCC_SH(v, 1), 0));
    x = RCC_bin(S, RCC_ADD, ty, RCC_MASK(x, 1), RCC_MASK(RCC_SH(x, 2), 1));
    x = RCC_MASK(RCC_bin(S, RCC_ADD, ty, x, RCC_SH(x, 4)), 2);
    x = RCC_SH(RCC_bin(S, RCC_MUL, ty, x, k[3]), w - 8);
#undef RCC_SH
#undef RCC_MASK
    return ty == RCC_I64 ? RCC_un(S, RCC_TRUNC, RCC_I32, x) : x;
}

/* Stores a op b through a pointer and returns whether it overflowed. */
static int RCC_genoverflow(RCC_State *S, RCC_Node *n) {
    RCC_Type *t = n->c->ty->base, *ll = &S->types[RCC_LLONG];
    int id = n->sub, a = RCC_gen(S, n->a), b = RCC_gen(S, n->b), p = RCC_gen(S, n->c), r, o, uns = n->sub2;
    int none = RCC_iconst(S, RCC_I64, 0);
#define RCC_OP(op, x, y) RCC_bin(S, op, RCC_I64, x, y)
#define RCC_IS(op, x, y) RCC_bin(S, op, RCC_I32, x, y)
    r = RCC_OP(id == RCC_B_add_overflow ? RCC_ADD : id == RCC_B_sub_overflow ? RCC_SUB : RCC_MUL, a, b);
    if (!n->paren) { /* the exact result fits in 64 bits */
        o = RCC_IS(RCC_NE, r, RCC_convert(S, RCC_convert(S, r, ll, t), t, ll));
    } else if (id == RCC_B_mul_overflow) { /* undo it with a division, where that is possible */
        int c = RCC_IS(RCC_EQ, b, none), m = RCC_IS(RCC_EQ, b, RCC_iconst(S, RCC_I64, -1)), w;
        if (!uns) c = RCC_IS(RCC_OR, c, m);
        w = RCC_un(S, RCC_ZX32, RCC_I64, c);
        o = RCC_OP(RCC_OR, RCC_OP(RCC_AND, b, RCC_OP(RCC_SUB, w, RCC_iconst(S, RCC_I64, 1))), w);
        o = RCC_IS(RCC_AND, RCC_IS(RCC_NE, RCC_OP(uns ? RCC_DIVU : RCC_DIVS, r, o), a), RCC_IS(RCC_XOR, c, RCC_iconst(S, RCC_I32, 1)));
        if (!uns) o = RCC_IS(RCC_OR, o, RCC_IS(RCC_AND, m, RCC_IS(RCC_EQ, a, RCC_iconst(S, RCC_I64, INT64_MIN))));
    } else if (uns) {
        o = id == RCC_B_add_overflow ? RCC_IS(RCC_LTU, r, a) : RCC_IS(RCC_LTU, a, b);
    } else {
        o = RCC_OP(RCC_AND, RCC_OP(RCC_XOR, a, id == RCC_B_add_overflow ? r : b), RCC_OP(RCC_XOR, id == RCC_B_add_overflow ? b : a, r));
        o = RCC_IS(RCC_LTS, o, none);
    }
    if (n->paren) { /* does the 64-bit result fit in the variable? */
        if (uns ? !RCC_isunsigned(S, t) : RCC_isunsigned(S, t)) o = RCC_IS(RCC_OR, o, RCC_IS(RCC_LTS, r, none));
        if (RCC_sizeof(S, t) < 8) o = RCC_IS(RCC_OR, o, RCC_IS(RCC_NE, r, RCC_convert(S, RCC_convert(S, r, ll, t), t, ll)));
    }
#undef RCC_OP
#undef RCC_IS
    RCC_store(S, RCC_memty(S, t), p, 0, RCC_convert(S, r, ll, t), 0);
    return o;
}

static int RCC_genbuiltin(RCC_State *S, RCC_Node *n) {
    int v = n->a && !n->c ? RCC_gen(S, n->a) : 0, ty = v ? RCC_I(v)->ty : 0, x, id = n->sub, s;
    switch (id) {
    case RCC_B_add_overflow: case RCC_B_sub_overflow: case RCC_B_mul_overflow: return RCC_genoverflow(S, n);
    case RCC_B_unreachable: case RCC_B_trap: {
        RCC_Ins t;
        RCC_op(S, RCC_TRAP, 0, 0, 0, 0);
        memset(&t, 0, sizeof t);
        t.op = RCC_RET;
        t.fl = RCC_NORET;
        RCC_raw(S, &t);
        S->cur = 0;
        return 0;
    }
    case RCC_B_pause: RCC_op(S, RCC_FENCE, 0, 0, 0, 2); return 0;
    case RCC_B_frame_address: return RCC_vaframe(S, 2);
    case RCC_B_return_address: return RCC_load(S, RCC_I64, RCC_vaframe(S, 2), 8, 0);
    case RCC_B_bswap16:
        return RCC_bin(S, RCC_SHR, RCC_I32, RCC_un(S, RCC_BSWAP, RCC_I32, v), RCC_iconst(S, RCC_I32, 16));
    case RCC_B_bswap32: case RCC_B_bswap64: return RCC_op(S, RCC_BSWAP, ty, v, 0, 0);
    case RCC_B_clz: case RCC_B_clzll: return RCC_op(S, RCC_CLZ, RCC_I32, v, 0, 0);
    case RCC_B_ctz: case RCC_B_ctzll: return RCC_op(S, RCC_CTZ, RCC_I32, v, 0, 0);
    case RCC_B_popcount: case RCC_B_popcountll: return RCC_popcount(S, v, ty);
    case RCC_B_parity: case RCC_B_parityll: return RCC_bin(S, RCC_AND, RCC_I32, RCC_popcount(S, v, ty), RCC_iconst(S, RCC_I32, 1));
    case RCC_B_ffs: /* (ctz(x | 1 << 31) + 1) * (x != 0) */
        x = RCC_op(S, RCC_CTZ, RCC_I32, RCC_bin(S, RCC_OR, ty, v, RCC_iconst(S, ty, INT32_MIN)), 0, 0);
        x = RCC_bin(S, RCC_ADD, RCC_I32, x, RCC_iconst(S, RCC_I32, 1));
        return RCC_bin(S, RCC_MUL, RCC_I32, x, RCC_tobool(S, v));
    case RCC_B_isnan: return RCC_bin(S, RCC_FNE, RCC_I32, v, v);
    case RCC_B_isinf: case RCC_B_isfinite: case RCC_B_signbit:
        /* look at the bits, in memory for types without an integer twin */
        s = RCC_slotaddr(S, RCC_newslot(S, 16, 16));
        if (ty == RCC_LD && id != RCC_B_signbit) { /* the exponent is all ones; a NaN has a fraction, too */
            int x64 = S->arch == RCC_X64;
            RCC_store(S, ty, s, 0, v, 0);
            x = RCC_bin(S, RCC_AND, RCC_I32, RCC_load(S, RCC_U16, s, x64 ? 8 : 14, 0), RCC_iconst(S, RCC_I32, 0x7fff));
            x = RCC_bin(S, id == RCC_B_isinf ? RCC_EQ : RCC_NE, RCC_I32, x, RCC_iconst(S, RCC_I32, 0x7fff));
            if (id == RCC_B_isfinite) return x;
            return RCC_bin(S, RCC_AND, RCC_I32, x, RCC_bin(S, RCC_FEQ, RCC_I32, v, v));
        }
        RCC_store(S, ty, s, 0, v, 0);
        if (id == RCC_B_signbit) {
            if (ty == RCC_F64) return RCC_un(S, RCC_TRUNC, RCC_I32, RCC_bin(S, RCC_SHR, RCC_I64, RCC_load(S, RCC_I64, s, 0, 0), RCC_iconst(S, RCC_I32, 63)));
            x = ty == RCC_LD ? RCC_load(S, RCC_U16, s, S->arch == RCC_X64 ? 8 : 14, 0) : RCC_load(S, RCC_I32, s, 0, 0);
            return RCC_bin(S, RCC_SHR, RCC_I32, x, RCC_iconst(S, RCC_I32, ty == RCC_LD ? 15 : 31));
        }
        if (ty == RCC_F32) x = RCC_bin(S, RCC_SHL, RCC_I32, RCC_load(S, RCC_I32, s, 0, 0), RCC_iconst(S, RCC_I32, 1));
        else x = RCC_bin(S, RCC_SHL, RCC_I64, RCC_load(S, RCC_I64, s, 0, 0), RCC_iconst(S, RCC_I32, 1));
        return RCC_bin(S, id == RCC_B_isinf ? RCC_EQ : RCC_LTU, RCC_I32, x, ty == RCC_F32 ? RCC_iconst(S, RCC_I32, 0xff000000) : RCC_iconst(S, RCC_I64, (int64_t)0xffe0000000000000u));
    case RCC_B_abs: case RCC_B_labs: case RCC_B_llabs:
        x = RCC_bin(S, RCC_SAR, ty, v, RCC_iconst(S, RCC_I32, ty == RCC_I64 ? 63 : 31));
        return RCC_bin(S, RCC_SUB, ty, RCC_bin(S, RCC_XOR, ty, v, x), x);
    case RCC_B_fabs:
        if (ty != RCC_LD) {
            int it = ty == RCC_F64 ? RCC_I64 : RCC_I32;
            x = RCC_bin(S, RCC_AND, it, RCC_un(S, RCC_BITCAST, it, v), RCC_iconst(S, it, ty == RCC_F64 ? 0x7fffffffffffffff : 0x7fffffff));
            return RCC_un(S, RCC_BITCAST, ty, x);
        }
        s = RCC_slotaddr(S, RCC_newslot(S, 16, 16));
        RCC_store(S, ty, s, 0, v, 0);
        x = S->arch == RCC_X64 ? 9 : 15;
        RCC_store(S, RCC_U8, s, x, RCC_bin(S, RCC_AND, RCC_I32, RCC_load(S, RCC_U8, s, x, 0), RCC_iconst(S, RCC_I32, 127)), 0);
        return RCC_load(S, ty, s, 0, 0);
    default:
        if (ty == RCC_LD) return RCC_libcall(S, "sqrtl", ty, v, 0);
        return RCC_op(S, RCC_FSQRT, ty, v, 0, 0);
    }
}

/* ---- expressions ---- */

static int RCC_istype(const RCC_Tok *t) {
    int k = t->k;
    if (k == RCC_T_ID) return t->u.id->decl && t->u.id->decl->kind == RCC_D_TYPEDEF;
    return (k >= RCC_K_void && k <= RCC_K___int64 && k != RCC_K___extension__) || k == RCC_K___builtin_va_list;
}

static RCC_Node *RCC_call(RCC_State *S, RCC_Node *f) {
    RCC_Type *ft;
    RCC_Field *p;
    RCC_Node *n, *a, **pa;
    uint32_t loc = S->tok.loc;
    if (f->ty->kind == RCC_PTR && f->ty->base->kind == RCC_FUNC) {
        /* (*f)() and (&f)() are plain calls of f */
        if (f->op == RCC_N_ADDR && f->a->op == RCC_N_VAR) f = f->a;
    }
    ft = f->ty->kind == RCC_PTR ? f->ty->base : f->ty;
    if (ft->kind != RCC_FUNC) RCC_error(S, loc, "called object is not a function");
    if (f->op == RCC_N_DEREF && f->ty->kind == RCC_FUNC) f = f->a;
    if (ft->base->kind != RCC_VOID) RCC_needcomplete(S, ft->base, loc);
    n = RCC_node(S, RCC_N_CALL, ft->base->uq, f, NULL);
    pa = &n->b;
    p = ft->oldstyle ? NULL : ft->params; /* K&R definitions do not convert arguments */
    RCC_next(S);
    while (S->tok.k != ')') {
        a = RCC_assign(S);
        if (p) {
            a = RCC_coerce(S, a, p->ty, "argument");
            p = p->next;
        } else {
            if (!ft->variadic && !ft->oldstyle) RCC_error(S, loc, "too many arguments in function call");
            a = RCC_promote(S, RCC_decay(S, a));
            if (a->ty->kind == RCC_FLOAT) a = RCC_cast(S, a, &S->types[RCC_DOUBLE]);
            if (a->ty->kind == RCC_VOID) RCC_error(S, a->loc, "void value used as an argument");
        }
        *pa = a;
        pa = &a->next;
        if (S->tok.k != ')') RCC_expect(S, ',');
    }
    if (p && !ft->oldstyle) RCC_error(S, loc, "too few arguments in function call");
    RCC_next(S);
    n->loc = loc;
    if (f->op == RCC_N_VAR && f->u.d->name && !(f->u.d->defined & 1) && !strcmp(f->u.d->name->name, "alloca") && n->b)
        return RCC_node(S, RCC_N_ALLOCA, S->t_voidp, RCC_cast(S, n->b, S->t_size), NULL);
    if (S->f) S->f->hascall = 1;
    return n;
}

static RCC_Node *RCC_deref(RCC_State *S, RCC_Node *n, uint32_t loc) {
    n = RCC_decay(S, n);
    if (n->ty->kind != RCC_PTR) RCC_error(S, loc, "cannot dereference something that is not a pointer");
    if (n->op == RCC_N_ADDR) {
        RCC_Node *a = n->a;
        if (a->ty == n->ty->base) return a;
    }
    n = RCC_node(S, RCC_N_DEREF, n->ty->base, n, NULL);
    n->loc = loc;
    return n;
}

static RCC_Node *RCC_checklval(RCC_State *S, RCC_Node *n, uint32_t loc) {
    if (!RCC_islval(n)) RCC_error(S, loc, "expression is not assignable");
    if (RCC_quals(n->ty) & RCC_CONST) RCC_error(S, loc, "assignment of a read-only location");
    if (n->ty->kind == RCC_ARRAY || n->ty->kind == RCC_FUNC) RCC_error(S, loc, "cannot assign to an array or function");
    return n;
}

static RCC_Node *RCC_atomicfn(RCC_State *S, const char *n, RCC_Node **a, int k, uint32_t loc);
static int RCC_isconst(const RCC_Node *n);
static RCC_Node *RCC_then(RCC_State *S, RCC_Node *a, RCC_Node *b);
static RCC_Node *RCC_totemp(RCC_State *S, RCC_Node *pre, RCC_Node **n);

/* a op= b, and with post the postfix operators. */
static RCC_Node *RCC_asgop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, int post, uint32_t loc) {
    RCC_Node *t, *n, *pre = NULL;
    RCC_checklval(S, a, loc);
    if (a->ty->quals & RCC_ATOMIC) {
        RCC_Type *u = a->ty->uq;
        b = RCC_decay(S, b);
        if ((k == '+' || k == '-') && RCC_isint(b->ty) && (u->kind == RCC_PTR ? RCC_complete(u->base) : RCC_isint(u) && u->kind != RCC_BOOL && !u->bits)) {
            RCC_Node *v[8];
            v[0] = RCC_addrof(S, a);
            v[1] = b;
            v[2] = RCC_num(S, &S->types[RCC_INT], 5);
            return RCC_atomicfn(S, k == '+' ? post ? "__atomic_fetch_add" : "__atomic_add_fetch" : post ? "__atomic_fetch_sub" : "__atomic_sub_fetch", v, 3, loc);
        }
        if (!RCC_isconst(b)) pre = RCC_totemp(S, NULL, &b); /* it may run several times */
    } else if (a->ty->cplx || b->ty->cplx) return RCC_casgop(S, k, a, b, post, loc);
    t = RCC_node(S, RCC_N_TMP, a->ty->uq, NULL, NULL);
    n = t;
    if (RCC_bfpromo(S, a)) n = RCC_node(S, RCC_N_CAST, RCC_bfpromo(S, a), t, NULL);
    n = RCC_node(S, post ? RCC_N_POSTOP : RCC_N_ASGOP, a->ty->uq, a, RCC_cast(S, RCC_binary(S, k, n, b, loc), a->ty->uq));
    n->c = t;
    n->loc = loc;
    return RCC_then(S, pre, n);
}

static RCC_Node *RCC_generic(RCC_State *S) {
    RCC_Node *c, *r = NULL, *def = NULL, *n;
    RCC_expect(S, '(');
    c = RCC_decay(S, RCC_assign(S));
    while (RCC_accept(S, ',')) {
        RCC_Type *t = NULL;
        if (!RCC_accept(S, RCC_K_default)) t = RCC_typename(S);
        RCC_expect(S, ':');
        n = RCC_assign(S);
        if (!t) def = n;
        else if (!r && RCC_same(c->ty, t, 0) && t->quals == 0) r = n;
    }
    RCC_expect(S, ')');
    if (!r) r = def;
    if (!r) RCC_error(S, c->loc, "no matching case in _Generic");
    return r;
}

static RCC_Node *RCC_primary(RCC_State *S) {
    RCC_Node *n;
    RCC_Decl *d;
    RCC_Sym *y;
    RCC_Type *t;
    uint32_t loc = S->tok.loc;
    int64_t len;
    char *s, b[80];
    int k;
    switch (S->tok.k) {
    case RCC_T_NUM:
        n = RCC_number(S);
        RCC_next(S);
        return n;
    case RCC_T_CHR:
        len = RCC_charconst(S, &S->tok, &k);
        n = RCC_num(S, k == 'L' ? S->t_wchar : k == 'u' ? &S->types[RCC_USHORT] : k == 'U' ? &S->types[RCC_UINT] : k == '8' ? &S->types[RCC_UCHAR] : &S->types[RCC_INT], len);
        RCC_next(S);
        return n;
    case RCC_T_STR:
        s = RCC_strlit(S, &t, &len);
        return RCC_strnode(S, s, t, len);
    case RCC_K_true: case RCC_K_false:
        n = RCC_num(S, &S->types[RCC_BOOL], S->tok.k == RCC_K_true);
        RCC_next(S);
        return n;
    case RCC_K_nullptr:
        if (!S->t_nullptr) {
            S->t_nullptr = RCC_newtype(S, RCC_PTR, &S->types[RCC_VOID]);
            S->t_nullptr->isenum = 1;
        }
        n = RCC_num(S, S->t_nullptr, 0);
        RCC_next(S);
        return n;
    case RCC_K___func__: case RCC_K___FUNCTION__: {
        const char *f = S->curfn ? S->curfn->name->name : "";
        RCC_next(S);
        return RCC_strnode(S, f, RCC_qualify(S, &S->types[RCC_CHAR], RCC_CONST), (int64_t)strlen(f) + 1);
    }
    case '(':
        RCC_next(S);
        if (S->tok.k == '{') { /* GNU statement expression */
            RCC_Region r;
            RCC_Node *last = NULL;
            int slot, base = S->nscope;
            if (!S->f) RCC_error(S, loc, "statement expression outside a function");
            r = RCC_region(S);
            S->level++;
            RCC_block(S, &last);
            S->level--;
            if (last && last->ty->kind != RCC_VOID) {
                last = RCC_decay(S, last);
                slot = RCC_newslot(S, RCC_ALIGN(RCC_sizeof(S, last->ty), (int64_t)8), RCC_alignof(S, last->ty));
                n = RCC_slotnode(S, last->ty->uq, slot);
                RCC_gen(S, RCC_node(S, RCC_N_ASSIGN, n->ty, n, last));
                n = RCC_endregion(S, r, n, n->ty);
            } else {
                if (last) RCC_gen(S, last);
                n = RCC_endregion(S, r, NULL, &S->types[RCC_VOID]);
            }
            RCC_unbind(S, base);
            RCC_expect(S, ')');
            return n;
        }
        n = RCC_expr(S);
        RCC_expect(S, ')');
        n->paren = 1;
        return n;
    case RCC_K__Generic: RCC_next(S); return RCC_generic(S);
    case RCC_T_ID:
        y = S->tok.u.id;
        d = y->decl;
        RCC_next(S);
        if (!d) {
            if ((k = RCC_find_builtin(y)) == RCC_B_real || k == RCC_B_imag) {
                n = RCC_decay(S, RCC_unary(S));
                if (!RCC_isnumber(n->ty)) RCC_error(S, loc, "'%s' of something that is not a number", y->name);
                return RCC_cpart(S, n, k == RCC_B_imag);
            }
            if (k == RCC_B_atomic && S->tok.k == '(') {
                RCC_Node *v[8];
                k = 0;
                for (RCC_next(S); S->tok.k != ')' && k < 8; k++) { v[k] = RCC_decay(S, RCC_assign(S)); if (!RCC_accept(S, ',')) { k++; break; } }
                RCC_expect(S, ')');
                return RCC_atomicfn(S, y->name, v, k, loc);
            }
            if (k && k != RCC_B_atomic) return RCC_builtin(S, k, loc);
            if (!strncmp(y->name, "__builtin_", 10)) {
                d = RCC_libdecl(S, RCC_intern(S, y->name + 10));
                if (!d) RCC_error(S, loc, "unknown builtin '%s'", y->name);
            } else if (S->tok.k == '(') {
                if (y->later) RCC_error(S, loc, "'%s' needs -std=c%02d or later", y->name, y->later % 100);
                if (S->std >= 1999 && !S->gnu) RCC_error(S, loc, "'%s' is not declared; calling it anyway needs -std=c89", y->name);
                RCC_warn(S, loc, "implicit declaration of function '%s'", y->name);
                t = RCC_newtype(S, RCC_FUNC, &S->types[RCC_INT]);
                t->oldstyle = 1;
                y->decl = d = RCC_newdecl(S, RCC_D_FUNC, y, t);
            } else {
                if (y->later) RCC_error(S, loc, "'%s' needs -std=c%02d or later", y->name, y->later % 100);
                RCC_error(S, loc, "'%s' undeclared%s", y->name, RCC_notdec(y));
            }
        }
        if (d->kind == RCC_D_ENUM) { n = RCC_num(S, d->ty, d->val); n->loc = loc; return n; }
        if (d->kind == RCC_D_TYPEDEF) RCC_error(S, loc, "unexpected type name '%s'", y->name);
        n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
        n->u.d = d;
        n->loc = loc;
        return n;
    }
    RCC_error(S, loc, "expected an expression before %s", RCC_tokname(S, b));
    return NULL;
}

static RCC_Node *RCC_postfix(RCC_State *S, RCC_Node *n) {
    for (;;) {
        uint32_t loc = S->tok.loc;
        switch (S->tok.k) {
        case '[': {
            RCC_Node *i;
            RCC_next(S);
            i = RCC_expr(S);
            RCC_expect(S, ']');
            n = RCC_deref(S, RCC_binary(S, '+', n, i, loc), loc);
            break;
        }
        case '(': n = RCC_call(S, n); break;
        case '.': case RCC_T_ARROW:
            if (S->tok.k == RCC_T_ARROW) n = RCC_deref(S, n, loc);
            RCC_next(S);
            if (S->tok.k < RCC_T_ID || (S->tok.k > RCC_T_ID && S->tok.k < RCC_T_KW)) RCC_error(S, loc, "expected a member name");
            n = RCC_member_node(S, n, S->tok.u.id, loc);
            RCC_next(S);
            break;
        case RCC_T_INC: case RCC_T_DEC:
            n = RCC_asgop(S, S->tok.k == RCC_T_INC ? '+' : '-', n, RCC_num(S, &S->types[RCC_INT], 1), 1, loc);
            RCC_next(S);
            break;
        default: return n;
        }
    }
}

static int RCC_labeladdr(RCC_State *S, RCC_Sym *y);

static RCC_Node *RCC_unary(RCC_State *S) {
    RCC_Node *n, *a;
    RCC_Type *t;
    uint32_t loc = S->tok.loc;
    int k = S->tok.k;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    switch (k) {
    case RCC_T_INC: case RCC_T_DEC:
        RCC_next(S);
        return RCC_asgop(S, k == RCC_T_INC ? '+' : '-', RCC_unary(S), RCC_num(S, &S->types[RCC_INT], 1), 0, loc);
    case '&':
        RCC_next(S);
        n = RCC_unary(S);
        if (n->ty->kind == RCC_FUNC && n->op != RCC_N_DEREF) return RCC_addrof(S, n);
        if (!RCC_islval(n) && n->op != RCC_N_COMMA && !RCC_isrec(n->ty)) RCC_error(S, loc, "cannot take the address of this expression");
        if (n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0) RCC_error(S, loc, "cannot take the address of a bit-field");
        return RCC_addrof(S, n);
    case '*':
        RCC_next(S);
        n = RCC_unary(S);
        if (n->ty->kind == RCC_FUNC) return n;
        return RCC_deref(S, n, loc);
    case '+': case '-': case '~':
        RCC_next(S);
        n = RCC_promote(S, RCC_decay(S, RCC_unary(S)));
        if (n->ty->cplx) return RCC_cunary(S, k, n);
        if (!RCC_isarith(n->ty) || (k == '~' && !RCC_isint(n->ty))) RCC_error(S, loc, "invalid operand to unary '%c'", k);
        t = n->ty->uq;
        if (k == '+') return n->op == RCC_N_CONST || n->op == RCC_N_FCONST ? n : RCC_node(S, RCC_N_CAST, t, n, NULL);
        if (n->op == RCC_N_CONST) return RCC_num(S, t, RCC_wrap(S, t, k == '-' ? (int64_t)(0 - (uint64_t)n->u.i) : ~n->u.i));
        if (n->op == RCC_N_FCONST) return RCC_flt(S, t, -*n->u.f);
        if (t->bits) return RCC_node(S, RCC_N_CAST, t, RCC_node(S, k == '~' ? RCC_NOT : RCC_NEG, RCC_bitbase(S, t), n, NULL), NULL);
        return RCC_node(S, k == '~' ? RCC_NOT : RCC_isflo(t) ? RCC_FNEG : RCC_NEG, t, n, NULL);
    case '!':
        RCC_next(S);
        n = RCC_truth(S, RCC_unary(S), loc);
        if (n->op == RCC_N_CONST) return RCC_num(S, &S->types[RCC_INT], !n->u.i);
        if (n->op == RCC_N_FCONST) return RCC_num(S, &S->types[RCC_INT], *n->u.f == 0);
        return RCC_node(S, RCC_N_LNOT, &S->types[RCC_INT], n, NULL);
    case RCC_T_LAND: /* GNU label address */
        RCC_next(S);
        if (S->tok.k != RCC_T_ID || !S->f) RCC_error(S, loc, "expected a label after '&&'");
        n = RCC_node(S, RCC_N_LABEL, S->t_voidp, NULL, NULL);
        n->u.i = RCC_labeladdr(S, S->tok.u.id);
        RCC_next(S);
        return n;
    case RCC_K___extension__:
        RCC_next(S);
        return RCC_unary(S);
    case RCC_K_sizeof: case RCC_K__Alignof:
        RCC_next(S);
        if (S->tok.k == '(' && (RCC_peek(S), RCC_istype(&S->peek))) {
            RCC_next(S);
            t = RCC_typename(S);
            RCC_expect(S, ')');
            if (S->tok.k == '{') t = RCC_postfix(S, RCC_compound(S, t, NULL))->ty;
            if (t->vla && S->f) {
                RCC_Region r = RCC_region(S);
                RCC_vmeval(S, t);
                return RCC_endregion(S, r, RCC_sizenode(S, t), S->t_size);
            }
        } else {
            a = RCC_unary(S);
            t = a->ty;
            if (a->op == RCC_N_MEMBER && a->u.fld->bitw >= 0) RCC_error(S, loc, "sizeof a bit-field");
            if (k == RCC_K__Alignof && a->op == RCC_N_VAR && a->u.d->align) return RCC_num(S, S->t_size, a->u.d->align);
        }
        if (k == RCC_K__Alignof) return RCC_num(S, S->t_size, RCC_alignof(S, t));
        RCC_needcomplete(S, t, loc);
        return RCC_sizenode(S, t);
    case '(':
        RCC_peek(S);
        if (RCC_istype(&S->peek)) {
            RCC_Decl d;
            memset(&d, 0, sizeof d);
            RCC_next(S);
            t = RCC_declarator(S, RCC_declspec(S, &d), NULL, NULL);
            RCC_expect(S, ')');
            if (d.is_static || d.tls || d.forced & 8) {
                if (S->tok.k != '{' || (d.tls && !d.is_static)) RCC_error(S, loc, "unexpected storage class");
                RCC_since(S, loc, 2023, 9998, 1, "a storage class in a compound literal");
            }
            if (d.is_extern || d.kind || d.mode || d.forced & 4) RCC_error(S, loc, "invalid type name");
            if (S->tok.k == '{') return RCC_postfix(S, RCC_compound(S, t, &d));
            n = RCC_decay(S, RCC_unary(S));
            if (t->kind == RCC_VOID) return RCC_node(S, RCC_N_CAST, t, n, NULL);
            if (RCC_isrec(t) && RCC_same(t, n->ty, 0)) return n;
            if ((t->cplx || n->ty->cplx) && RCC_isnumber(t) && RCC_isnumber(n->ty)) { n = RCC_cast(S, n, t->uq); return RCC_islval(n) ? RCC_node(S, RCC_N_CAST, n->ty, n, NULL) : n; }
            if (!RCC_isscalar(t) || !RCC_isscalar(n->ty) || (t->kind == RCC_PTR && RCC_isflo(n->ty)) || (n->ty->kind == RCC_PTR && RCC_isflo(t)))
                RCC_error(S, loc, "invalid cast");
            n = RCC_cast(S, n, t->uq);
            if (n->op == RCC_N_VAR || n->op == RCC_N_DEREF || n->op == RCC_N_MEMBER) n = RCC_node(S, RCC_N_CAST, n->ty, n, NULL); /* not an lvalue */
            return n;
        }
    }
    return RCC_postfix(S, RCC_primary(S));
}

static RCC_Node *RCC_binexpr(RCC_State *S, int prec) {
    RCC_Node *a = RCC_unary(S), *b;
    int p, k;
    while ((p = RCC_binprec(S->tok.k)) > prec) {
        uint32_t loc = S->tok.loc;
        k = S->tok.k;
        RCC_next(S);
        b = RCC_binexpr(S, p);
        a = RCC_binary(S, k, a, b, loc);
    }
    return a;
}

/* The composite pointer type of the arms of ?: */
static RCC_Type *RCC_condtype(RCC_State *S, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Type *x = a->ty, *y = b->ty;
    if (x->kind == RCC_VOID || y->kind == RCC_VOID) return &S->types[RCC_VOID];
    if (RCC_isarith(x) && RCC_isarith(y)) return RCC_common(S, x, y);
    if (RCC_isrec(x) && RCC_same(x, y, 0)) return x->uq;
    if (RCC_isnumber(x) && RCC_isnumber(y)) return RCC_cplxof(S, RCC_common(S, x->cplx ? x->base : x, y->cplx ? y->base : y));
    if (x->kind == RCC_PTR && (RCC_isnull(b) || (RCC_isint(y) && b->op == RCC_N_CONST))) return x->uq;
    if (y->kind == RCC_PTR && (RCC_isnull(a) || (RCC_isint(x) && a->op == RCC_N_CONST))) return y->uq;
    if (x->kind == RCC_PTR && y->kind == RCC_PTR) {
        RCC_Type *t = x->base->kind == RCC_VOID ? x->base : y->base->kind == RCC_VOID ? y->base : x->base;
        if (t->kind != RCC_VOID && !RCC_same(x->base, y->base, 0)) { RCC_warn(S, loc, "pointer type mismatch in conditional expression"); t = &S->types[RCC_VOID]; }
        return RCC_ptrto(S, RCC_qualify(S, t, x->base->quals | y->base->quals));
    }
    if (x->kind == RCC_PTR || y->kind == RCC_PTR) { RCC_warn(S, loc, "pointer and integer in conditional expression"); return x->kind == RCC_PTR ? x->uq : y->uq; }
    RCC_error(S, loc, "incompatible types in conditional expression");
    return x;
}

static RCC_Node *RCC_cond(RCC_State *S) {
    RCC_Node *c = RCC_binexpr(S, 0), *a, *b, *n;
    RCC_Type *t;
    uint32_t loc = S->tok.loc;
    if (S->tok.k != '?') return c;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    RCC_next(S);
    if (S->tok.k != ':') c = RCC_truth(S, c, c->loc);
    n = NULL;
    if (S->tok.k == ':') { /* GNU a ?: b evaluates a once */
        c = RCC_decay(S, c);
        if (!RCC_isscalar(c->ty)) RCC_error(S, c->loc, "condition is not a scalar");
        if (c->op != RCC_N_CONST) {
            int s = RCC_newslot(S, 16, 16);
            n = RCC_slotnode(S, c->ty->uq, s);
            c = RCC_node(S, RCC_N_ASSIGN, n->ty, n, c);
            a = RCC_slotnode(S, n->ty, s);
        } else {
            a = c;
        }
    } else {
        a = RCC_decay(S, RCC_expr(S));
    }
    RCC_expect(S, ':');
    b = RCC_decay(S, RCC_cond(S));
    t = RCC_condtype(S, a, b, loc);
    if (!RCC_isrec(t) || t->cplx) { a = RCC_cast(S, a, t); b = RCC_cast(S, b, t); }
    if (c->op == RCC_N_CONST) {
        n = c->u.i ? a : b;
        return RCC_islval(n) ? RCC_node(S, RCC_N_CAST, t, n, NULL) : n;
    }
    n = RCC_node(S, RCC_N_COND, t, c, a);
    n->c = b;
    n->a = c;
    n->b = a;
    return n;
}

static RCC_Node *RCC_assign(RCC_State *S) {
    static const uint8_t ops[] = {'+', '-', '*', '/', '%', '&', '|', '^', RCC_T_SHL, RCC_T_SHR};
    RCC_Node *a = RCC_cond(S), *b;
    uint32_t loc = S->tok.loc;
    int k = S->tok.k;
    if (k == '=') {
        RCC_next(S);
        RCC_checklval(S, a, loc);
        b = RCC_coerce(S, RCC_assign(S), a->ty, "assignment");
        a = RCC_node(S, RCC_N_ASSIGN, a->ty->uq, a, b);
        a->loc = loc;
    } else if (k >= RCC_T_ADDA && k <= RCC_T_SHRA) {
        RCC_next(S);
        a = RCC_asgop(S, ops[k - RCC_T_ADDA], a, RCC_assign(S), 0, loc);
    }
    return a;
}

static RCC_Node *RCC_expr(RCC_State *S) {
    RCC_Node *n = RCC_assign(S);
    while (RCC_accept(S, ',')) {
        RCC_Node *b = RCC_decay(S, RCC_assign(S));
        n = RCC_node(S, RCC_N_COMMA, b->ty, n, b);
    }
    return n;
}
