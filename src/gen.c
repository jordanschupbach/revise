/* Lowers expression trees to IR. */

typedef struct { int v; int64_t off; RCC_Field *bf; int vol; } RCC_Adr;

static int RCC_gen(RCC_State *S, RCC_Node *n);
static RCC_Adr RCC_genaddr(RCC_State *S, RCC_Node *n);
static int RCC_link(RCC_State *S, RCC_Decl *d);
static int RCC_global(RCC_State *S, const char *name);

static RCC_Adr RCC_adr(int v, int64_t off) {
    RCC_Adr a;
    a.v = v;
    a.off = off;
    a.bf = NULL;
    a.vol = 0;
    return a;
}

static int RCC_adrval(RCC_State *S, RCC_Adr a) { return RCC_addk(S, a.v, a.off); }

/* ---- conversions ---- */

/* Narrows or widens integer value v so that it is a valid value of type t. */
static int RCC_intext(RCC_State *S, int v, int mt) {
    switch (mt) {
    case RCC_I8: return RCC_un(S, RCC_SX8, RCC_I32, v);
    case RCC_U8: return RCC_un(S, RCC_ZX8, RCC_I32, v);
    case RCC_I16: return RCC_un(S, RCC_SX16, RCC_I32, v);
    case RCC_U16: return RCC_un(S, RCC_ZX16, RCC_I32, v);
    default: return v;
    }
}

static int RCC_tobool(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    if (RCC_isfp(i->ty)) return RCC_bin(S, RCC_FNE, RCC_I32, v, RCC_fzero(S, i->ty));
    if (RCC_iscmp(i->op)) return v;
    if (i->op == RCC_SLOT || (i->op == RCC_ADDR && S->lsym[i->a].bind != RCC_WEAK)) return RCC_iconst(S, RCC_I32, 1);
    return RCC_bin(S, RCC_NE, RCC_I32, v, RCC_iconst(S, i->ty, 0));
}

static int RCC_libcall(RCC_State *S, const char *name, int retty, int a, int b);

/* Brings a value into the range of the _BitInt type t, or does nothing for other types. */
static int RCC_bitwrap(RCC_State *S, int v, const RCC_Type *t) {
    int ty, w;
    if (!t->bits) return v;
    ty = t->bits > 32 ? RCC_I64 : RCC_I32;
    w = (ty == RCC_I64 ? 64 : 32) - t->bits;
    if (!w) return v;
    if (RCC_isunsigned(S, t)) return RCC_bin(S, RCC_AND, ty, v, RCC_iconst(S, ty, (int64_t)(~(uint64_t)0 >> (64 - t->bits))));
    return RCC_bin(S, RCC_SAR, ty, RCC_bin(S, RCC_SHL, ty, v, RCC_iconst(S, RCC_I32, w)), RCC_iconst(S, RCC_I32, w));
}

static int RCC_convert(RCC_State *S, int v, const RCC_Type *from, const RCC_Type *to) {
    int mf, mt, tf, tt, u;
    if (to->bits) return RCC_bitwrap(S, RCC_convert(S, v, from, RCC_bitbase(S, to)), to);
    if (to->kind == RCC_VOID) return 0;
    if (to->kind == RCC_BOOL) return from->kind == RCC_BOOL ? v : RCC_tobool(S, v);
    mf = RCC_memty(S, from);
    mt = RCC_memty(S, to);
    tf = RCC_valty(mf);
    tt = RCC_valty(mt);
    u = RCC_isunsigned(S, from);
    if (mf == mt) return v;
    if (S->arch == RCC_ARM64 && (tf == RCC_LD || tt == RCC_LD)) { /* quad precision is done in software */
        static const char *const to_ld[] = {"__floatsitf", "__floatunsitf", "__floatditf", "__floatunditf"};
        static const char *const from_ld[] = {"__fixtfsi", "__fixunstfsi", "__fixtfdi", "__fixunstfdi"};
        if (tt == RCC_LD) {
            if (RCC_isfp(tf)) return RCC_libcall(S, tf == RCC_F32 ? "__extendsftf2" : "__extenddftf2", tt, v, 0);
            return RCC_libcall(S, to_ld[(tf == RCC_I64) * 2 + (u && mf >= RCC_I32)], tt, v, 0);
        }
        if (RCC_isfp(tt)) return RCC_libcall(S, tt == RCC_F32 ? "__trunctfsf2" : "__trunctfdf2", tt, v, 0);
        v = RCC_libcall(S, from_ld[(tt == RCC_I64) * 2 + (RCC_isunsigned(S, to) && mt >= RCC_I32)], tt, v, 0);
        return RCC_intext(S, v, mt);
    }
    if (RCC_isfp(tf)) {
        if (RCC_isfp(tt)) {
            RCC_Ins t;
            memset(&t, 0, sizeof t);
            t.op = RCC_F2F;
            t.ty = (uint8_t)tt;
            t.mt = (uint8_t)tf;
            t.a = v;
            return RCC_raw(S, &t);
        }
        /* unsigned int fits a signed 64-bit conversion */
        if (RCC_isunsigned(S, to) && tt == RCC_I32 && mt == RCC_I32) return RCC_un(S, RCC_TRUNC, RCC_I32, RCC_op(S, RCC_F2I, RCC_I64, v, 0, 0));
        v = RCC_op(S, RCC_isunsigned(S, to) && tt == RCC_I64 ? RCC_F2U : RCC_F2I, tt, v, 0, 0);
        return RCC_intext(S, v, mt);
    }
    if (RCC_isfp(tt)) {
        if (u && mf == RCC_I32) { v = RCC_un(S, RCC_ZX32, RCC_I64, v); u = 0; }
        return RCC_op(S, u && tf == RCC_I64 ? RCC_U2F : RCC_I2F, tt, v, 0, 0);
    }
    if (tt == RCC_I64) return tf == RCC_I64 ? v : RCC_un(S, u ? RCC_ZX32 : RCC_SX32, RCC_I64, v);
    if (tf == RCC_I64) v = RCC_un(S, RCC_TRUNC, RCC_I32, v);
    /* widening from a type that already fits needs no code */
    if (mf < mt && !((mf == RCC_I8 || mf == RCC_I16) && (mt == RCC_U8 || mt == RCC_U16))) return v;
    return RCC_intext(S, v, mt);
}

