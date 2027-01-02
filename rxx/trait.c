/* What the compiler knows itself: type traits, and the __builtin and __atomic
   functions that the standard library is made of. */

/* ---- type traits ---- */

static int RCC_xispoly(const RCC_Cls *c) { /* any virtual function? */
    int i;
    if (c->nvf) return 1;
    for (i = 0; i < c->nbase; i++) if (RCC_xispoly(RCC_xclsof(c->base[i].ty))) return 1;
    return 0;
}


enum {
    RCC_TR_NONE, RCC_TR_SAME, RCC_TR_BASEOF, RCC_TR_VBASEOF, RCC_TR_ENUM, RCC_TR_CLASS, RCC_TR_UNION, RCC_TR_FINAL, RCC_TR_EMPTY, RCC_TR_POD, RCC_TR_TRIVIAL,
    RCC_TR_TCOPYABLE, RCC_TR_STDLAY, RCC_TR_LITERAL, RCC_TR_STRUCTURAL, RCC_TR_LIFETIME, RCC_TR_AGG, RCC_TR_ABSTRACT, RCC_TR_POLY, RCC_TR_VDTOR, RCC_TR_CTIBLE, RCC_TR_NCTIBLE, RCC_TR_TCTIBLE,
    RCC_TR_ASSIGN, RCC_TR_NASSIGN, RCC_TR_TASSIGN, RCC_TR_CONV, RCC_TR_NCONV, RCC_TR_DTIBLE, RCC_TR_NDTIBLE, RCC_TR_TDTIBLE, RCC_TR_FUNCTION, RCC_TR_REF, RCC_TR_LREF, RCC_TR_RREF,
    RCC_TR_ARRAY, RCC_TR_BARRAY, RCC_TR_UARRAY, RCC_TR_PTR, RCC_TR_CONST, RCC_TR_VOLATILE, RCC_TR_OBJECT, RCC_TR_SCALAR, RCC_TR_MEMPTR, RCC_TR_MEMOBJ, RCC_TR_MEMFN,
    RCC_TR_RANK, RCC_TR_EXTENT, RCC_TR_UNIQUE, RCC_TR_REFTMP, RCC_TR_REFCONV, RCC_TR_VOID, RCC_TR_INTEGRAL, RCC_TR_FLOAT, RCC_TR_ARITH, RCC_TR_FUND, RCC_TR_COMPOUND, RCC_TR_SIGNED, RCC_TR_UNSIGNED,
    RCC_TR_COMPLETE, RCC_TR_TDEF, RCC_TR_TCOPY, RCC_TR_NDEF, RCC_TR_NCOPY, RCC_TR_SENUM, RCC_TR_HNASG, RCC_TR_HTASG, RCC_TR_INVOCABLE, RCC_TR_LAYOUT, RCC_TR_PIBASE, RCC_TR_LAST
};
static const struct { const char *name; int id; } RCC_xtraits[] = {
    {"is_same", RCC_TR_SAME}, {"is_same_as", RCC_TR_SAME}, {"is_base_of", RCC_TR_BASEOF}, {"builtin_is_virtual_base_of", RCC_TR_VBASEOF}, {"is_enum", RCC_TR_ENUM}, {"is_class", RCC_TR_CLASS},
    {"is_union", RCC_TR_UNION}, {"is_final", RCC_TR_FINAL}, {"is_empty", RCC_TR_EMPTY}, {"is_pod", RCC_TR_POD}, {"is_trivial", RCC_TR_TRIVIAL},
    {"is_trivially_copyable", RCC_TR_TCOPYABLE}, {"is_standard_layout", RCC_TR_STDLAY}, {"is_literal_type", RCC_TR_LITERAL}, {"builtin_is_structural", RCC_TR_STRUCTURAL}, {"builtin_is_implicit_lifetime", RCC_TR_LIFETIME}, {"is_aggregate", RCC_TR_AGG},
    {"is_abstract", RCC_TR_ABSTRACT}, {"is_polymorphic", RCC_TR_POLY}, {"has_virtual_destructor", RCC_TR_VDTOR}, {"is_constructible", RCC_TR_CTIBLE},
    {"is_nothrow_constructible", RCC_TR_NCTIBLE}, {"is_trivially_constructible", RCC_TR_TCTIBLE}, {"is_assignable", RCC_TR_ASSIGN},
    {"is_nothrow_assignable", RCC_TR_NASSIGN}, {"is_trivially_assignable", RCC_TR_TASSIGN}, {"is_convertible", RCC_TR_CONV}, {"is_convertible_to", RCC_TR_CONV},
    {"is_nothrow_convertible", RCC_TR_NCONV}, {"is_destructible", RCC_TR_DTIBLE}, {"is_nothrow_destructible", RCC_TR_NDTIBLE},
    {"is_trivially_destructible", RCC_TR_TDTIBLE}, {"has_trivial_destructor", RCC_TR_TDTIBLE}, {"is_function", RCC_TR_FUNCTION}, {"is_reference", RCC_TR_REF},
    {"is_lvalue_reference", RCC_TR_LREF}, {"is_rvalue_reference", RCC_TR_RREF}, {"is_array", RCC_TR_ARRAY}, {"is_bounded_array", RCC_TR_BARRAY},
    {"is_unbounded_array", RCC_TR_UARRAY}, {"is_pointer", RCC_TR_PTR}, {"is_const", RCC_TR_CONST}, {"is_volatile", RCC_TR_VOLATILE}, {"is_object", RCC_TR_OBJECT},
    {"is_scalar", RCC_TR_SCALAR}, {"is_member_pointer", RCC_TR_MEMPTR}, {"is_member_object_pointer", RCC_TR_MEMOBJ}, {"is_member_function_pointer", RCC_TR_MEMFN},
    {"array_rank", RCC_TR_RANK}, {"array_extent", RCC_TR_EXTENT}, {"has_unique_object_representations", RCC_TR_UNIQUE},
    {"reference_constructs_from_temporary", RCC_TR_REFTMP}, {"reference_converts_from_temporary", RCC_TR_REFCONV}, {"reference_binds_to_temporary", RCC_TR_REFTMP},
    {"is_void", RCC_TR_VOID}, {"is_integral", RCC_TR_INTEGRAL}, {"is_floating_point", RCC_TR_FLOAT}, {"is_arithmetic", RCC_TR_ARITH},
    {"is_fundamental", RCC_TR_FUND}, {"is_compound", RCC_TR_COMPOUND}, {"is_signed", RCC_TR_SIGNED}, {"is_unsigned", RCC_TR_UNSIGNED},
    {"is_complete_type", RCC_TR_COMPLETE}, {"has_trivial_constructor", RCC_TR_TDEF}, {"has_trivial_copy", RCC_TR_TCOPY}, {"has_nothrow_constructor", RCC_TR_NDEF},
    {"has_nothrow_copy", RCC_TR_NCOPY}, {"is_scoped_enum", RCC_TR_SENUM}, {"is_layout_compatible", RCC_TR_LAYOUT}, {"is_pointer_interconvertible_base_of", RCC_TR_PIBASE},
    {"has_nothrow_assign", RCC_TR_HNASG}, {"has_trivial_assign", RCC_TR_HTASG}};

static int RCC_xfindtrait(const RCC_Sym *y) {
    size_t i;
    if (strncmp(y->name, "__", 2) || (y->name[2] != 'i' && y->name[2] != 'h' && y->name[2] != 'a' && y->name[2] != 'r' && y->name[2] != 'b')) return 0;
    for (i = 0; i < sizeof RCC_xtraits / sizeof *RCC_xtraits; i++) if (!strcmp(y->name + 2, RCC_xtraits[i].name)) return RCC_xtraits[i].id;
    return 0;
}

/* Types and other template arguments up to the ')'. */
static int RCC_xtypelist(RCC_State *S, RCC_Type **v, int max) {
    int n = 0, i, k, old = S->x->c.pidx;
    RCC_Tok *st, *e;
    while (S->tok.k != ')') {
        st = RCC_POS(S);
        k = RCC_xexpand(S, &e);
        for (i = 0; i < (k < 0 ? 1 : k); i++) {
            if (k >= 0) { RCC_xseek(S, st); S->x->c.pidx = i; }
            if (n == max) RCC_error(S, S->tok.loc, "too many types");
            v[n++] = RCC_xtypeid(S);
        }
        S->x->c.pidx = old;
        if (k >= 0) RCC_xseek(S, e);
        else if (RCC_accept(S, RCC_T_ELLIPSIS)) v[n - 1] = S->x->t_dep;
        if (S->tok.k != ')') RCC_expect(S, ',');
    }
    return n;
}