/* ---- memory ---- */

static int RCC_genload(RCC_State *S, RCC_Adr a, const RCC_Type *t) {
    int mt, v, w, ty;
    if (t->kind >= RCC_ARRAY) return RCC_adrval(S, a);
    mt = RCC_memty(S, t);
    if (!a.bf) return RCC_bitwrap(S, RCC_load(S, mt, a.v, a.off, a.vol), t);
    ty = RCC_valty(mt);
    w = ty == RCC_I64 ? 64 : 32;
    if (a.bf->bitw == RCC_sizeof(S, t) * 8) return RCC_load(S, mt, a.v, a.off, a.vol);
    if (mt == RCC_I8) mt = RCC_U8;
    if (mt == RCC_I16) mt = RCC_U16;
    v = RCC_load(S, mt, a.v, a.off, a.vol);
    if (RCC_isunsigned(S, t)) {
        v = RCC_bin(S, RCC_SHR, ty, v, RCC_iconst(S, RCC_I32, a.bf->bitpos));
        return RCC_bin(S, RCC_AND, ty, v, RCC_iconst(S, ty, (int64_t)(~(uint64_t)0 >> (64 - a.bf->bitw))));
    }
    v = RCC_bin(S, RCC_SHL, ty, v, RCC_iconst(S, RCC_I32, w - a.bf->bitpos - a.bf->bitw));
    return RCC_bin(S, RCC_SAR, ty, v, RCC_iconst(S, RCC_I32, w - a.bf->bitw));
}

/* fl: RCC_VOL, RCC_WIDE */
static void RCC_copy(RCC_State *S, RCC_Adr d, RCC_Adr s, int64_t size, int fl) {
    int64_t o = 0;
    int k, vol = fl & RCC_VOL;
    if (!size) return;
    if (size <= 32 && (!S->opt || vol)) {
        static const uint8_t mt[] = {RCC_U8, RCC_U16, RCC_I32, RCC_I64};
        for (k = 3; k >= 0; k--)
            for (; size - o >= 1 << k; o += 1 << k)
                RCC_store(S, mt[k], d.v, d.off + o, RCC_load(S, mt[k], s.v, s.off + o, vol), vol);
        return;
    }
    k = RCC_op(S, RCC_MCOPY, 0, RCC_adrval(S, d), RCC_adrval(S, s), size);
    RCC_I(k)->fl |= fl & RCC_WIDE;
}

static void RCC_zero(RCC_State *S, int slot, int64_t size) {
    RCC_op(S, RCC_MZERO, 0, RCC_slotaddr(S, slot), 0, size);
}

/* Stores v (for records: the address of the source). Returns the value that an
   assignment expression would have. */
static int RCC_genstore(RCC_State *S, RCC_Adr a, const RCC_Type *t, int v) {
    int mt, ty, x;
    uint64_t mask;
    if (t->kind >= RCC_ARRAY) {
        RCC_copy(S, a, RCC_adr(v, 0), RCC_EXT_COPYSIZE(S, t), a.vol | RCC_EXT_WIDE(S, t));
        return v;
    }
    mt = RCC_memty(S, t);
    if (!a.bf || a.bf->bitw == RCC_sizeof(S, t) * 8) { RCC_store(S, mt, a.v, a.off, v, a.vol); return v; }
    ty = RCC_valty(mt);
    mask = ~(uint64_t)0 >> (64 - a.bf->bitw);
    if (mt == RCC_I8) mt = RCC_U8;
    if (mt == RCC_I16) mt = RCC_U16;
    x = RCC_load(S, mt, a.v, a.off, a.vol);
    x = RCC_bin(S, RCC_AND, ty, x, RCC_iconst(S, ty, (int64_t)~(mask << a.bf->bitpos)));
    x = RCC_bin(S, RCC_OR, ty, x, RCC_bin(S, RCC_SHL, ty, RCC_bin(S, RCC_AND, ty, v, RCC_iconst(S, ty, (int64_t)mask)), RCC_iconst(S, RCC_I32, a.bf->bitpos)));
    RCC_store(S, mt, a.v, a.off, x, a.vol);
    if (RCC_isunsigned(S, t)) return RCC_bin(S, RCC_AND, ty, v, RCC_iconst(S, ty, (int64_t)mask));
    x = (ty == RCC_I64 ? 64 : 32) - a.bf->bitw;
    v = RCC_bin(S, RCC_SHL, ty, v, RCC_iconst(S, RCC_I32, x));
    return RCC_bin(S, RCC_SAR, ty, v, RCC_iconst(S, RCC_I32, x));
}

static int RCC_symaddr(RCC_State *S, int link, int64_t off) { return RCC_leaf(S, RCC_ADDR, RCC_I64, link, off); }

static RCC_Adr RCC_declref(RCC_State *S, RCC_Decl *d) {
    if (d->kind == RCC_D_LOCAL) {
        RCC_EXT_LOCAL(S, d)
        if (d->vla) return RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, 0), 0);
        return RCC_adr(RCC_slotaddr(S, d->slot), 0);
    }
    if (d->dllimport && d->kind == RCC_D_VAR && !d->defined && S->os == RCC_WINDOWS)
        return RCC_adr(RCC_load(S, RCC_I64, RCC_symaddr(S, RCC_global(S, RCC_fmt(S, "__imp_%s", d->name->name)), 0), 0, 0), 0);
    if (d->tls) {
        RCC_EXT_TLS(S, d)
        return RCC_adr(RCC_op(S, RCC_TLSADDR, RCC_I64, RCC_symaddr(S, RCC_link(S, d), 0), 0, 0), 0);
    }
    if (d->leaffn != S->fnid) { d->leaffn = S->fnid; d->leaf = RCC_symaddr(S, RCC_link(S, d), 0); }
    return RCC_adr(d->leaf, 0);
}

static void RCC_enter_region(RCC_State *S, RCC_Node *n) {
    if (!n->u.r.first) return;
    RCC_jmp(S, n->u.r.first);
    S->f->blk[S->f->tail].next = n->u.r.first;
    S->f->tail = n->u.r.last;
    S->f->blk[n->u.r.last].next = 0;
    S->cur = n->u.r.val; /* block that was open at the end of the region */
    n->u.r.first = 0;    /* evaluating the node again only yields its value */
}

static RCC_Adr RCC_genaddr(RCC_State *S, RCC_Node *n) {
    RCC_Adr a;
    switch (n->op) {
    case RCC_N_VAR: a = RCC_declref(S, n->u.d); break;
    case RCC_N_SLOT: a = RCC_adr(RCC_slotaddr(S, (int)n->u.i), 0); break;
    case RCC_N_DEREF: {
        RCC_Node *p = n->a;
        int64_t off = 0;
        for (;; p = p->a) {
            if (p->op == RCC_ADD && p->b->op == RCC_N_CONST) off += p->b->u.i;
            else if (p->op != RCC_N_CAST || p->ty->kind != RCC_PTR || p->a->ty->kind != RCC_PTR) break;
        }
        a = RCC_adr(RCC_gen(S, p), off);
        break;
    }
    case RCC_N_MEMBER:
        if (n->a->op == RCC_N_CALL || n->a->op == RCC_N_ASSIGN || n->a->op == RCC_N_COND || n->a->op == RCC_N_COMMA || n->a->op == RCC_N_VAARG || n->a->op == RCC_N_REGION)
            a = RCC_adr(RCC_gen(S, n->a), 0);
        else a = RCC_genaddr(S, n->a);
        a.off += n->b->u.i; /* offset, including enclosing anonymous members */
        a.bf = n->u.fld->bitw >= 0 ? n->u.fld : NULL;
        break;
    case RCC_N_REGION:
        RCC_enter_region(S, n);
        a = RCC_genaddr(S, n->a);
        break;
    case RCC_N_COMMA:
        RCC_gen(S, n->a);
        a = RCC_genaddr(S, n->b);
        break;
    default:
        if (RCC_EXT_ADDR(S, n, &a)) break;
        if (n->ty->kind < RCC_ARRAY) RCC_error(S, n->loc, "expression is not an lvalue");
        a = RCC_adr(RCC_gen(S, n), 0);
    }
    if (RCC_quals(n->ty) & RCC_VOLATILE) a.vol = RCC_VOL;
    return a;
}

/* ---- calls ---- */

typedef struct { int v; RCC_Type *ty; RCC_Pass p; } RCC_GArg;

static int RCC_docall(RCC_State *S, int callee, RCC_Type *ret, int variadic, RCC_GArg *g, int n, RCC_PassState *ps, int noret) {
    RCC_Func *f = S->f;
    RCC_Pass r;
    RCC_Ins t;
    int i, j, slot = 0, v, first, cnt = 0;
    int recs[80][4], nrec = 0, dest = S->calldest;
    S->calldest = 0;
    RCC_passret(S, ret, &r);
    memset(&t, 0, sizeof t);
    t.op = RCC_CALL;
    f->hascall = 1;
    if (r.ref && dest) {
        slot = -1;
    } else if (RCC_isrec(ret) || r.ref) {
        slot = RCC_newslot(S, RCC_ALIGN(RCC_sizeof(S, ret) + !RCC_sizeof(S, ret), (int64_t)8), RCC_alignof(S, ret) < 8 ? 8 : RCC_alignof(S, ret));
        f = S->f;
        f->slot[slot].used = 1;
    }
    if (r.ref) {
        recs[nrec][0] = slot < 0 ? dest : RCC_slotaddr(S, slot);
        recs[nrec][1] = RCC_sretreg(S);
        if (recs[nrec][1] < 0) recs[nrec][1] = S->os == RCC_WINDOWS ? 1 : 7;
        recs[nrec][2] = RCC_I64;
        recs[nrec++][3] = 0;
    }
    /* stack arguments first: their copies must not disturb argument registers */
    for (i = 0; i < n; i++) {
        RCC_Pass *p = &g[i].p;
        int mt = RCC_isrec(g[i].ty) ? 0 : RCC_memty(S, g[i].ty);
        if (p->ref && RCC_isrec(g[i].ty) && g[i].ty->rec->byref) { /* the value is its address already */
            mt = RCC_I64;
        } else if (p->ref) { /* the callee gets a pointer to a copy it may modify */
            int64_t sz = RCC_sizeof(S, g[i].ty);
            int c = RCC_newslot(S, RCC_ALIGN(sz, (int64_t)16), 16);
            if (mt) RCC_store(S, mt, RCC_slotaddr(S, c), 0, g[i].v, 0);
            else RCC_copy(S, RCC_adr(RCC_slotaddr(S, c), 0), RCC_adr(g[i].v, 0), sz, RCC_EXT_WIDE(S, g[i].ty));
            g[i].v = RCC_slotaddr(S, c);
            mt = RCC_I64;
        }
        if (p->stack >= 0) {
            RCC_Adr d = RCC_adr(RCC_leaf(S, RCC_OUTARG, RCC_I64, 0, p->stack), 0);
            if (mt) {
                /* the callee may read 8 bytes, e.g. through va_arg */
                if (mt < RCC_I32 && S->os != RCC_MACOS) mt = RCC_I32;
                RCC_store(S, mt, d.v, 0, g[i].v, 0);
            } else {
                RCC_copy(S, d, RCC_adr(g[i].v, 0), RCC_sizeof(S, g[i].ty), RCC_EXT_WIDE(S, g[i].ty));
            }
        }
    }
    for (i = 0; i < n; i++) {
        RCC_Pass *p = &g[i].p;
        int rec = RCC_isrec(g[i].ty) && !p->ref;
        int64_t sz = RCC_sizeof(S, g[i].ty);
        for (j = 0; j < p->n; j++) {
            v = g[i].v;
            if (nrec == 80) RCC_error(S, S->tok.loc, "too many register arguments");
            if (rec) {
                int64_t left = sz - p->p[j].off;
                if (p->p[j].ty == RCC_I64 && left < 8 && left & (left - 1)) {
                    /* odd size: assemble the bytes without reading past the end */
                    int64_t o = 0;
                    int k, x, acc = 0;
                    for (k = 2; k >= 0; k--)
                        if (left - o >= 1 << k) {
                            x = RCC_load(S, k == 2 ? RCC_I32 : k == 1 ? RCC_U16 : RCC_U8, v, p->p[j].off + o, 0);
                            x = RCC_un(S, RCC_ZX32, RCC_I64, x);
                            x = RCC_bin(S, RCC_SHL, RCC_I64, x, RCC_iconst(S, RCC_I32, o * 8));
                            acc = acc ? RCC_bin(S, RCC_OR, RCC_I64, acc, x) : x;
                            o += 1 << k;
                        }
                    v = acc;
                } else {
                    int mt = p->p[j].ty;
                    if (mt == RCC_I64 && left < 8) mt = left == 4 ? RCC_I32 : left == 2 ? RCC_U16 : RCC_U8;
                    v = RCC_load(S, mt, v, p->p[j].off, 0);
                }
            } else if (p->p[j].ty == RCC_I64 && RCC_isfp(RCC_I(v)->ty)) {
                v = RCC_op(S, RCC_BITCAST, RCC_I64, v, 0, 0);
            }
            recs[nrec][0] = v;
            recs[nrec][1] = p->p[j].reg;
            recs[nrec][2] = RCC_valty(p->p[j].ty);
            recs[nrec++][3] = 0;
        }
    }
    f = S->f;
    first = f->narg;
    for (i = 0; i < nrec; i++) {
        RCC_newarg(S, recs[i][0], recs[i][1], RCC_I(recs[i][0])->ty, 0);
        RCC_use(S, recs[i][0]);
        cnt++;
    }
    if (slot > 0) {
        for (i = 0; i < r.n; i++) RCC_newarg(S, 0, r.p[i].reg, r.p[i].ty, r.p[i].off);
        RCC_newarg(S, 0, -1, 0, 0);
        t.imm = slot + 1;
    }
    f = S->f;
    if (ps->stk > f->outsize) f->outsize = ps->stk;
    t.a = callee;
    t.b = first;
    t.c = cnt;
    if (variadic) t.fl |= RCC_VARIADIC;
    if (noret) t.fl |= RCC_NORET;
    if (!slot && ret->kind != RCC_VOID) t.ty = (uint8_t)RCC_irty(S, ret);
    v = RCC_raw(S, &t);
    RCC_EXT_CALLED(S, noret);
    if (noret) { t.op = RCC_RET; t.a = t.b = t.c = 0; t.ty = 0; RCC_raw(S, &t); S->cur = 0; }
    if (slot < 0) return dest;
    if (slot) return RCC_isrec(ret) ? RCC_slotaddr(S, slot) : RCC_load(S, RCC_memty(S, ret), RCC_slotaddr(S, slot), 0, 0);
    /* small results may have garbage in their upper bits */
    if (RCC_isint(ret) && RCC_sizeof(S, ret) < 4) v = RCC_intext(S, v, RCC_memty(S, ret));
    return RCC_bitwrap(S, v, ret);
}