static int RCC_xtdtible(RCC_State *S, RCC_Type *t, int how) { /* destructible: 0 at all, 1 without throwing, 2 trivially */
    RCC_Decl *d;
    if (t->ref) return 1;
    if (t->kind == RCC_VOID || t->kind == RCC_FUNC || (t->kind == RCC_ARRAY && t->len < 0)) return 0;
    while (t->kind == RCC_ARRAY) t = t->base;
    if (!RCC_xisclass(t)) return 1;
    if (!RCC_xcomplete(S, t)) RCC_error(S, S->tok.loc, "'%s' is incomplete", RCC_xtystr(S, t));
    RCC_xdeclimplicit(S, RCC_xclsof(t));
    d = RCC_xclsof(t)->dtor;
    if (d && (d->del || d->acc)) return 0;
    if (RCC_xclsof(t)->isunion && (!d || d->implicit)) { /* deleted if a member needs one */
        const RCC_Field *f;
        for (f = t->uq->rec->fields; f; f = f->next) if (RCC_xisclass(f->ty) && RCC_xhasdtor(S, f->ty)) return 0;
    }
    if (how == 2) return !RCC_xhasdtor(S, t);
    return how == 0 || !d || RCC_xnothrowfn(S, d);
}

/* May a template parameter have type t? */
static int RCC_xstructural(RCC_State *S, RCC_Type *t) {
    const RCC_Field *f;
    RCC_Cls *c;
    int i;
    if (t->ref) return t->ref == 1;
    if (t->kind == RCC_VOID || t->kind == RCC_FUNC || t->kind == RCC_ARRAY) return 0;
    c = RCC_xclsof(t);
    if (!c) return 1;
    if (!RCC_xcomplete(S, t)) RCC_error(S, S->tok.loc, "'%s' is incomplete", RCC_xtystr(S, t));
    if (RCC_xhasdtor(S, t)) return 0;
    for (i = 0; i < c->nbase; i++) if (c->base[i].acc || !RCC_xstructural(S, c->base[i].ty)) return 0;
    for (f = t->uq->rec->fields; f; f = f->next) if (!f->isbase) {
        t = f->ty;
        while (t->kind == RCC_ARRAY) t = t->base;
        if (f->acc || f->mut || !RCC_xstructural(S, t)) return 0;
    }
    return 1;
}

/* Can a t be made from the types a? how: 1 without throwing, 2 trivially. */
static int RCC_xmakes(RCC_State *S, RCC_Type *t, RCC_Type **a, int n, int how, int copyinit) {
    RCC_Soft s;
    RCC_Node *args = NULL, **pa = &args, *r;
    int i, ok = 0, throws = S->x->c.throws;
    uint8_t un = S->x->c.uneval;
    if (t->kind == RCC_VOID || t->kind == RCC_FUNC) return 0;
    if (t->kind == RCC_ARRAY && n && (S->std < 2020 || t->len < 0 || copyinit)) return 0;
    if (t->kind == RCC_ARRAY && n == 1 && RCC_xnoref(a[0])->kind == RCC_ARRAY) { const RCC_Type *b = t; while (b->kind == RCC_ARRAY) b = b->base; if (!RCC_xisclass(b)) return 0; }
    if (t->kind == RCC_ARRAY && !n) { if (t->len < 0) return 0; while (t->kind == RCC_ARRAY) t = t->base; }
    if (t->ref && n != 1) return 0;
    if (!t->ref && !RCC_xisclass(t) && t->kind != RCC_ARRAY && n > 1) return 0;
    for (i = 0; i < n; i++) { if (a[i]->kind == RCC_VOID || (a[i]->kind == RCC_FUNC && a[i]->fq)) return 0; *pa = RCC_xfakenode(S, a[i]); pa = &(*pa)->next; }
    if (RCC_xisclass(t) && !RCC_xcomplete(S, t)) RCC_error(S, S->tok.loc, "'%s' is incomplete", RCC_xtystr(S, t));
    if (RCC_TRY(S, s)) {
        S->x->c.uneval = 1;
        S->x->c.trait = 1;
        S->x->c.throws = 0;
        if (copyinit || t->ref) r = RCC_xconvert(S, args, t, copyinit ? 0 : RCC_I_DIRECT, "initialization");
        else if (!n) r = RCC_xvalueinit(S, RCC_xuq(S, t), S->tok.loc);
        else r = RCC_xconstruct(S, RCC_xuq(S, t), args, RCC_I_DIRECT, S->tok.loc);
        if (RCC_xisclass(t) && RCC_xclsof(t)->abstract) r = NULL;
        ok = r != NULL;
        if (how == 1 && S->x->c.throws) ok = 0;
        if (how == 2 && ok) {
            RCC_Node *q = r;
            while (q->op == RCC_N_CAST || q->op == RCC_N_DEREF || q->op == RCC_N_ADDR) q = q->a;
            if (n > 1 && q->op == RCC_N_XAGG) { /* C++20: T(a, b) of an aggregate */
                for (q = q->b; q; q = q->next) if (q->op == RCC_N_XCTOR || q->op == RCC_N_CALL || q->op == RCC_N_XTEMP || q->op == RCC_N_XAGG) ok = 0;
            } else if (q->op == RCC_N_XCTOR || q->op == RCC_N_CALL || q->op == RCC_N_XTEMP || q->op == RCC_N_XAGG) ok = 0;
            if (!n && RCC_xisclass(t) && RCC_xclsof(t)->ntdef) ok = 0;
        }
        RCC_xsoftout(S, &s, 0);
    } else { RCC_xsoftout(S, &s, 1); ok = 0; }
    S->x->c.uneval = un;
    S->x->c.trait = 0;
    S->x->c.throws = throws;
    if (ok && !t->ref) ok = RCC_xtdtible(S, t, how);
    return ok;
}

static int RCC_xassigns(RCC_State *S, RCC_Type *t, RCC_Type *a, int how) {
    RCC_Soft s;
    int ok = 0, throws = S->x->c.throws;
    uint8_t un = S->x->c.uneval;
    if (t->kind == RCC_VOID || a->kind == RCC_VOID || (a->kind == RCC_FUNC && a->fq)) return 0;
    if (RCC_TRY(S, s)) {
        RCC_Node *l = RCC_xfakenode(S, t), *r;
        S->x->c.uneval = 1;
        S->x->c.throws = 0;
        if (!RCC_xisclass(l->ty) && !t->ref) RCC_error(S, S->tok.loc, "not assignable");
        if (!RCC_xisclass(l->ty) && t->ref == 2) RCC_error(S, S->tok.loc, "not assignable");
        r = RCC_xassignto(S, l, RCC_xfakenode(S, a), S->tok.loc);
        ok = !(how == 1 && S->x->c.throws) && !(how == 2 && r->op != RCC_N_ASSIGN && !(r->op == RCC_N_COMMA && r->b->op == RCC_N_SLOT));
        RCC_xsoftout(S, &s, 0);
    } else { RCC_xsoftout(S, &s, 1); ok = 0; }
    S->x->c.uneval = un;
    S->x->c.throws = throws;
    return ok;
}

static int RCC_xtrivcopyable(RCC_State *S, RCC_Type *t) {
    RCC_Cls *c;
    RCC_Decl *d[4];
    int i, any = 0;
    while (t->kind == RCC_ARRAY) t = t->base;
    if (t->ref || t->kind == RCC_VOID || t->kind == RCC_FUNC) return 0;
    if (!(c = RCC_xclsof(t))) return 1;
    if (!RCC_xcomplete(S, t)) RCC_error(S, S->tok.loc, "'%s' is incomplete", RCC_xtystr(S, t));
    RCC_xdeclimplicit(S, c);
    if (RCC_xhasdtor(S, t) && !(c->dtor && c->dtor->del && !c->dtor->implicit)) return 0;
    for (i = 0; i < 4; i++) d[i] = RCC_xfindck(S, c, i > 1, i & 1 ? 11 : 10);
    if (d[0] && !d[0]->del) { any = 1; if (c->ntcopy) return 0; }
    if (d[1] && !d[1]->del) { any = 1; if (c->ntmove) return 0; }
    if (d[2] && !d[2]->del) { any = 1; if (c->ntcasg) return 0; }
    if (d[3] && !d[3]->del) { any = 1; if (c->ntmasg) return 0; }
    return any || !c->dyn; /* with none of them left, compilers agree on this */
}

static int64_t RCC_xunique(RCC_State *S, RCC_Type *t) { /* the size without padding if every bit counts, or -1 */
    RCC_Field *f;
    int64_t n = 0, bits = 0;
    if (t->kind == RCC_ARRAY) { n = RCC_xunique(S, t->base); return n < 0 ? -1 : n * t->len; }
    if (RCC_isflo(t) || t->ref || t->kind == RCC_FUNC || t->kind == RCC_VOID) return -1;
    if (!RCC_xisclass(t)) return RCC_sizeof(S, t);
    if (!RCC_xtrivcopyable(S, t) || RCC_xclsof(t)->dyn) return -1;
    if (RCC_xclsof(t)->empty) return 0;
    for (f = t->rec->fields; f; f = f->next) {
        int64_t k;
        if (f->bitw > 0 && !f->name) return -1;
        if (f->bitw >= 0) { bits += f->bitw; continue; }
        if (f->ty->ref) k = 8; else k = RCC_xunique(S, f->ty);
        if (k < 0 || (!f->isbase && k != RCC_sizeof(S, f->ty))) return -1;
        if (RCC_xclsof(t)->isunion) { if (k != RCC_sizeof(S, t)) return -1; n = k; } else n += k;
    }
    return n + bits / 8;
}