static int RCC_libsym(RCC_State *S, const char *name);

static const uint8_t RCC_irkinds[] = {RCC_VOID, 0, 0, 0, 0, RCC_INT, 0, RCC_LLONG, RCC_FLOAT, RCC_DOUBLE, RCC_LDOUBLE};

/* Calls a function of the library with n values, at most 6. */
static int RCC_libcalln(RCC_State *S, const char *name, int ret, const int *v, int n) {
    RCC_GArg g[6];
    RCC_PassState ps = {0, 0, 0};
    int i;
    for (i = 0; i < n; i++) {
        g[i].v = v[i];
        g[i].ty = &S->types[RCC_irkinds[RCC_I(v[i])->ty]];
        RCC_pass(S, g[i].ty, 0, &ps, &g[i].p);
    }
    if (S->os == RCC_WINDOWS && ps.stk < 32) ps.stk = 32;
    return RCC_docall(S, RCC_symaddr(S, RCC_libsym(S, name), 0), &S->types[ret], 0, g, n, &ps, 0);
}

static int RCC_libcall(RCC_State *S, const char *name, int retty, int a, int b) {
    int v[2];
    v[0] = a;
    v[1] = b;
    return RCC_libcalln(S, name, RCC_irkinds[retty], v, b ? 2 : 1);
}

static int RCC_try_inline(RCC_State *S, RCC_Decl *d, RCC_GArg *g, int n, RCC_Type *ret, int *res);

/* Is d this function of the C library, and not another one of that name? */
static int RCC_isclib(RCC_State *S, RCC_Decl *d, const char *name) {
    int k;
    if (strcmp(d->name->name, name) || d->defined & 1 || d->is_static) return 0;
    k = RCC_link(S, d); /* it may move S->lsym */
    return !strcmp(S->lsym[k].name + (S->os == RCC_MACOS), name);
}