static int64_t RCC_xtraitval(RCC_State *S, int id, RCC_Type **v, int n, uint32_t loc) {
    RCC_Type *t = v[0], *u = n > 1 ? v[1] : NULL, *e = t;
    RCC_Cls *c;
    int k = RCC_xcat(t);
    if (n < 1 || (!u && (id == RCC_TR_SAME || id == RCC_TR_LAYOUT || id == RCC_TR_PIBASE || id == RCC_TR_BASEOF || id == RCC_TR_ASSIGN || id == RCC_TR_NASSIGN || id == RCC_TR_TASSIGN || id == RCC_TR_CONV || id == RCC_TR_NCONV || id == RCC_TR_REFTMP))) RCC_error(S, loc, "too few types");
    while (e->kind == RCC_ARRAY) e = e->base;
    c = RCC_xclsof(e);
    if (c && ((id >= RCC_TR_FINAL && id <= RCC_TR_VDTOR) || id == RCC_TR_UNIQUE || (id >= RCC_TR_TDEF && id <= RCC_TR_NCOPY))) {
        if (!RCC_xcomplete(S, e)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, e));
        RCC_xdeclimplicit(S, c);
    }
    if (id >= RCC_TR_FINAL && id <= RCC_TR_VDTOR && t->kind == RCC_ARRAY && (id == RCC_TR_FINAL || id == RCC_TR_EMPTY || id == RCC_TR_ABSTRACT || id == RCC_TR_POLY || id == RCC_TR_VDTOR)) c = NULL;
    switch (id) {
    case RCC_TR_SAME: return t == u;
    case RCC_TR_LAYOUT: return RCC_xsamelayout(S, t, u);
    case RCC_TR_PIBASE: {
        RCC_Path p;
        if (!RCC_xisclass(t) || !RCC_xisclass(u) || RCC_xclsof(t)->isunion || RCC_xclsof(u)->isunion) return 0;
        if (t->uq == u->uq) return 1;
        RCC_xcomplete(S, u);
        return RCC_xbase(S, u, t, &p) && RCC_xstdlayout(RCC_xclsof(u));
    }
    case RCC_TR_BASEOF: case RCC_TR_VBASEOF: {
        RCC_Path p;
        int i;
        t = t->ref ? t : t->uq; u = u->ref ? u : u->uq;
        if (!RCC_xisclass(t) || !RCC_xisclass(u) || t->kind == RCC_UNION || u->kind == RCC_UNION) return 0;
        if (t == u) return id == RCC_TR_BASEOF;
        if (!RCC_xcomplete(S, u)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, u));
        if (id == RCC_TR_BASEOF) return RCC_xbase(S, u, t, &p) != 0;
        for (i = 0; i < RCC_xclsof(u)->nvb; i++) if (RCC_xclsof(u)->vb[i].ty == t) return 1;
        return 0;
    }
    case RCC_TR_ENUM: return k == RCC_C_ENUM;
    case RCC_TR_SENUM: return k == RCC_C_ENUM && t->scoped;
    case RCC_TR_CLASS: return RCC_xisclass(t) && t->kind == RCC_STRUCT;
    case RCC_TR_UNION: return RCC_xisclass(t) && t->kind == RCC_UNION;
    case RCC_TR_FINAL: return c && c->final;
    case RCC_TR_EMPTY: return c && c->empty && !c->isunion;
    case RCC_TR_POD: return !t->ref && t->kind != RCC_FUNC && t->kind != RCC_VOID && (!c || (RCC_xtrivcopyable(S, e) && !c->ntdef && RCC_xstdlayout(c)));
    case RCC_TR_TRIVIAL: return !t->ref && t->kind != RCC_FUNC && t->kind != RCC_VOID && (!c || (RCC_xtrivcopyable(S, e) && !c->ntdef && RCC_xdefaultable(S, c, e, 0)));
    case RCC_TR_TCOPYABLE: return RCC_xtrivcopyable(S, t);
    case RCC_TR_STDLAY: return !t->ref && t->kind != RCC_FUNC && t->kind != RCC_VOID && (!c || RCC_xstdlayout(c));
    case RCC_TR_LITERAL: return !c || (!RCC_xhasdtor(S, e) && (c->isagg || c->constexprctor || c->lambda || !c->ntdef));
    case RCC_TR_STRUCTURAL: return RCC_xstructural(S, t);
    case RCC_TR_LIFETIME: return !t->ref && t->kind != RCC_FUNC && t->kind != RCC_VOID && (t->kind == RCC_ARRAY || !c || (c->isagg ? !c->dtor || c->dtor->implicit || (c->dtor->dflt && !c->dtor->oml) : RCC_xtrivcopyable(S, e) && c->dtor && !c->dtor->del));
    case RCC_TR_AGG: return t->kind == RCC_ARRAY || (c && c->isagg);
    case RCC_TR_ABSTRACT: return c && c->abstract;
    case RCC_TR_POLY: return c && RCC_xispoly(c);
    case RCC_TR_VDTOR: return c && c->dtor && c->dtor->virt;
    case RCC_TR_CTIBLE: return RCC_xmakes(S, t, v + 1, n - 1, 0, 0);
    case RCC_TR_NCTIBLE: return RCC_xmakes(S, t, v + 1, n - 1, 1, 0);
    case RCC_TR_TCTIBLE: return RCC_xmakes(S, t, v + 1, n - 1, 2, 0);
    case RCC_TR_ASSIGN: return RCC_xassigns(S, t, u, 0);
    case RCC_TR_HNASG: case RCC_TR_HTASG:
        for (u = t; u->kind == RCC_ARRAY; u = u->base) {}
        if (u->ref || u->kind == RCC_VOID || RCC_xcv(u) & RCC_CONST) return 0;
        return RCC_xassigns(S, RCC_xref(S, u, 1), RCC_xref(S, RCC_xqual(S, u, RCC_CONST), 1), id == RCC_TR_HTASG ? 2 : 1);
    case RCC_TR_NASSIGN: return RCC_xassigns(S, t, u, 1);
    case RCC_TR_TASSIGN: return RCC_xassigns(S, t, u, 2);
    case RCC_TR_CONV: case RCC_TR_NCONV:
        if (u->kind == RCC_VOID) return t->kind == RCC_VOID;
        if (t->kind == RCC_VOID || u->kind == RCC_ARRAY || u->kind == RCC_FUNC) return 0;
        return RCC_xmakes(S, u, &t, 1, id == RCC_TR_NCONV, 1);
    case RCC_TR_DTIBLE: return RCC_xtdtible(S, t, 0);
    case RCC_TR_NDTIBLE: return RCC_xtdtible(S, t, 1);
    case RCC_TR_TDTIBLE: return RCC_xtdtible(S, t->kind == RCC_ARRAY ? e : t, 2);
    case RCC_TR_FUNCTION: return t->kind == RCC_FUNC;
    case RCC_TR_REF: return t->ref != 0;
    case RCC_TR_LREF: return t->ref == 1;
    case RCC_TR_RREF: return t->ref == 2;
    case RCC_TR_ARRAY: return t->kind == RCC_ARRAY;
    case RCC_TR_BARRAY: return t->kind == RCC_ARRAY && t->len >= 0;
    case RCC_TR_UARRAY: return t->kind == RCC_ARRAY && t->len < 0;
    case RCC_TR_PTR: return k == RCC_C_PTR;
    case RCC_TR_CONST: return (RCC_xcv(t) & RCC_CONST) != 0 && !t->ref;
    case RCC_TR_VOLATILE: return (RCC_xcv(t) & RCC_VOLATILE) != 0 && !t->ref;
    case RCC_TR_OBJECT: return !t->ref && t->kind != RCC_FUNC && t->kind != RCC_VOID;
    case RCC_TR_SCALAR: return k >= RCC_C_NULL && k <= RCC_C_MEMPTR;
    case RCC_TR_MEMPTR: return k == RCC_C_MEMPTR;
    case RCC_TR_MEMOBJ: return k == RCC_C_MEMPTR && !RCC_xispmf(t);
    case RCC_TR_MEMFN: return k == RCC_C_MEMPTR && RCC_xispmf(t);
    case RCC_TR_RANK: for (n = 0; t->kind == RCC_ARRAY; t = t->base) n++; return n;
    case RCC_TR_UNIQUE: { int64_t z = RCC_xunique(S, t); return z > 0 && z == RCC_sizeof(S, t); }
    case RCC_TR_REFTMP: case RCC_TR_REFCONV: {
        RCC_Type *b;
        if (!t->ref || u->kind == RCC_VOID || !RCC_xmakes(S, t, &u, 1, 0, id == RCC_TR_REFCONV)) return 0;
        b = RCC_xuq(S, t->base);
        if (RCC_xuq(S, RCC_xnoref(u)) == b) return !u->ref;
        { RCC_Path p; if (RCC_xisclass(b) && RCC_xisclass(RCC_xnoref(u)) && RCC_xbase(S, RCC_xnoref(u)->uq, b, &p)) return !u->ref; }
        if (!RCC_xisclass(RCC_xnoref(u))) return 1;
        { RCC_Ics i; memset(&i, 0, sizeof i); RCC_xics(S, RCC_xfakenode(S, u), t, id == RCC_TR_REFTMP ? RCC_I_DIRECT : 0, &i); return i.fn && i.fn->sp == RCC_SP_CONV ? !i.fn->ty->base->ref : i.tolref; }
    }
    case RCC_TR_VOID: return t->kind == RCC_VOID;
    case RCC_TR_INTEGRAL: return k == RCC_C_INT;
    case RCC_TR_FLOAT: return k == RCC_C_FLOAT;
    case RCC_TR_ARITH: return k == RCC_C_INT || k == RCC_C_FLOAT;
    case RCC_TR_FUND: return k <= RCC_C_FLOAT;
    case RCC_TR_COMPOUND: return k > RCC_C_FLOAT;
    case RCC_TR_SIGNED: return k == RCC_C_FLOAT || (k == RCC_C_INT && !RCC_isunsigned(S, t->uq));
    case RCC_TR_UNSIGNED: return k == RCC_C_INT && RCC_isunsigned(S, t->uq);
    case RCC_TR_COMPLETE: return t->kind != RCC_VOID && !(t->kind == RCC_ARRAY && t->len < 0) && RCC_xcompletety(S, t);
    case RCC_TR_TDEF: return RCC_xmakes(S, t->kind == RCC_ARRAY ? e : t, NULL, 0, 2, 0);
    case RCC_TR_NDEF: return RCC_xmakes(S, t->kind == RCC_ARRAY ? e : t, NULL, 0, 1, 0);
    case RCC_TR_TCOPY: case RCC_TR_NCOPY: u = RCC_xref(S, RCC_xqual(S, e, RCC_CONST), 1); return RCC_xmakes(S, e, &u, 1, id == RCC_TR_TCOPY ? 2 : 1, 0);
    }
    return 0;
}

/* ---- traits that name a type ---- */

static const char *const RCC_xtytraits[] = {"underlying_type", "remove_cv", "remove_const", "remove_volatile", "remove_reference", "remove_reference_t", "remove_cvref", "remove_extent",
    "remove_all_extents", "remove_pointer", "add_pointer", "add_lvalue_reference", "add_rvalue_reference", "decay", "make_signed", "make_unsigned"};

static int RCC_xistypetrait(const RCC_Sym *y) {
    size_t i;
    if (strncmp(y->name, "__", 2) || !strchr("urdma", y->name[2]) || y->decl) return 0;
    for (i = 0; i < sizeof RCC_xtytraits / sizeof *RCC_xtytraits; i++) if (!strcmp(y->name + 2, RCC_xtytraits[i])) return (int)i + 1;
    return 0;
}

static RCC_Type *RCC_xtypetrait(RCC_State *S, RCC_Sym *y) {
    int id = RCC_xistypetrait(y), refable;
    RCC_Type *t, *u;
    uint32_t loc = S->tok.loc;
    if (!id) return NULL;
    RCC_next(S);
    RCC_expect(S, '(');
    { uint8_t gt = S->x->c.nogt; S->x->c.nogt = 0; t = RCC_xtypeid(S); S->x->c.nogt = gt; }
    RCC_expect(S, ')');
    if (t->dep) return RCC_xdeptype(S, RCC_XK_DEP);
    refable = t->kind != RCC_VOID && !(t->kind == RCC_FUNC && t->fq);
    switch (id) {
    case 1:
        if (!t->isenum) RCC_error(S, loc, "'%s' is not an enumeration", RCC_xtystr(S, t));
        t = t->uq;
        return t->under ? t->under : &S->types[t->kind];
    case 2: return t->ref ? t : RCC_xuq(S, t);
    case 3: return t->ref ? t : RCC_xqualto(S, t, RCC_xcv(t) & ~RCC_CONST);
    case 4: return t->ref ? t : RCC_xqualto(S, t, RCC_xcv(t) & ~RCC_VOLATILE);
    case 5: case 6: return RCC_xnoref(t);
    case 7: return RCC_xuq(S, RCC_xnoref(t));
    case 8: return t->kind == RCC_ARRAY ? t->base : t;
    case 9: while (t->kind == RCC_ARRAY) t = t->base; return t;
    case 10: return RCC_xisptr(t) ? t->base : t;
    case 11: return t->kind == RCC_FUNC && t->fq ? t : RCC_xptr(S, RCC_xnoref(t));
    case 12: return refable ? RCC_xref(S, t, 1) : t;
    case 13: return refable ? RCC_xref(S, t, 2) : t;
    case 14: t = RCC_xnoref(t); return RCC_xdecayty(S, t);
    default: { /* make_signed, make_unsigned */
        static const uint8_t k[] = {RCC_SCHAR, RCC_SHORT, RCC_INT, RCC_LONG, RCC_LLONG};
        int i, want = (int)RCC_sizeof(S, t);
        u = t->uq;
        if (!u->isenum && !u->xk) for (i = 0; i < 5; i++) if (u->kind == k[i] || u->kind == k[i] + 1) return RCC_xqual(S, &S->types[k[i] + (id == 16)], t->quals);
        for (i = 0; i < 4 && RCC_sizeof(S, &S->types[k[i]]) != want; i++) {}
        return RCC_xqual(S, &S->types[k[i] + (id == 16)], t->quals);
    }
    }
}

/* An __atomic or __sync builtin. */
static RCC_Node *RCC_xatomic(RCC_State *S, const char *n, uint32_t loc) {
    RCC_Node *a[8], *args;
    int64_t v;
    int k = 0, i;
    RCC_next(S);
    RCC_expect(S, '(');
    args = RCC_xarglist(S, ')');
    if (RCC_xanydep(args)) return RCC_xdepnode(S);
    for (; args && k < 8; args = args->next) a[k++] = args;
    for (i = 0; i < k; i++) { a[i]->next = NULL; a[i] = RCC_xrval(S, a[i]); }
    if (strstr(n, "lock_free") && k && RCC_xconstval(S, a[0], &v)) a[0] = RCC_num(S, S->t_size, v);
    return RCC_atomicfn(S, n, a, k, loc);
}

/* ---- other builtins ---- */

static RCC_Node *RCC_xfloarg(RCC_State *S, RCC_Node *a) { a = RCC_xrval(S, a); return RCC_isflo(a->ty) ? RCC_node(S, RCC_N_CAST, a->ty->uq, a, NULL) : RCC_xconvert(S, a, &S->types[RCC_DOUBLE], 0, "argument"); }
static RCC_Node *RCC_xbn(RCC_State *S, int id, RCC_Node *a, RCC_Type *t) { RCC_Node *n = RCC_bnode(S, id, a); if (t) n->ty = t; return n; }
static RCC_Node *RCC_xpick(RCC_State *S, RCC_Node *c, RCC_Node *a, RCC_Node *b) { RCC_Node *n = RCC_node(S, RCC_N_COND, a->ty, c, a); n->c = b; return n; }