static int RCC_gencall(RCC_State *S, RCC_Node *n) {
    RCC_Type *ft = n->a->ty->kind == RCC_PTR ? n->a->ty->base : n->a->ty;
    RCC_Decl *d = n->a->op == RCC_N_VAR && n->a->u.d->kind == RCC_D_FUNC ? n->a->u.d : NULL;
    RCC_GArg small[16], *g = small;
    RCC_PassState ps = {0, 0, 0};
    RCC_Pass r;
    RCC_Node *a;
    RCC_Field *p = ft->params;
    int cnt = 0, i, callee = 0, v, dest = S->calldest;
    S->calldest = 0; /* not for the calls in the arguments */
    for (a = n->b; a; a = a->next) cnt++;
    if (cnt > 16) g = RCC_alloc(S, &S->tmp, (size_t)cnt * sizeof *g);
    if (!d) callee = RCC_gen(S, n->a);
    for (a = n->b, i = 0; a; a = a->next, i++) {
        g[i].ty = a->ty;
        g[i].v = RCC_gen(S, a);
        /* a record argument that is an lvalue could change before the call */
        if (RCC_isrec(a->ty) && a->next && a->op != RCC_N_CALL && !a->ty->rec->byref) {
            int64_t sz = RCC_sizeof(S, a->ty);
            int s = RCC_newslot(S, sz, RCC_alignof(S, a->ty));
            RCC_copy(S, RCC_adr(RCC_slotaddr(S, s), 0), RCC_adr(g[i].v, 0), sz, RCC_EXT_WIDE(S, a->ty));
            g[i].v = RCC_slotaddr(S, s);
        }
    }
    if (d && S->opt && cnt == 3 && ft->base->kind == RCC_PTR && RCC_I(g[2].v)->op == RCC_ICONST && (uint64_t)RCC_I(g[2].v)->imm <= 64 && RCC_isclib(S, d, "memcpy")) {
        v = g[0].v; /* a few loads and stores instead of a call */
        RCC_copy(S, RCC_adr(v, 0), RCC_adr(g[1].v, 0), RCC_I(g[2].v)->imm, 0);
        return v;
    }
    if (d && S->opt && cnt == 1 && RCC_isfp(RCC_I(g->v)->ty) && ft->base->kind == g->ty->kind && ft->base->kind != RCC_LDOUBLE) {
        /* one instruction instead of a call; like glibc's headers under
           __NO_MATH_ERRNO__, this does not set errno */
        if (RCC_isclib(S, d, ft->base->kind == RCC_FLOAT ? "sqrtf" : "sqrt")) return RCC_op(S, RCC_FSQRT, RCC_I(g->v)->ty, g->v, 0, 0);
    }
    if (d && d->fn && RCC_try_inline(S, d, g, cnt, ft->base, &v)) return v;
    if (d) callee = RCC_declref(S, d).v;
    RCC_passret(S, ft->base, &r);
    if (r.ref && RCC_sretreg(S) < 0) ps.gp = 1;
    for (i = 0; i < cnt; i++) {
        RCC_pass(S, g[i].ty, !p && ft->variadic, &ps, &g[i].p);
        if (p) p = p->next;
    }
    if (S->os == RCC_WINDOWS && ps.stk < 32) ps.stk = 32;
    S->calldest = dest;
    return RCC_docall(S, callee, ft->base, ft->variadic || ft->oldstyle, g, cnt, &ps, ft->noret);
}

/* ---- varargs ---- */

/* va_list is {gp_offset, fp_offset, overflow, reg_save} on System V x64,
   {stack, gr_top, vr_top, gr_offs, vr_offs} on Linux AArch64, and a plain
   pointer elsewhere. */
static int RCC_vakind(RCC_State *S) { return S->os != RCC_LINUX ? 0 : S->arch == RCC_X64 ? 1 : 2; }

static int RCC_vaframe(RCC_State *S, int which) { return RCC_op(S, RCC_VAREGS, RCC_I64, 0, 0, which); }

static void RCC_genvastart(RCC_State *S, int ap) {
    RCC_Func *f = S->f;
    int k = RCC_vakind(S);
    if (!k) { RCC_store(S, RCC_I64, ap, 0, RCC_vaframe(S, 0), 0); return; }
    if (k == 1) {
        RCC_store(S, RCC_I32, ap, 0, RCC_iconst(S, RCC_I32, f->vaoff_gp), 0);
        RCC_store(S, RCC_I32, ap, 4, RCC_iconst(S, RCC_I32, f->vaoff_fp), 0);
        RCC_store(S, RCC_I64, ap, 8, RCC_vaframe(S, 0), 0);
        RCC_store(S, RCC_I64, ap, 16, RCC_vaframe(S, 1), 0);
        return;
    }
    RCC_store(S, RCC_I64, ap, 0, RCC_vaframe(S, 0), 0);
    RCC_store(S, RCC_I64, ap, 8, RCC_addk(S, RCC_vaframe(S, 1), 64), 0);
    RCC_store(S, RCC_I64, ap, 16, RCC_addk(S, RCC_vaframe(S, 1), 192), 0);
    RCC_store(S, RCC_I32, ap, 24, RCC_iconst(S, RCC_I32, f->vaoff_gp - 64), 0);
    RCC_store(S, RCC_I32, ap, 28, RCC_iconst(S, RCC_I32, f->vaoff_fp - 128), 0);
}