/* Builtins that rcc does not have, or that take part in overloading. */
static RCC_Node *RCC_xtrait(RCC_State *S, RCC_Sym *y, uint32_t loc, int *known) {
    static const char *const cmps[] = {"isless", "isgreater", "islessequal", "isgreaterequal"};
    static const int cmpk[] = {'<', '>', RCC_T_LE, RCC_T_GE};
    const char *n = y->name;
    RCC_Type *v[64], *ty;
    RCC_Node *a, *b, *r;
    int id, k, i;
    uint8_t gt = S->x->c.nogt;
    *known = 1;
    if ((id = RCC_xfindtrait(y)) != 0) {
        int64_t ext = 0;
        RCC_next(S);
        RCC_next(S);
        S->x->c.nogt = 0;
        if (id == RCC_TR_EXTENT) {
            v[0] = RCC_xtypeid(S);
            RCC_expect(S, ',');
            ext = RCC_xconstexpr(S);
            RCC_expect(S, ')');
            S->x->c.nogt = gt;
            if (v[0]->dep) return RCC_xdepnode(S);
            for (ty = v[0]; ext > 0 && ty->kind == RCC_ARRAY; ext--) ty = ty->base;
            return RCC_num(S, S->t_size, ty->kind == RCC_ARRAY && ty->len >= 0 ? ty->len : 0);
        }
        k = RCC_xtypelist(S, v, 64);
        RCC_expect(S, ')');
        S->x->c.nogt = gt;
        for (i = 0; i < k; i++) if (v[i]->dep) return RCC_xdepnode(S);
        return RCC_num(S, id == RCC_TR_RANK ? S->t_size : S->x->t_bool, RCC_xtraitval(S, id, v, k, loc));
    }
    if (!strncmp(n, "__atomic_", 9) || !strncmp(n, "__sync_", 7)) { RCC_Look l; if (!RCC_xlookup(S, y, &l)) return RCC_xatomic(S, n, loc); }
    if (!strcmp(n, "__is_constant_evaluated")) n = "__builtin_is_constant_evaluated";
    if (strncmp(n, "__builtin_", 10)) { *known = 0; return NULL; }
    n += 10;
    if (!strcmp(n, "is_constant_evaluated")) { RCC_next(S); RCC_next(S); RCC_expect(S, ')'); return RCC_node(S, RCC_N_XCEVAL, S->x->t_bool, NULL, NULL); }
    if (!strcmp(n, "rxx_scope")) { /* for <meta>: the function, class or namespace that the call is in */
        RCC_next(S); RCC_next(S); RCC_expect(S, ')');
        if (S->x->c.dep) return RCC_xdepinfo(S);
        return RCC_num(S, S->x->t_info, S->x->dloc ? RCC_xrhere(S, S->x->dfn, S->x->dsc) : RCC_xrhere(S, S->x->c.infn, S->x->c.sc));
    }
    if (!strcmp(n, "LINE") || !strcmp(n, "FILE") || !strcmp(n, "FUNCTION")) {
        RCC_File *f = NULL;
        int line = RCC_line_at(S, S->x->dloc ? S->x->dloc : loc, &f);
        const char *s = n[1] == 'I' ? f ? f->path : "" : RCC_xfname(S, S->x->dloc ? S->x->dfn : S->x->c.infn);
        RCC_next(S); RCC_next(S); RCC_expect(S, ')');
        if (*n == 'L') return RCC_num(S, RCC_INT_T(S), line);
        a = RCC_strnode(S, s, &S->types[RCC_CHAR], (int64_t)strlen(s) + 1);
        a->ty = a->u.d->ty = RCC_xarray(S, RCC_xqual(S, &S->types[RCC_CHAR], RCC_CONST), (int64_t)strlen(s) + 1, NULL);
        return RCC_xrval(S, a);
    }
    if (!strcmp(n, "is_corresponding_member") || !strcmp(n, "is_pointer_interconvertible_with_class")) {
        RCC_Cls *c[2];
        RCC_Type *w = S->t_size;
        int64_t len = 1;
        RCC_Node *args;
        RCC_next(S); RCC_next(S);
        b = NULL;
        args = RCC_xarglist(S, ')');
        if (RCC_xanydep(args)) return RCC_xdepnode(S);
        for (a = args, i = 0; a; a = a->next, i++) {
            if (i > (n[3] == 'c') || a->ty->xk != RCC_XK_MEMPTR) RCC_error(S, loc, "invalid argument");
            RCC_xcomplete(S, a->ty->cls);
            c[i] = RCC_xclsof(a->ty->cls);
            if (RCC_xispmf(a->ty) || !(RCC_xstdlayout(c[i]) || c[i]->isunion) || (n[3] == 'p' && !RCC_xfirstis(S, c[i], RCC_xuq(S, a->ty->base)))) len = 0;
        }
        if (i != 1 + (n[3] == 'c')) RCC_error(S, loc, "too few arguments");
        if (i == 2 && len) len = c[0]->isunion || c[1]->isunion || !RCC_xsamelayout(S, args->ty->base, args->next->ty->base) ? 0 : RCC_xcommoninit(S, c[0], c[1], NULL);
        if (!len) return RCC_num(S, S->x->t_bool, 0);
        a = args->next;
        r = RCC_node(S, RCC_N_CAST, w, RCC_xrval(S, args), NULL);
        if (a) b = RCC_node(S, RCC_N_CAST, w, RCC_xrval(S, a), NULL);
        if (i == 1) return RCC_xbuiltinop(S, RCC_T_EQ, r, RCC_num(S, w, 0), loc);
        return RCC_node(S, RCC_N_LAND, S->x->t_bool, RCC_xbool(S, RCC_xbuiltinop(S, RCC_T_EQ, r, b, loc)), RCC_xbool(S, RCC_xbuiltinop(S, '<', b, RCC_num(S, w, len), loc)));
    }
    if (!strcmp(n, "current_exception") || !strcmp(n, "uncaught_exceptions") || !strcmp(n, "observable_checkpoint")) {
        RCC_Look l;
        RCC_next(S); RCC_next(S); RCC_expect(S, ')');
        if (*n == 'o') return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL); /* nothing here moves back before undefined behaviour */
        if (*n == 'u') return RCC_xcallfn(S, RCC_xruntime(S, "_ZSt19uncaught_exceptionsv", "i"), NULL, NULL, loc, 0);
        if (!S->x->std || !RCC_xlookin(S, S->x->std, RCC_intern(S, n), &l) || !l.fn) RCC_error(S, loc, "'%s' needs <exception>", y->name);
        return RCC_xcallfn(S, l.fn->d, NULL, NULL, loc, 0);
    }
    if (!strcmp(n, "eh_ptr_adjust_ref")) { /* only does something in a constant expression */
        RCC_Look l;
        RCC_Sym *f = RCC_intern(S, "__rxx_eh_ref");
        if (!RCC_xlookin(S, S->x->glob, f, &l)) { RCC_xprelude(S, "extern \"C\" inline void __rxx_eh_ref ( void * , int ) { }"); RCC_xlookin(S, S->x->glob, f, &l); }
        RCC_next(S); RCC_next(S);
        return RCC_xcallfn(S, l.fn->d, NULL, RCC_xarglist(S, ')'), loc, 0);
    }
    if (!strcmp(n, "type_order")) { /* by their mangled names */
        const char *s[2];
        RCC_next(S); RCC_next(S);
        k = RCC_xtypelist(S, v, 2);
        RCC_expect(S, ')');
        if (k != 2) RCC_error(S, loc, "too few types");
        if (v[0]->dep || v[1]->dep) return RCC_xdepnode(S);
        for (i = 0; i < 2; i++) s[i] = RCC_xmangletype(S, "", v[i]);
        k = strcmp(s[0], s[1]);
        return RCC_xordval(S, RCC_xordering(S, 2, loc), k < 0 ? "less" : k ? "greater" : "equal", loc);
    }
    if (!strncmp(n, "coro_", 5)) return RCC_xcobuiltin(S, n, loc);
    if (!strcmp(n, "source_location")) { /* a pointer to a constant std::source_location::__impl */
        RCC_File *f = NULL;
        int line = RCC_line_at(S, S->x->dloc ? S->x->dloc : loc, &f), i;
        const char *s[2];
        RCC_Node *e[4];
        RCC_Look l;
        RCC_Decl *d;
        RCC_next(S); RCC_next(S); RCC_expect(S, ')');
        if (!S->x->std || !RCC_xlookin(S, S->x->std, RCC_intern(S, "source_location"), &l) || !l.tag || !RCC_xlookin(S, RCC_xclsof(l.tag->ty)->sc, RCC_intern(S, "__impl"), &l) || !(l.tag || l.d)) RCC_error(S, loc, "std::source_location::__impl is not declared");
        ty = (l.tag ? l.tag : l.d)->ty;
        s[0] = f ? f->path : "";
        { RCC_Decl *in = S->x->dloc ? S->x->dfn : S->x->c.infn; s[1] = in ? RCC_xpretty(S, in) : ""; }
        for (i = 0; i < 2; i++) { e[i] = RCC_strnode(S, s[i], &S->types[RCC_CHAR], (int64_t)strlen(s[i]) + 1); e[i]->ty = e[i]->u.d->ty = RCC_xarray(S, RCC_xqual(S, &S->types[RCC_CHAR], RCC_CONST), (int64_t)strlen(s[i]) + 1, NULL); }
        e[2] = RCC_num(S, S->types + RCC_UINT, line);
        e[3] = RCC_num(S, S->types + RCC_UINT, 0);
        if (f) { /* the column */
            const char *b = f->buf + ((S->x->dloc ? S->x->dloc : loc) - f->base), *q = b;
            while (q > f->buf && q[-1] != '\n') q--;
            e[3] = RCC_num(S, S->types + RCC_UINT, b - q + 1);
        }
        for (i = 0; i < 3; i++) e[i]->next = e[i + 1];
        d = RCC_xnewdecl(S, RCC_D_VAR, RCC_intern(S, RCC_fmt(S, "_ZGR.%d", ++S->x->nstatic)), RCC_xqual(S, ty, RCC_CONST));
        d->sc = S->x->abi;
        d->linkc = d->is_static = d->defined = d->cexpr = 1;
        d->cstate = 2;
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        if (!RCC_xconstbytes(S, RCC_xbraceinit(S, ty, RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, e[0]), RCC_I_LIST, loc), ty, &d->cbuf, &d->crel)) RCC_error(S, loc, "std::source_location::__impl is not as expected");
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        return RCC_xaddr(S, RCC_xvarnode(S, d, loc), RCC_xptr(S, d->ty));
    }
    if (!strcmp(n, "bit_cast")) {
        RCC_next(S); RCC_next(S);
        ty = RCC_xtypeid(S);
        RCC_expect(S, ',');
        a = RCC_xassign(S);
        RCC_expect(S, ')');
        if (ty->dep || RCC_xisdep(a)) return RCC_xdepnode(S);
        if (!RCC_xvc(a)) a = RCC_xtemp(S, a);
        RCC_xcompletety(S, ty);
        if (RCC_sizeof(S, a->ty) != RCC_sizeof(S, ty)) RCC_error(S, loc, "sizes differ in a bit cast from '%s' to '%s'", RCC_xtystr(S, a->ty), RCC_xtystr(S, ty));
        r = RCC_xderef(S, RCC_xaddr(S, a, RCC_xptr(S, ty->uq)), ty->uq, 1);
        return RCC_node(S, RCC_N_CAST, ty->uq, r, NULL);
    }
    if (!strcmp(n, "operator_new") || !strcmp(n, "operator_delete")) {
        RCC_Id q;
        RCC_next(S);
        memset(&q, 0, sizeof q);
        q.y = n[9] == 'n' ? S->x->y_new : S->x->y_delete;
        q.loc = loc;
        q.qual = 1;
        RCC_xlookin(S, S->x->glob, q.y, &q.l);
        return RCC_xovlnode(S, &q, NULL);
    }
    {
        static const char *const names[] = {"addressof", "launder", "isunordered", "islessgreater", "isnormal", "fpclassify", "clear_padding", "popcountg", "clzg", "ctzg",
                                            "constant_p", "assume_aligned", "has_attribute", "nans", "nansf", "nansl", "abs", "labs", "llabs"};
        static const char *const more[] = {"signbit", "isinf", "isnan", "isfinite", "isinf_sign"};
        int w = -1;
        for (i = 0; i < 16; i++) if (!strcmp(n, names[i])) w = i;
        for (i = 0; i < 4; i++) if (!strcmp(n, cmps[i])) w = 100 + i;
        for (i = 0; i < 5; i++) if (!strcmp(n, more[i])) w = 200 + i;
        if (w < 0 && !strncmp(n, "nan", 3)) w = 300;
        if (w < 0 && !strncmp(n, "huge_valf", 9) && n[9]) w = 301;
        if (w < 0 && !strcmp(n, "fabsf128")) w = 302;
        if (w < 0) {
            RCC_Tok *p = RCC_POS(S);
            RCC_next(S);
            if ((r = RCC_xvecbuiltin(S, n, loc)) != NULL) return r;
            RCC_xseek(S, p);
            *known = 0;
            return NULL;
        }
        RCC_next(S);
        RCC_next(S);
        a = RCC_xarglist(S, ')');
        if (RCC_xanydep(a)) return RCC_xdepnode(S);
        if (w != 301 && !a) RCC_error(S, loc, "too few arguments");
        b = a ? a->next : NULL;
        if (w != 6) for (r = a; r; r = r->next) if (r->op == RCC_N_XBRACE) RCC_error(S, loc, "invalid argument");
        if (w == 0) { if (a->op == RCC_N_XOVL) a = RCC_xrval(S, a)->a; if (RCC_xvc(a) != 1) RCC_error(S, loc, "the address of a temporary is taken"); return RCC_xaddr(S, a, NULL); }
        if (w == 1) return RCC_xrval(S, a);
        if (w == 6) return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL);
        if (w == 10) return RCC_xisknown(S, a);
        if (w == 11) return RCC_xconvert(S, a, S->t_voidp, 0, "argument");
        if (w == 7 || w == 8 || w == 9) {
            int sz;
            a = RCC_xrval(S, a);
            sz = (int)RCC_sizeof(S, a->ty);
            ty = &S->types[RCC_sizeof(S, a->ty) == 8 ? RCC_ULLONG : RCC_UINT];
            r = RCC_xbn(S, w == 7 ? (sz == 8 ? RCC_B_popcountll : RCC_B_popcount) : w == 8 ? (sz == 8 ? RCC_B_clzll : RCC_B_clz) : sz == 8 ? RCC_B_ctzll : RCC_B_ctz, RCC_cast(S, a, ty), NULL);
            if (w == 8 && sz < 4) r = RCC_binary(S, '-', r, RCC_num(S, RCC_INT_T(S), 32 - 8 * sz), loc);
            if (b) r = RCC_xpick(S, RCC_xbool(S, RCC_cast(S, a, ty)), r, RCC_xconvert(S, b, RCC_INT_T(S), 0, "argument"));
            return r;
        }
        if (w == 300 || (w >= 13 && w <= 15)) {
            double z = 0;
            i = (int)strlen(n) - 1;
            return RCC_flt(S, &S->types[strstr(n, "32") || n[i] == 'f' ? RCC_FLOAT : n[i] == 'l' || strstr(n, "128") ? RCC_LDOUBLE : RCC_DOUBLE], -(z / z));
        }
        if (w == 301) { double z = 0; return RCC_flt(S, &S->types[strstr(n, "32") ? RCC_FLOAT : strstr(n, "128") ? RCC_LDOUBLE : RCC_DOUBLE], 1 / z); }
        a->next = NULL;
        if (w == 5) { /* (nan, infinite, normal, subnormal, zero, x) */
            RCC_Node *c[6], *x;
            k = 0;
            c[k++] = RCC_xrval(S, a);
            for (r = b; r && k < 6; r = b) { b = r->next; r->next = NULL; c[k++] = RCC_xrval(S, r); }
            if (k < 6) RCC_error(S, loc, "too few arguments");
            x = RCC_xfloarg(S, c[5]);
            ty = x->ty;
            r = RCC_xpick(S, RCC_xbuiltinop(S, RCC_T_EQ, x, RCC_flt(S, ty, 0), loc), c[4],
                RCC_xpick(S, RCC_xbuiltinop(S, RCC_T_GE, RCC_xbn(S, RCC_B_fabs, x, ty), RCC_flt(S, ty, RCC_sizeof(S, ty) == 4 ? 1.17549435e-38L : RCC_sizeof(S, ty) == 8 ? 2.2250738585072014e-308L : 3.36210314311209350626e-4932L), loc), c[2], c[3]));
            return RCC_xpick(S, RCC_xbool(S, RCC_xbn(S, RCC_B_isnan, x, NULL)), c[0], RCC_xpick(S, RCC_xbool(S, RCC_xbn(S, RCC_B_isinf, x, NULL)), c[1], r));
        }
        a = RCC_xfloarg(S, a);
        if (w == 302) return RCC_xbn(S, RCC_B_fabs, a, a->ty);
        if (w >= 200) return RCC_xbn(S, w == 200 ? RCC_B_signbit : w == 202 ? RCC_B_isnan : w == 203 ? RCC_B_isfinite : RCC_B_isinf, a, NULL);
        if (w == 4) {
            ty = a->ty;
            r = RCC_xbuiltinop(S, RCC_T_GE, RCC_xbn(S, RCC_B_fabs, a, ty), RCC_flt(S, ty, RCC_sizeof(S, ty) == 4 ? 1.17549435e-38L : RCC_sizeof(S, ty) == 8 ? 2.2250738585072014e-308L : 3.36210314311209350626e-4932L), loc);
            return RCC_node(S, RCC_N_LAND, RCC_INT_T(S), r, RCC_xbool(S, RCC_xbn(S, RCC_B_isfinite, a, NULL)));
        }
        if (!b) RCC_error(S, loc, "too few arguments");
        b = RCC_xfloarg(S, b);
        if (w >= 100) return RCC_xbuiltinop(S, cmpk[w - 100], a, b, loc);
        if (w == 2) return RCC_node(S, RCC_N_LOR, RCC_INT_T(S), RCC_xbool(S, RCC_xbn(S, RCC_B_isnan, a, NULL)), RCC_xbool(S, RCC_xbn(S, RCC_B_isnan, b, NULL)));
        return RCC_node(S, RCC_N_LOR, RCC_INT_T(S), RCC_xbuiltinop(S, '<', a, b, loc), RCC_xbuiltinop(S, '>', a, b, loc));
    }
}

static int RCC_xhasbuiltin(const RCC_Sym *y) { /* __has_builtin */
    static const char *const other[] = {"__builtin_addressof", "__builtin_launder", "__builtin_shufflevector", "__builtin_convertvector", "__builtin_elementwise_sqrt", "__builtin_is_constant_evaluated", "__builtin_operator_new", "__builtin_operator_delete",
                                        "__builtin_LINE", "__builtin_is_corresponding_member", "__builtin_is_pointer_interconvertible_with_class", "__builtin_FILE", "__builtin_FUNCTION", "__builtin_source_location", "__builtin_coro_done", "__builtin_coro_resume", "__builtin_coro_destroy", "__builtin_coro_promise", "__builtin_bit_cast", "__builtin_current_exception", "__builtin_uncaught_exceptions", "__builtin_eh_ptr_adjust_ref", "__builtin_observable_checkpoint", "__builtin_type_order", "__make_integer_seq", "__type_pack_element", "__builtin_popcountg", "__builtin_clzg", "__builtin_ctzg"};
    size_t i;
    if (RCC_xfindtrait(y) || RCC_find_builtin(y)) return 1;
    if (!strncmp(y->name, "__", 2)) for (i = 0; i < sizeof RCC_xtytraits / sizeof *RCC_xtytraits; i++) if (!strcmp(y->name + 2, RCC_xtytraits[i])) return 1;
    for (i = 0; i < sizeof other / sizeof *other; i++) if (!strcmp(y->name, other[i])) return 1;
    return 0;
}