/* Returns the address of the next variadic argument of type t. */
static int RCC_genvaarg(RCC_State *S, int ap, RCC_Type *t) {
    int64_t sz = RCC_sizeof(S, t), step = RCC_ALIGN(sz, (int64_t)8);
    int al = RCC_argalign(S, t), k = RCC_vakind(S), p, res, stk, end, regs, off, i;
    RCC_PassState ps = {0, 0, 0};
    RCC_Pass ps1;
    int gp = 0, fp = 0, tmp = 0;
    if (!k) {
        RCC_pass(S, t, 1, &ps, &ps1);
        p = RCC_load(S, RCC_I64, ap, 0, 0);
        if (S->os == RCC_MACOS && al > 8 && !ps1.ref) p = RCC_bin(S, RCC_AND, RCC_I64, RCC_addk(S, p, al - 1), RCC_iconst(S, RCC_I64, -al));
        RCC_store(S, RCC_I64, ap, 0, RCC_addk(S, p, ps1.ref || S->os == RCC_WINDOWS ? 8 : step), 0);
        return ps1.ref ? RCC_load(S, RCC_I64, p, 0, 0) : p;
    }
    RCC_pass(S, t, 0, &ps, &ps1);
    for (i = 0; i < ps1.n; i++) if (ps1.p[i].reg >= 32) fp++; else gp++;
    if (!ps1.n && ps1.stack < 0) step = 0; /* empty */
    res = RCC_slotaddr(S, RCC_newslot(S, 8, 8));
    stk = RCC_newblk(S);
    end = RCC_newblk(S);
    if (gp + fp) {
        regs = RCC_newblk(S);
        if (k == 1) {
            int go = 0, fo = 0, ok2 = 0;
            if (gp) {
                go = RCC_load(S, RCC_I32, ap, 0, 0);
                if (fp) ok2 = RCC_newblk(S);
                RCC_br(S, RCC_bin(S, RCC_LEU, RCC_I32, go, RCC_iconst(S, RCC_I32, 48 - gp * 8)), fp ? ok2 : regs, stk);
                if (fp) RCC_start(S, ok2);
            }
            if (fp) {
                fo = RCC_load(S, RCC_I32, ap, 4, 0);
                RCC_br(S, RCC_bin(S, RCC_LEU, RCC_I32, fo, RCC_iconst(S, RCC_I32, 176 - fp * 16)), regs, stk);
            }
            RCC_start(S, regs);
            p = RCC_load(S, RCC_I64, ap, 16, 0);
            if (gp) go = RCC_load(S, RCC_I32, ap, 0, 0);
            if (fp) fo = RCC_load(S, RCC_I32, ap, 4, 0);
            if (ps1.n == 1) {
                RCC_store(S, RCC_I64, res, 0, RCC_bin(S, RCC_ADD, RCC_I64, p, RCC_un(S, RCC_ZX32, RCC_I64, gp ? go : fo)), 0);
            } else if (!fp) {
                RCC_store(S, RCC_I64, res, 0, RCC_bin(S, RCC_ADD, RCC_I64, p, RCC_un(S, RCC_ZX32, RCC_I64, go)), 0);
            } else { /* gather the pieces */
                int g = 0, x = 0;
                tmp = RCC_slotaddr(S, RCC_newslot(S, 16, 8));
                for (i = 0; i < ps1.n; i++) {
                    int isf = ps1.p[i].reg >= 32, o = isf ? 16 * x++ : 8 * g++;
                    int q = RCC_bin(S, RCC_ADD, RCC_I64, p, RCC_un(S, RCC_ZX32, RCC_I64, isf ? fo : go));
                    RCC_store(S, RCC_I64, tmp, i * 8, RCC_load(S, RCC_I64, q, o, 0), 0);
                }
                RCC_store(S, RCC_I64, res, 0, tmp, 0);
            }
            if (gp) RCC_store(S, RCC_I32, ap, 0, RCC_bin(S, RCC_ADD, RCC_I32, go, RCC_iconst(S, RCC_I32, gp * 8)), 0);
            if (fp) RCC_store(S, RCC_I32, ap, 4, RCC_bin(S, RCC_ADD, RCC_I32, fo, RCC_iconst(S, RCC_I32, fp * 16)), 0);
        } else {
            int field = gp ? 24 : 28, use = gp ? gp * 8 : fp * 16, nw, chk = RCC_newblk(S);
            off = RCC_load(S, RCC_I32, ap, field, 0);
            RCC_br(S, RCC_bin(S, RCC_GES, RCC_I32, off, RCC_iconst(S, RCC_I32, 0)), stk, chk);
            RCC_start(S, chk);
            off = RCC_load(S, RCC_I32, ap, field, 0);
            if (gp && al > 8 && !ps1.ref) off = RCC_bin(S, RCC_AND, RCC_I32, RCC_bin(S, RCC_ADD, RCC_I32, off, RCC_iconst(S, RCC_I32, 15)), RCC_iconst(S, RCC_I32, -16));
            nw = RCC_bin(S, RCC_ADD, RCC_I32, off, RCC_iconst(S, RCC_I32, use));
            RCC_store(S, RCC_I32, ap, field, nw, 0);
            RCC_br(S, RCC_bin(S, RCC_LES, RCC_I32, nw, RCC_iconst(S, RCC_I32, 0)), regs, stk);
            RCC_start(S, regs);
            off = RCC_bin(S, RCC_SUB, RCC_I32, RCC_load(S, RCC_I32, ap, field, 0), RCC_iconst(S, RCC_I32, use));
            p = RCC_bin(S, RCC_ADD, RCC_I64, RCC_load(S, RCC_I64, ap, gp ? 8 : 16, 0), RCC_un(S, RCC_SX32, RCC_I64, off));
            if (fp > 1) { /* each register was saved in 16 bytes */
                int w = ps1.p[0].ty == RCC_F32 ? 4 : ps1.p[0].ty == RCC_F64 ? 8 : 16;
                if (w < 16) {
                    tmp = RCC_slotaddr(S, RCC_newslot(S, 32, 8));
                    for (i = 0; i < fp; i++) RCC_store(S, w == 4 ? RCC_I32 : RCC_I64, tmp, i * w, RCC_load(S, w == 4 ? RCC_I32 : RCC_I64, p, i * 16, 0), 0);
                    p = tmp;
                }
            }
            RCC_store(S, RCC_I64, res, 0, p, 0);
        }
        RCC_jmp(S, end);
    } else {
        RCC_jmp(S, stk);
    }
    RCC_start(S, stk);
    p = RCC_load(S, RCC_I64, ap, k == 1 ? 8 : 0, 0);
    if (ps1.ref) step = al = 8;
    if (al > 8) p = RCC_bin(S, RCC_AND, RCC_I64, RCC_addk(S, p, al - 1), RCC_iconst(S, RCC_I64, -al));
    RCC_store(S, RCC_I64, res, 0, p, 0);
    RCC_store(S, RCC_I64, ap, k == 1 ? 8 : 0, RCC_addk(S, p, step), 0);
    RCC_jmp(S, end);
    RCC_start(S, end);
    p = RCC_load(S, RCC_I64, res, 0, 0);
    return ps1.ref ? RCC_load(S, RCC_I64, p, 0, 0) : p;
}

/* ---- expressions ---- */