/* rcc's builtins, with C++ expressions; the current token is the '('. */
static RCC_Node *RCC_xbuiltin(RCC_State *S, int id, uint32_t loc) {
    RCC_Node *a = NULL, *b, *c, *n;
    RCC_Type *t;
    uint8_t gt = S->x->c.nogt;
    RCC_expect(S, '(');
    S->x->c.nogt = 0;
    if (id == RCC_B_offsetof) {
        int64_t off = 0;
        t = RCC_xtypeid(S);
        if (!t->dep && !RCC_xcompletety(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
        RCC_expect(S, ',');
        for (;;) { /* a.b[1].c */
            RCC_Look l;
            RCC_Decl *d;
            if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected a member");
            if (!t->dep) {
                if (!RCC_xisclass(t) || !RCC_xlookin(S, RCC_xclsof(t)->sc, S->tok.u.id, &l) || !l.d || l.d->kind != RCC_D_FIELD) RCC_error(S, S->tok.loc, "no member '%s'", S->tok.u.id->name);
                { RCC_Path p; if (l.d->sc->cls != RCC_xclsof(t) && RCC_xbase(S, t->uq, l.d->sc->cls->ty, &p)) off += p.off; }
                for (d = l.d; d; d = d->alt) off += d->fld->off;
                t = l.d->fld->ty;
            }
            RCC_next(S);
            while (RCC_accept(S, '[')) { int64_t i = RCC_xconstexpr(S); RCC_expect(S, ']'); if (!t->dep) { t = t->base; off += i * RCC_sizeof(S, t); } }
            if (!RCC_accept(S, '.')) break;
        }
        RCC_expect(S, ')');
        S->x->c.nogt = gt;
        return t->dep ? RCC_xdepnode(S) : RCC_num(S, S->t_size, off);
    }
    if (id == RCC_B_va_arg) {
        a = RCC_xassign(S);
        RCC_expect(S, ',');
        t = RCC_xtypeid(S);
        RCC_expect(S, ')');
        S->x->c.nogt = gt;
        if (t->dep || RCC_xisdep(a)) { n = RCC_xdepnode(S); n->ty = t; return n; }
        n = RCC_node(S, RCC_N_VAARG, t, RCC_vaptr(S, a), NULL);
        return n;
    }
    if (id == RCC_B_types_compatible_p) {
        RCC_Type *u;
        t = RCC_xtypeid(S); RCC_expect(S, ','); u = RCC_xtypeid(S); RCC_expect(S, ')');
        S->x->c.nogt = gt;
        return RCC_num(S, RCC_INT_T(S), t->uq == u->uq);
    }
    a = RCC_xarglist(S, ')');
    S->x->c.nogt = gt;
    if (RCC_xanydep(a)) return RCC_xdepnode(S);
    b = a ? a->next : NULL;
    c = b ? b->next : NULL;
    if (a) a->next = NULL;
    if (b) b->next = NULL;
    if (!a && id != RCC_B_unreachable && id != RCC_B_trap && id != RCC_B_pause && !(id >= RCC_B_inf && id <= RCC_B_infl)) RCC_error(S, loc, "too few arguments");
    switch (id) {
    case RCC_B_va_start: return RCC_node(S, RCC_N_VASTART, RCC_VOID_T(S), RCC_vaptr(S, a), NULL);
    case RCC_B_va_end: return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_vaptr(S, a), NULL);
    case RCC_B_va_copy: return RCC_node(S, RCC_N_VACOPY, RCC_VOID_T(S), RCC_vaptr(S, a), RCC_vaptr(S, b));
    case RCC_B_expect: return RCC_xconvert(S, a, &S->types[RCC_LONG], RCC_I_DIRECT, "argument");
    case RCC_B_constant_p: return RCC_xisknown(S, a);
    case RCC_B_alloca: if (S->f) S->f->hasalloca = 1; return RCC_node(S, RCC_N_ALLOCA, S->t_voidp, RCC_xconvert(S, a, &S->types[RCC_ULLONG], 0, "argument"), NULL);
    case RCC_B_prefetch: return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_xrval(S, a), NULL);
    case RCC_B_object_size: return RCC_num(S, S->t_size, -1);
    case RCC_B_inf: case RCC_B_inff: case RCC_B_infl: { double z = 0; return RCC_flt(S, &S->types[id == RCC_B_inf ? RCC_DOUBLE : id == RCC_B_inff ? RCC_FLOAT : RCC_LDOUBLE], 1 / z); }
    case RCC_B_nan: case RCC_B_nanf: case RCC_B_nanl: { double z = 0; return RCC_flt(S, &S->types[id == RCC_B_nan ? RCC_DOUBLE : id == RCC_B_nanf ? RCC_FLOAT : RCC_LDOUBLE], -(z / z)); }
    case RCC_B_unreachable: case RCC_B_trap: case RCC_B_pause: return RCC_xbn(S, id, NULL, RCC_VOID_T(S));
    case RCC_B_frame_address: case RCC_B_return_address: return RCC_xbn(S, id, NULL, S->t_voidp);
    case RCC_B_complex:
        if (!b || !RCC_isarith(a->ty) || !RCC_isarith(b->ty)) RCC_error(S, loc, "__builtin_complex takes two numbers");
        t = RCC_xcomplex(S, RCC_common(S, a->ty, b->ty));
        a->next = b;
        b->next = NULL;
        return RCC_xconvert(S, RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, a), t, RCC_I_DIRECT, "argument");
    case RCC_B_choose_expr: { int64_t v = 0; if (!c || !RCC_xconstval(S, a, &v)) RCC_error(S, loc, "the condition is not constant"); return v ? b : c; }
    case RCC_B_add_overflow: case RCC_B_sub_overflow: case RCC_B_mul_overflow: {
        if (!c) RCC_error(S, loc, "too few arguments");
        a = RCC_xrval(S, a); b = RCC_xrval(S, b); c = RCC_xrval(S, c);
        if (!RCC_xisint(a->ty) || !RCC_xisint(b->ty) || !RCC_xisptr(c->ty) || !RCC_xisint(c->ty->base)) RCC_error(S, loc, "invalid arguments");
        n = RCC_xbn(S, id, RCC_cast(S, a, &S->types[RCC_LLONG]), S->x->t_bool);
        n->b = RCC_cast(S, b, &S->types[RCC_LLONG]);
        n->c = c;
        n->u.i = (RCC_sizeof(S, a->ty) == 8 && RCC_isunsigned(S, a->ty->uq)) || (RCC_sizeof(S, b->ty) == 8 && RCC_isunsigned(S, b->ty->uq));
        n->paren = RCC_sizeof(S, a->ty) > 4 || RCC_sizeof(S, b->ty) > 4 || RCC_sizeof(S, c->ty->base) > 4;
        return n;
    }
    }
    a = RCC_xrval(S, a);
    if (RCC_xisclass(a->ty)) a = RCC_xoffs(S, RCC_xtoscalar(S, a, 0));
    t = id >= RCC_B_abs && id <= RCC_B_llabs ? &S->types[id == RCC_B_abs ? RCC_INT : id == RCC_B_labs ? RCC_LONG : RCC_LLONG]
        : id == RCC_B_bswap64 || id == RCC_B_clzll || id == RCC_B_ctzll || id == RCC_B_popcountll || id == RCC_B_parityll ? &S->types[RCC_ULLONG]
        : id >= RCC_B_isnan ? (RCC_isflo(a->ty) ? a->ty->uq : &S->types[RCC_DOUBLE]) : &S->types[RCC_UINT];
    n = RCC_xbn(S, id, RCC_cast(S, a, t), NULL);
    if (id == RCC_B_bswap16) n->ty = &S->types[RCC_USHORT];
    if (id == RCC_B_bswap32) n->ty = &S->types[RCC_UINT];
    if (id == RCC_B_bswap64) n->ty = &S->types[RCC_ULLONG];
    if (id == RCC_B_fabs || id == RCC_B_sqrt || (id >= RCC_B_abs && id <= RCC_B_llabs)) n->ty = t;
    n->loc = loc;
    return n;
}

/* _Complex t: a template declared in unit.c. */
static RCC_Type *RCC_xcomplex(RCC_State *S, RCC_Type *t) {
    RCC_Targ *a = RCC_alloc(S, &S->perm, sizeof *a);
    a->k = RCC_A_TYPE;
    a->ty = t->uq;
    t = RCC_xspecialize(S, RCC_xentry(S, S->x->glob, S->x->y_cplx, 0)->tag, a, 1, S->tok.loc);
    t->cplx = 1; /* for how functions return it */
    return t;
}

/* 128-bit integers, which unit.c declares as a template */
static int RCC_xisint128(RCC_State *S, const RCC_Type *t) { return RCC_xisclass(t) && t->td && t->td->from && t->td->from->d->name == S->x->y_wide; }

static RCC_Type *RCC_xint128(RCC_State *S, int sign) { return RCC_xentry(S, S->x->glob, sign ? S->x->y_int128 : S->x->y_uint128, 0)->d->ty; }

/* __real__ x (im = 0) and __imag__ x */
static RCC_Node *RCC_xcplxpart(RCC_State *S, RCC_Node *n, int im, uint32_t loc) {
    RCC_Look l;
    if (RCC_xisdep(n)) return RCC_xdepnode(S);
    if (!RCC_xisclass(n->ty)) return im ? RCC_cast(S, RCC_num(S, RCC_INT_T(S), 0), n->ty->uq) : n;
    RCC_xcomplete(S, n->ty);
    if (!RCC_xlookin(S, RCC_xclsof(n->ty)->sc, RCC_intern(S, im ? "__im" : "__re"), &l) || !l.d) RCC_error(S, loc, "'%s' is not a complex number", RCC_xtystr(S, n->ty));
    return RCC_xfieldof(S, n, l.d, loc);
}