/* Branches to t or e depending on n. */
static void RCC_gencond(RCC_State *S, RCC_Node *n, int t, int e) {
    int m;
    switch (n->op) {
    case RCC_N_LNOT: RCC_gencond(S, n->a, e, t); return;
    case RCC_N_LAND:
        m = RCC_newblk(S);
        RCC_gencond(S, n->a, m, e);
        RCC_start(S, m);
        RCC_gencond(S, n->b, t, e);
        return;
    case RCC_N_LOR:
        m = RCC_newblk(S);
        RCC_gencond(S, n->a, t, m);
        RCC_start(S, m);
        RCC_gencond(S, n->b, t, e);
        return;
    case RCC_N_COMMA:
        RCC_gen(S, n->a);
        RCC_gencond(S, n->b, t, e);
        return;
    }
    m = RCC_gen(S, n);
    if (RCC_isfp(RCC_I(m)->ty)) {
        if (RCC_I(m)->ty == RCC_LD && S->arch == RCC_ARM64)
            m = RCC_bin(S, RCC_NE, RCC_I32, RCC_libcall(S, "__netf2", RCC_I32, m, RCC_fzero(S, RCC_LD)), RCC_iconst(S, RCC_I32, 0));
        else m = RCC_tobool(S, m);
    }
    RCC_br(S, m, t, e);
}

static int RCC_fconst(RCC_State *S, const RCC_Type *t, long double f) {
    int ty = RCC_irty(S, t);
    union { float f; uint32_t i; } a;
    union { double f; uint64_t i; } b;
    if (ty == RCC_F32) { a.f = (float)f; return RCC_leaf(S, RCC_FCONST, ty, 0, a.i); }
    b.f = (double)f;
    if (ty == RCC_F64) return RCC_leaf(S, RCC_FCONST, ty, 0, (int64_t)b.i);
    return RCC_leaf(S, RCC_FCONST, ty, RCC_ldconst(S, f), 0);
}

static int RCC_genbin(RCC_State *S, RCC_Node *n) {
    int a, b, op = n->op, ty = RCC_irty(S, n->ty);
    /* load the target of "x op= y" after y was computed */
    if (n->a->op == RCC_N_TMP || (n->a->op == RCC_N_CAST && n->a->a->op == RCC_N_TMP)) { b = RCC_gen(S, n->b); a = RCC_gen(S, n->a); }
    else { a = RCC_gen(S, n->a); b = RCC_gen(S, n->b); }
    if (S->arch == RCC_ARM64 && RCC_I(a)->ty == RCC_LD) {
        static const char *const ar[] = {"__addtf3", "__subtf3", "__multf3", "__divtf3"};
        static const char *const cm[] = {"__eqtf2", "__netf2", "__lttf2", "__letf2", "__gttf2", "__getf2"};
        static const uint8_t ic[] = {RCC_EQ, RCC_NE, RCC_LTS, RCC_LES, RCC_GTS, RCC_GES};
        if (op >= RCC_FADD && op <= RCC_FDIV) return RCC_libcall(S, ar[op - RCC_FADD], RCC_LD, a, b);
        a = RCC_libcall(S, cm[op - RCC_FEQ], RCC_I32, a, b);
        return RCC_bin(S, ic[op - RCC_FEQ], RCC_I32, a, RCC_iconst(S, RCC_I32, 0));
    }
    return RCC_EXT_BIN(S, n, op, ty, a, b);
}

/* Generates the two arms of ?: or a logical operator into a temporary. */
static int RCC_gensel(RCC_State *S, RCC_Node *n) {
    int slot = 0, mt = 0, t, e, end, v, isv = n->ty->kind == RCC_VOID, log = n->op != RCC_N_COND;
    if (!isv) {
        mt = n->ty->kind >= RCC_ARRAY ? RCC_I64 : log ? RCC_I32 : RCC_memty(S, n->ty);
        slot = RCC_slotaddr(S, RCC_newslot(S, mt == RCC_LD ? 16 : 8, mt == RCC_LD ? 16 : 8));
    }
    t = RCC_newblk(S);
    e = RCC_newblk(S);
    end = RCC_newblk(S);
    RCC_gencond(S, log ? n : n->a, t, e);
    RCC_start(S, t);
    v = log ? RCC_iconst(S, RCC_I32, 1) : RCC_gen(S, n->b);
    if (!isv) RCC_store(S, mt, slot, 0, v, 0);
    RCC_jmp(S, end);
    RCC_start(S, e);
    v = log ? RCC_iconst(S, RCC_I32, 0) : RCC_gen(S, n->c);
    if (!isv) RCC_store(S, mt, slot, 0, v, 0);
    RCC_jmp(S, end);
    RCC_start(S, end);
    return isv ? 0 : RCC_load(S, mt, slot, 0, 0);
}

static int RCC_genbuiltin(RCC_State *S, RCC_Node *n);
static int RCC_genatomic(RCC_State *S, RCC_Node *n);
static int RCC_atomload(RCC_State *S, int p, const RCC_Type *t);
static void RCC_atomstore(RCC_State *S, int p, const RCC_Type *t, int v, int weak);
static int RCC_atomasg(RCC_State *S, RCC_Node *n, int p);