/* cexp and its relatives */
static RCC_Decl *RCC_xcplxfn(RCC_State *S, const char *y) {
    static const char names[] = " cabs carg creal cimag conj cproj cexp clog cpow csqrt csin ccos ctan csinh ccosh ctanh casin cacos catan casinh cacosh catanh ";
    size_t n = strlen(y);
    int k = RCC_DOUBLE;
    RCC_Field f[2];
    RCC_Type *t, *z;
    RCC_Decl *d;
    if (*y != 'c' || n > 8) return NULL;
    if (!strstr(names, RCC_fmt(S, " %s ", y))) {
        k = y[n - 1] == 'f' ? RCC_FLOAT : y[n - 1] == 'l' ? RCC_LDOUBLE : 0;
        if (!k || !strstr(names, RCC_fmt(S, " %.*s ", (int)n - 1, y))) return NULL;
    }
    t = &S->types[k];
    z = RCC_xcomplex(S, t);
    memset(f, 0, sizeof f);
    f[0].ty = f[1].ty = z;
    f[0].bitw = f[1].bitw = -1;
    if (!strncmp(y, "cpow", 4)) f[0].next = &f[1];
    d = RCC_xnewdecl(S, RCC_D_FUNC, RCC_intern(S, y), RCC_xfunc(S, !strncmp(y, "cabs", 4) || !strncmp(y, "carg", 4) || !strncmp(y, "creal", 5) || !strncmp(y, "cimag", 5) ? t : z, f, 0, 0, 1));
    d->sc = S->x->abi;
    d->linkc = 1;
    return d;
}

/* A C library function that is only known by its __builtin name. */
static RCC_Decl *RCC_xclib(RCC_State *S, RCC_Sym *y) {
    RCC_Field f[4];
    RCC_Type *ret = NULL;
    const char *s;
    int j, fl;
    RCC_Decl *d;
    if ((s = RCC_libsig(y->name, &fl)) != NULL) {
        memset(f, 0, sizeof f);
        for (j = 0; s[j] && s[j] != '.'; j++) {
            RCC_Type *p = RCC_sigtype(S, s[j], fl);
            if (!j) { ret = p == S->t_voidp && !strncmp(y->name, "str", 3) ? RCC_xptr(S, &S->types[RCC_CHAR]) : p; continue; }
            if (p == S->t_voidp) p = RCC_xptr(S, RCC_xqual(S, RCC_VOID_T(S), RCC_CONST)); /* takes any pointer */
            f[j - 1].ty = p;
            f[j - 1].bitw = -1;
            if (j > 1) f[j - 2].next = &f[j - 1];
        }
        d = RCC_xnewdecl(S, RCC_D_FUNC, y, RCC_xfunc(S, ret, j > 1 ? f : NULL, s[j] == '.', 0, 1));
        d->sc = S->x->abi;
        d->linkc = 1;
        return d;
    }
    return NULL;
}

/* __func__ and its relatives */
static const char *RCC_xfname(RCC_State *S, const RCC_Decl *d) {
    if (!d || !d->name) return "";
    if (d->sp == RCC_SP_CONV) return RCC_fmt(S, "operator %s", RCC_xtystr(S, d->ty->base));
    if (d->sp == RCC_SP_CTOR || d->sp == RCC_SP_DTOR) return RCC_fmt(S, "%s%s", d->sp == RCC_SP_DTOR ? "~" : "", d->sc->cls->d->name ? d->sc->cls->d->name->name : "");
    return d->name->name;
}

/* The declaration of d in the style of g++: "void f(T) [with T = int]". */
static const char *RCC_xpretty(RCC_State *S, RCC_Decl *d) {
    RCC_Buf b = {0};
    const RCC_Decl *pat = d->from ? d->from->d : d;
    const RCC_Type *t = pat->ty;
    const RCC_Field *p;
    const RCC_Scp *s;
    char *r;
    int i, n = 0;
    if (d->sc && d->sc->kind == RCC_S_CLASS && d->sc->cls->lambda) t = d->ty;
    if (d->sc && d->sc->kind == RCC_S_CLASS && d->sc->cls->lambda && d->name == S->x->y_call) { /* f()::<lambda(int)> */
        const char *in = d->sc->cls->d->sc && d->sc->cls->d->sc->infn ? RCC_xpretty(S, d->sc->cls->d->sc->infn) : "";
        const char *e = strstr(in, " [with "), *q;
        size_t len = e ? (size_t)(e - in) : strlen(in);
        S->x->pretty = d->from ? d->from : (RCC_Tmpl *)(void *)S->x;
        for (q = in + len; q > in && q[-1] != ')'; q--) {} /* without the type */
        for (i = 0; q > in && (q[-1] != ' ' || i); q--) i += (q[-1] == ')' || q[-1] == '>') - (q[-1] == '(' || q[-1] == '<');
        RCC_puts(S, &b, RCC_strn(S, q, len - (size_t)(q - in)));
        RCC_puts(S, &b, len ? "::<lambda(" : "<lambda(");
        for (p = t->params; p; p = p->next) { RCC_xtyname(S, &b, p->ty); if (p->next || t->variadic) RCC_puts(S, &b, ", "); }
        RCC_puts(S, &b, t->variadic ? "...)>" : ")>");
        if (!(t->fq & RCC_CONST)) RCC_puts(S, &b, " mutable");
        if (d->from) {
            RCC_puts(S, &b, " [with ");
            for (i = 0; i < d->ntargs; i++) { RCC_puts(S, &b, i ? "; " : ""); RCC_puts(S, &b, RCC_fmt(S, "auto:%d = ", i + 1)); RCC_xargnames(S, &b, &d->targs[i], 1, 1); }
            RCC_puts(S, &b, "]");
        }
        S->x->pretty = NULL;
        RCC_putz(S, &b, "");
        r = RCC_strn(S, b.p, b.n);
        free(b.p);
        return r;
    }
    if (d->cexpr) RCC_puts(S, &b, "constexpr ");
    if (d->stat) RCC_puts(S, &b, "static ");
    S->x->pretty = d->from ? d->from : (RCC_Tmpl *)(void *)S->x; /* any other value: no function parameters */
    if (d->sp != RCC_SP_CTOR && d->sp != RCC_SP_DTOR && d->sp != RCC_SP_CONV) { RCC_xtyname(S, &b, t->base); RCC_puts(S, &b, " "); }
    RCC_xdeclname(S, &b, d);
    RCC_puts(S, &b, "(");
    for (p = t->params; p; p = p->next) { RCC_xtyname(S, &b, p->ty); if (p->next || t->variadic) RCC_puts(S, &b, ", "); }
    RCC_puts(S, &b, t->variadic ? "...)" : ")");
    if (t->fq & RCC_CONST) RCC_puts(S, &b, " const");
    S->x->pretty = NULL;
    for (s = d->sc; d; s = s->up) { /* the arguments of the function, then those of the classes around it */
        const RCC_Tmpl *tm = d->from;
        const RCC_Targ *a = d->targs;
        int na = d->ntargs;
        if (tm && tm->kind == RCC_TM_CLASS && d->ns) {}
        for (i = 0; tm && i < tm->np && i < na; i++) {
            RCC_puts(S, &b, n++ ? "; " : " [with ");
            if (tm->p[i].k == RCC_A_VAL && tm->p[i].ty && !tm->p[i].ty->dep) { RCC_xtyname(S, &b, tm->p[i].ty); RCC_puts(S, &b, " "); }
            RCC_puts(S, &b, tm->p[i].name ? tm->p[i].name->name : RCC_fmt(S, "<template-parameter-1-%d>", i + 1));
            RCC_puts(S, &b, " = ");
            if (a[i].k == RCC_A_PACK) RCC_puts(S, &b, "{");
            RCC_xargnames(S, &b, &a[i], 1, 1);
            if (a[i].k == RCC_A_PACK) RCC_puts(S, &b, "}");
        }
        while (s && s->kind != RCC_S_CLASS) s = s->up;
        if (!s) break;
        d = s->cls->d;
    }
    if (n) RCC_puts(S, &b, "]");
    RCC_putz(S, &b, "");
    r = RCC_strn(S, b.p, b.n);
    free(b.p);
    return r;
}

static RCC_Node *RCC_xfnlit(RCC_State *S, int pretty) {
    RCC_Decl *d = S->x->c.infn;
    const char *s = pretty && d ? RCC_xpretty(S, d) : RCC_xfname(S, d);
    int64_t len = (int64_t)strlen(s) + 1;
    RCC_Type *t = RCC_xqual(S, &S->types[RCC_CHAR], RCC_CONST);
    RCC_Node *n = RCC_strnode(S, s, &S->types[RCC_CHAR], len);
    n->ty = n->u.d->ty = RCC_xarray(S, t, len, NULL);
    return n;
}

static RCC_Type *RCC_xtypespec(RCC_State *S) { return RCC_xdeclspec(S, NULL); }

static RCC_Type *RCC_xalignty(RCC_State *S) { /* std::align_val_t */
    RCC_Look l;
    if (!S->x->std || !RCC_xlookin(S, S->x->std, RCC_intern(S, "align_val_t"), &l) || !l.tag) return S->t_size;
    return l.tag->ty;
}