static int RCC_gen(RCC_State *S, RCC_Node *n) {
    RCC_Adr a;
    int v;
    if (RCC_deep(S)) RCC_error(S, n->loc, "too deeply nested");
    switch (n->op) {
    case RCC_N_CONST: return RCC_iconst(S, RCC_irty(S, n->ty), n->u.i);
    case RCC_N_FCONST: return RCC_fconst(S, n->ty, *n->u.f);
    case RCC_N_VAR: case RCC_N_DEREF: case RCC_N_MEMBER: case RCC_N_SLOT:
        RCC_EXT_LOAD(S, n)
        a = RCC_genaddr(S, n);
        if (n->ty->kind == RCC_VOID) return 0;
        if (n->ty->quals & RCC_ATOMIC && n->ty->kind != RCC_ARRAY) return RCC_atomload(S, RCC_adrval(S, a), n->ty->uq);
        return RCC_genload(S, a, n->ty);
    case RCC_N_ADDR: return RCC_adrval(S, RCC_genaddr(S, n->a));
    case RCC_N_CALL: return RCC_gencall(S, n);
    case RCC_N_CAST:
        v = RCC_gen(S, n->a);
        if (n->ty->kind == RCC_VOID || n->ty->kind >= RCC_ARRAY) return n->ty->kind == RCC_VOID ? 0 : v;
        if (n->ty->kind == RCC_BOOL && RCC_I(v)->ty == RCC_LD && S->arch == RCC_ARM64)
            return RCC_bin(S, RCC_NE, RCC_I32, RCC_libcall(S, "__netf2", RCC_I32, v, RCC_fzero(S, RCC_LD)), RCC_iconst(S, RCC_I32, 0));
        return RCC_convert(S, v, n->a->ty->kind >= RCC_ARRAY ? S->t_voidp : n->a->ty, n->ty);
    case RCC_N_ASSIGN:
        if (n->a->ty->quals & RCC_ATOMIC) {
            v = RCC_gen(S, n->b);
            RCC_atomstore(S, RCC_adrval(S, RCC_genaddr(S, n->a)), n->ty->uq, v, 0);
            return v;
        }
        if (RCC_isrec(n->ty)) {
            v = RCC_gen(S, n->b);
            a = RCC_genaddr(S, n->a);
            RCC_genstore(S, a, n->ty, v);
            return RCC_adrval(S, a);
        }
        v = RCC_gen(S, n->b); /* first, as C++ wants it */
        a = RCC_genaddr(S, n->a);
        return RCC_genstore(S, a, n->ty, v);
    case RCC_N_ASGOP: case RCC_N_POSTOP: { /* c is the N_TMP node inside b */
        int old;
        a = RCC_genaddr(S, n->a);
        if (n->a->ty->quals & RCC_ATOMIC) return RCC_atomasg(S, n, RCC_adrval(S, a));
        n->c->u.r.val = 0;
        n->c->a = RCC_alloc(S, &S->tmp, sizeof a); /* holds an RCC_Adr, not a node */
        memcpy(n->c->a, &a, sizeof a);
        if (n->op == RCC_N_POSTOP) {
            old = RCC_gen(S, n->c);
            RCC_genstore(S, a, n->ty, RCC_gen(S, n->b));
            return old;
        }
        return RCC_genstore(S, a, n->ty, RCC_gen(S, n->b));
    }
    case RCC_N_TMP:
        if (!n->u.r.val) {
            memcpy(&a, n->a, sizeof a);
            n->u.r.val = RCC_genload(S, a, n->ty);
        }
        return n->u.r.val;
    case RCC_N_COND: case RCC_N_LAND: case RCC_N_LOR: return RCC_gensel(S, n);
    case RCC_N_LNOT:
        v = RCC_gen(S, n->a);
        if (RCC_I(v)->ty == RCC_LD && S->arch == RCC_ARM64)
            return RCC_bin(S, RCC_EQ, RCC_I32, RCC_libcall(S, "__netf2", RCC_I32, v, RCC_fzero(S, RCC_LD)), RCC_iconst(S, RCC_I32, 0));
        return RCC_bin(S, RCC_EQ, RCC_I32, RCC_tobool(S, v), RCC_iconst(S, RCC_I32, 0));
    case RCC_N_COMMA: RCC_gen(S, n->a); return RCC_gen(S, n->b);
    case RCC_N_CPLX: {
        int64_t sz = RCC_sizeof(S, n->a->ty);
        int re = RCC_gen(S, n->a), im = RCC_gen(S, n->b), mt = RCC_memty(S, n->ty->base);
        v = RCC_slotaddr(S, RCC_newslot(S, RCC_ALIGN(2 * sz, (int64_t)8), sz < 8 ? 8 : (int)sz));
        RCC_store(S, mt, v, 0, re, 0);
        RCC_store(S, mt, v, sz, im, 0);
        return v;
    }
    case RCC_N_REGION:
        RCC_enter_region(S, n);
        return n->a ? RCC_gen(S, n->a) : 0;
    case RCC_N_VASTART: RCC_genvastart(S, RCC_gen(S, n->a)); return 0;
    case RCC_N_VACOPY:
        v = RCC_gen(S, n->a);
        RCC_copy(S, RCC_adr(v, 0), RCC_adr(RCC_gen(S, n->b), 0), RCC_sizeof(S, S->t_valist), 0);
        return 0;
    case RCC_N_VAARG:
        v = RCC_genvaarg(S, RCC_gen(S, n->a), n->ty);
        return RCC_genload(S, RCC_adr(v, 0), n->ty);
    case RCC_N_ALLOCA:
        S->f->hasalloca = 1;
        return RCC_op(S, RCC_ALLOCA, RCC_I64, RCC_gen(S, n->a), 0, 0);
    case RCC_N_VLASIZE: return RCC_load(S, RCC_I64, RCC_slotaddr(S, (int)n->u.i), 0, 0);
    case RCC_N_LABEL: return RCC_op(S, RCC_LABELADDR, RCC_I64, 0, 0, n->u.i);
    case RCC_N_BUILTIN: return RCC_genbuiltin(S, n);
    case RCC_N_ATOMIC: return RCC_genatomic(S, n);
    case RCC_NEG: case RCC_NOT: { int v = RCC_gen(S, n->a); return RCC_EXT_BIN(S, n, n->op, RCC_irty(S, n->ty), v, 0); }
    case RCC_FNEG:
        v = RCC_gen(S, n->a);
        if (RCC_I(v)->ty == RCC_LD && S->arch == RCC_ARM64) { /* flip the sign bit in memory */
            int s = RCC_slotaddr(S, RCC_newslot(S, 16, 16));
            RCC_store(S, RCC_LD, s, 0, v, 0);
            RCC_store(S, RCC_I64, s, 8, RCC_bin(S, RCC_XOR, RCC_I64, RCC_load(S, RCC_I64, s, 8, 0), RCC_iconst(S, RCC_I64, INT64_MIN)), 0);
            return RCC_load(S, RCC_LD, s, 0, 0);
        }
        return RCC_op(S, RCC_FNEG, RCC_irty(S, n->ty), v, 0, 0);
    default: return n->op >= RCC_N_EXT ? RCC_EXT_GEN(S, n) : RCC_genbin(S, n);
    }
}
