/* Reflection (C++26). A value of type std::meta::info is the number of an
   entry in a table; equal reflections have the same number. <meta> itself is
   C++ text, see meta.c: it calls __rxx_meta(), which only the evaluator of
   constants knows. */

enum { RCC_RF_NULL, RCC_RF_TYPE, RCC_RF_NS, RCC_RF_DECL, RCC_RF_VALUE, RCC_RF_OBJ, RCC_RF_BASE, RCC_RF_PARM, RCC_RF_SPEC, RCC_RF_NOTE };
struct RCC_Refl {
    uint8_t k, tk;      /* RCC_RF_*; the kind of a value: RCC_A_VAL or RCC_A_ADDR */
    int i, chain;       /* number of the base or parameter; alignment of a data member; token of an annotation */
    RCC_Type *ty;       /* the type, or that of the value; of a base: the derived class */
    RCC_Decl *d;        /* the declaration, also an alias of ty; the object that an address refers to */
    int64_t v;          /* value or offset; of a data member: its width + 1, and 1 << 40 for no_unique_address */
    RCC_Targ *args; int n; /* of an alias template; the annotations of a data member */
    RCC_Sym *y;
};
enum { RCC_RHASH = 1024 };
#define RCC_MFAIL INT64_MIN

static int RCC_xsamerefl(const RCC_Refl *a, const RCC_Refl *b) {
    int i;
    if (a->k != b->k || a->tk != b->tk || a->i != b->i || a->ty != b->ty || a->d != b->d || a->v != b->v || a->n != b->n || a->y != b->y) return 0;
    for (i = 0; i < a->n; i++) if (a->args[i].k != b->args[i].k || a->args[i].ty != b->args[i].ty || a->args[i].v != b->args[i].v || a->args[i].d != b->args[i].d || a->args[i].pack != b->args[i].pack) return 0;
    return 1;
}

static int64_t RCC_xmkrefl(RCC_State *S, const RCC_Refl *r) {
    struct RCC_XState *x = S->x;
    uint32_t h = (uint32_t)((uintptr_t)r->ty >> 4) * 31 + (uint32_t)((uintptr_t)r->d >> 4) * 17 + (uint32_t)r->v * 7 + (uint32_t)r->i * 3 + r->k;
    int *p, i;
    if (r->k == RCC_RF_NULL) return 0;
    if (!x->rhash) { x->rhash = RCC_alloc(S, &S->perm, RCC_RHASH * sizeof *x->rhash); RCC_GROW(S, x->refl, x->nrefl, x->crefl); memset(x->refl, 0, sizeof *x->refl); x->nrefl = 1; }
    p = &x->rhash[(h ^ h >> 10) % RCC_RHASH];
    for (i = *p; i; i = x->refl[i].chain) if (RCC_xsamerefl(&x->refl[i], r)) return i;
    RCC_GROW(S, x->refl, x->nrefl, x->crefl);
    x->refl[x->nrefl] = *r;
    x->refl[x->nrefl].chain = *p;
    return *p = x->nrefl++;
}

static RCC_Refl RCC_xrefl(RCC_State *S, int64_t v) {
    static const RCC_Refl none = {0};
    return v > 0 && v < S->x->nrefl ? S->x->refl[v] : none;
}

static int64_t RCC_xrtype(RCC_State *S, RCC_Type *t) { RCC_Refl r = {0}; r.k = RCC_RF_TYPE; r.ty = t; return RCC_xmkrefl(S, &r); }
static int64_t RCC_xrdecl(RCC_State *S, RCC_Decl *d) {
    RCC_Refl r = {0};
    if (!d) return 0;
    if (d->kind == RCC_D_NS) { r.k = RCC_RF_NS; r.d = d->ns->d ? d : S->x->glob->d; }
    else if (d->kind == RCC_D_TYPEDEF) { r.k = RCC_RF_TYPE; r.ty = d->ty; if (d->ty->td != d && !d->implicit && !d->tmplt) r.d = d; }
    else { r.k = RCC_RF_DECL; r.d = d; }
    return RCC_xmkrefl(S, &r);
}
static int64_t RCC_xrconst(RCC_State *S, const RCC_Targ *g) {
    RCC_Refl r = {0};
    r.k = RCC_RF_VALUE;
    r.tk = g->k;
    r.ty = g->ty;
    r.d = g->d;
    r.v = g->v;
    if (g->k == RCC_A_ADDR && RCC_xobjarg(g->ty)) { r.k = RCC_RF_OBJ; r.tk = 0; r.ty = RCC_xqual(S, g->ty, RCC_CONST); r.v = 0; }
    return RCC_xmkrefl(S, &r);
}
static int64_t RCC_xrscope(RCC_State *S, const RCC_Scp *s) {
    while (s && s->kind == RCC_S_TPARM) s = s->up;
    if (!s || s == S->x->glob) return RCC_xrdecl(S, S->x->glob->d);
    return s->cls ? RCC_xrtype(S, s->cls->ty) : RCC_xrdecl(S, s->d);
}

/* The function f, or else the scope s, that the parser is in. */
static int64_t RCC_xrhere(RCC_State *S, RCC_Decl *f, const RCC_Scp *s) {
    while (f && f->sc && f->sc->cls && f->sc->cls->evalblk) { s = f->sc->cls->d->sc; f = s->infn; } /* consteval { } does not count */
    if (f && f->inherit) return RCC_xrscope(S, f->sc); /* a default member initializer that an inherited constructor uses */
    return f ? RCC_xrdecl(S, f) : RCC_xrscope(S, s);
}

/* The declaration behind the member f of c. */
static RCC_Decl *RCC_xrfield(RCC_State *S, RCC_Cls *c, RCC_Field *f) {
    RCC_Name *n = f->name ? RCC_xentry(S, c->sc, f->name, 0) : NULL;
    RCC_Decl *d;
    int i;
    if (n && n->d && n->d->fld == f) return n->d;
    for (i = 1; i < S->x->nrefl; i++) if (S->x->refl[i].k == RCC_RF_DECL && S->x->refl[i].d->kind == RCC_D_FIELD && S->x->refl[i].d->fld == f) return S->x->refl[i].d;
    d = RCC_newdecl(S, RCC_D_FIELD, f->name, f->ty);
    d->sc = c->sc;
    d->fld = f;
    d->acc = f->acc;
    d->loc = f->loc;
    return d;
}

/* What the name id stands for. */
static int64_t RCC_xridref(RCC_State *S, RCC_Id *id, uint32_t loc) {
    RCC_Decl *d = id->l.d ? id->l.d : id->l.tag;
    RCC_Refl r = {0};
    if (id->l.fn && (!d || id->hasargs)) {
        if (id->hasargs) {
            d = RCC_xaddrofovl(S, RCC_xovlnode(S, id, NULL), NULL);
            if (!d) RCC_error(S, loc, "cannot tell which function '%s' is meant", id->y->name);
        } else {
            d = id->l.fn->d;
            if (id->l.fn->next) RCC_error(S, loc, "'%s' names more than one function", id->y->name);
        }
        return RCC_xrdecl(S, d);
    }
    if (d && d->kind == RCC_D_TMPL && id->hasargs && id->ty) { /* an alias template with arguments */
        r.k = RCC_RF_TYPE;
        r.ty = id->ty;
        if (d->tm->kind == RCC_TM_ALIAS) {
            r.d = d;
            r.args = RCC_xdupargs(S, id->args, id->nargs);
            r.n = id->nargs;
        }
        return RCC_xmkrefl(S, &r);
    }
    if (d && d->kind == RCC_D_BIND && d->implicit) { d->prim->bind = d; return RCC_xrdecl(S, d->prim); } /* in an anonymous union that is a variable */
    if (d && d->kind != RCC_D_TYPEDEF) {
        if (d->kind == RCC_D_VAL) {
            if (!d->building && id->splice) return id->splice;
            RCC_error(S, loc, "'^^' of a constant");
        }
        if (d->kind == RCC_D_VAR) RCC_xneedvar(S, d);
        if (d->kind == RCC_D_LOCAL || d->kind == RCC_D_BIND || d->lc) { /* remember the function */
            int i = 0;
            while (i < S->x->nagain && (S->x->again[i].d != d || S->x->again[i].loc)) i++;
            if (i == S->x->nagain && S->x->c.infn) { RCC_xagain(S, d, 0, NULL); S->x->again[i].in = RCC_xrhere(S, S->x->c.infn, S->x->c.sc); }
        }
        return RCC_xrdecl(S, d);
    }
    if (d && d->ty == id->ty) return RCC_xrdecl(S, d);
    if (id->ty) return RCC_xrtype(S, id->ty);
    RCC_error(S, loc, "'%s' is not declared", id->y ? id->y->name : "");
    return 0;
}

static RCC_Node *RCC_xdepinfo(RCC_State *S) { RCC_Node *n = RCC_xdepnode(S); n->ty = S->x->t_info; return n; }

/* ^^x; the current token is the first '^' */
static RCC_Node *RCC_xreflect(RCC_State *S) {
    uint32_t loc = S->tok.loc;
    RCC_Tok *p;
    RCC_Id id;
    RCC_Type *t;
    int64_t v;
    int k, un = S->x->c.uneval;
    RCC_XSINCE(loc, 2026, "reflection");
    RCC_next(S);
    RCC_next(S);
    p = RCC_POS(S);
    k = S->tok.k;
    if (k == RCC_T_SCOPE && RCC_LA(S, 1) != RCC_T_ID && RCC_LA(S, 1) != RCC_K_operator && RCC_LA(S, 1) != RCC_K_template) { RCC_next(S); return RCC_num(S, S->x->t_info, RCC_xrdecl(S, S->x->glob->d)); }
    S->x->c.uneval = 1;
    if (k == RCC_K_typename) RCC_next(S);
    if (k != RCC_K_decltype && RCC_xid(S, &id, RCC_ID_REFL | (k == RCC_K_typename ? RCC_ID_TYPENAME : 0), NULL, NULL)) {
        int a = S->tok.k;
        S->x->c.uneval = (uint8_t)un;
        if (id.l.d && id.l.d->kind == RCC_D_PACK) id.dep = 1;
        if (id.dep) return RCC_xdepinfo(S);
        if (!(id.ty && (a == '*' || a == '&' || a == RCC_T_LAND || a == '(' || a == RCC_K_const || a == RCC_K_volatile || (a == '[' && RCC_LA(S, 1) != '[')))) {
            if ((id.ty && id.ty->dep && !(id.l.d && id.l.d->kind == RCC_D_TMPL && !id.hasargs)) || (id.l.d && (id.l.d->building || (id.l.d->ty && id.l.d->ty->dep && id.l.d->kind != RCC_D_TMPL && !(id.l.d->kind == RCC_D_FUNC && id.l.d->tm)))) || RCC_xdepargs(id.args, id.nargs)) return RCC_xdepinfo(S);
            v = id.sp == RCC_SP_DTOR && id.sc && id.sc->cls ? RCC_xrdecl(S, RCC_xdtorof(S, id.sc->cls->ty)) : RCC_xridref(S, &id, loc);
            return RCC_num(S, S->x->t_info, v);
        }
        S->x->c.uneval = 1;
        RCC_xseek(S, p);
    }
    t = RCC_xtypeid(S);
    S->x->c.uneval = (uint8_t)un;
    if (t->dep) return RCC_xdepinfo(S);
    if (RCC_xhasauto(t)) RCC_error(S, loc, "'^^' of a type with 'auto'");
    return RCC_num(S, S->x->t_info, RCC_xrtype(S, t));
}

/* Is there a splice from RCC_xinfotoks at p? */
static int RCC_xmadespl(const RCC_Tok *p) { return p->k == '[' && p[1].k == ':' && p[2].k == RCC_T_NUM && p[3].k == ':'; }

/* [: r :], up to the ']'. Returns the reflection, or -1 if it depends on a template parameter. */
static int64_t RCC_xsplice(RCC_State *S) {
    RCC_Targ g;
    RCC_Node *n;
    uint32_t loc = S->tok.loc;
    RCC_Tok *e = RCC_POS(S) + S->tok.len;
    int gt = S->x->c.nogt, made = (RCC_POS(S) < S->x->toks || RCC_POS(S) > S->x->toks + S->x->ntoks) && RCC_xmadespl(RCC_POS(S));
    RCC_next(S);
    RCC_next(S);
    if (made) { g.v = atoi(S->tok.u.s); RCC_xseek(S, e + 1); return g.v; } /* from RCC_xinfotoks */
    RCC_XSINCE(loc, 2026, "a splice");
    S->x->c.nogt = 0;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xassigncond(S);
    if (RCC_xisdep(n)) g.v = -1;
    else {
        if (n->ty->uq != S->x->t_info && !RCC_xisclass(n->ty)) RCC_error(S, loc, "a splice needs a 'std::meta::info', not a '%s'", RCC_xtystr(S, n->ty));
        if (!RCC_xconstant(S, n, S->x->t_info, &g)) RCC_error(S, loc, "a splice needs a constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        if (!g.v) RCC_error(S, loc, "a splice of a null reflection");
    }
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ':');
    RCC_expect(S, ']');
    return g.v;
}

/* Looks up what the reflection v stands for, as if id were its name. */
static void RCC_xspliced(RCC_State *S, RCC_Id *id, int64_t v) {
    RCC_Refl r = RCC_xrefl(S, v);
    RCC_Decl *d = r.d;
    memset(&id->l, 0, sizeof id->l);
    id->y = d && d->name ? d->name : r.y ? r.y : RCC_intern(S, "[: :]");
    id->splice = v;
    id->qual = 1;
    switch (r.k) {
    case RCC_RF_TYPE: id->ty = r.ty; id->l.d = r.d && !r.n ? r.d : NULL; return;
    case RCC_RF_BASE: id->ty = RCC_xclsof(r.ty)->base[r.i].ty; return;
    case RCC_RF_NS: id->l.d = d; return;
    case RCC_RF_PARM: RCC_error(S, id->loc, "a function parameter cannot be spliced"); return;
    case RCC_RF_SPEC: RCC_error(S, id->loc, "the description of a data member cannot be spliced"); return;
    case RCC_RF_VALUE: case RCC_RF_NOTE: case RCC_RF_OBJ: {
        RCC_Targ g;
        memset(&g, 0, sizeof g);
        g.k = r.tk ? r.tk : RCC_A_ADDR;
        g.ty = r.k == RCC_RF_OBJ && !(RCC_xobjarg(r.ty) && d->ty->uq == r.ty->uq && !r.v && d->sc == S->x->abi) ? RCC_xref(S, r.ty, 1) : r.k == RCC_RF_OBJ ? r.ty->uq : r.ty;
        g.d = d;
        g.v = r.v;
        id->l.d = RCC_xbindarg(S, S->x->glob, id->y, &g);
        return;
    }
    }
    if (d->kind == RCC_D_FIELD && d->bind) { id->l.d = d->bind; return; }
    id->sc = d->sc;
    if (d->sc && d->sc->cls) { id->l.cls = d->sc->cls; id->q = d->sc->cls->ty; }
    if (RCC_xisfn(d) || (d->kind == RCC_D_FUNC)) {
        id->l.fn = RCC_alloc(S, &S->tmp, sizeof *id->l.fn);
        id->l.fn->d = d;
    } else id->l.d = d;
}

/* The tokens for a list of things: "[: 5 :]". */
static const char *RCC_xinfotoks(RCC_State *S, int64_t v) { return RCC_fmt(S, "[ : %d : ]", (int)v); }

/* ---- what <meta> asks for ---- */

static int64_t RCC_xmfail(RCC_State *S, const char *why) { S->x->mwhy = why; return RCC_MFAIL; }

static int64_t RCC_xmstr(RCC_State *S, const char *s) {
    RCC_Node *n = RCC_strnode(S, s, &S->types[RCC_CHAR], (int64_t)strlen(s) + 1);
    return RCC_xsymadr(S, RCC_link(S, n->u.d), 0);
}

static void RCC_xmitem(RCC_State *S, int64_t v) {
    struct RCC_XState *x = S->x;
    RCC_GROW(S, x->mlist, x->nmlist, x->cmlist);
    x->mlist[x->nmlist].pos = 0;
    x->mlist[x->nmlist++].v = v;
}

/* Adds the members of scope s, in the order of their declarations. */
static int RCC_xbypos(const void *a, const void *b) {
    const struct RCC_MItem *p = a, *q = b;
    return p->pos != q->pos ? (p->pos < q->pos ? -1 : 1) : p->v < q->v ? -1 : p->v > q->v;
}
static void RCC_xmmember(RCC_State *S, const RCC_Scp *s, RCC_Decl *d, uint32_t loc) {
    int i;
    int64_t v;
    if (d && d->kind == RCC_D_ENUM && !s->cls && d->ty->td && !d->ty->td->name && d->ty->td->sc == s) { d = d->ty->td; loc = d->loc; } /* enum { A }; */
    if (!d || d->sc != s || d->kind == RCC_D_ENUM || d->kind == RCC_D_BIND || d->isfriend || d->friendof || d->alt || (d->kind == RCC_D_TYPEDEF && d->implicit) || (d->name && d->kind != RCC_D_FIELD && (strpbrk(d->name->name, "#{ ") || (strchr(d->name->name, '.') && strncmp(d->name->name, "union.", 6) && strncmp(d->name->name, "_ZB.", 4))) && !d->sp && strncmp(d->name->name, "operator", 8))) return;
    if (d->kind == RCC_D_TYPEDEF && (RCC_xclsof(d->ty) || d->ty->isenum) && d->ty->td && d->ty->td != d && d->ty->td->sc == s && RCC_xentry(S, d->ty->td->sc, d->name, 0)->tag != d->ty->td && d->ty->td->loc < d->loc && d->ty->td->name == d->name) { /* typedef struct { } S; */
        RCC_xmitem(S, RCC_xrtype(S, d->ty->uq));
        S->x->mlist[S->x->nmlist - 1].pos = d->ty->td->loc;
    }
    if (d->kind == RCC_D_VAR && d->name && !strncmp(d->name->name, "union.", 6)) { RCC_xmitem(S, RCC_xrtype(S, d->ty->uq)); S->x->mlist[S->x->nmlist - 1].pos = loc - 1; }
    if (d->kind == RCC_D_FUNC && (d->inherit || (d->from && !d->from->memberof) || (d->autoret && !d->defined && !d->btok))) return;
    v = RCC_xrdecl(S, d);
    for (i = 0; i < S->x->nagain; i++) if (S->x->again[i].d == d && S->x->again[i].loc < loc) loc = S->x->again[i].loc; /* the first declaration counts */
    for (i = 0; i < S->x->nmlist; i++) if (S->x->mlist[i].v == v) return;
    RCC_xmitem(S, v);
    S->x->mlist[S->x->nmlist - 1].pos = (d->implicit ? (uint64_t)1 << 32 | (uint64_t)(d->sp == RCC_SP_DTOR ? 5 : d->ck == 9 ? 0 : d->ck == 10 || d->ck == 11 ? (d->ck - 10) * 2 + 1 + (d->sp != RCC_SP_CTOR) : 6) : loc);
}
static void RCC_xmscope(RCC_State *S, RCC_Scp *s) {
    struct RCC_XState *x = S->x;
    int i, first = x->nmlist;
    RCC_Field *f;
    const RCC_Fl *l;
    if (s->cls) {
        RCC_xdeclimplicit(S, s->cls);
        for (f = s->cls->ty->rec->fields; f; f = f->next) if (!f->isbase) {
            RCC_Decl *d = RCC_xrfield(S, s->cls, f);
            if (!f->name && RCC_xclsof(f->ty) && !RCC_xclsof(f->ty)->d->name) { RCC_xmitem(S, RCC_xrtype(S, f->ty->uq)); x->mlist[x->nmlist - 1].pos = f->loc - 1; } /* an anonymous union */
            RCC_xmitem(S, RCC_xrdecl(S, d));
            x->mlist[x->nmlist - 1].pos = f->loc;
        }
    }
    for (i = 0; i < x->mnames; i++) {
        const RCC_Name *n;
        for (n = x->names[i]; n; n = n->next) {
            if (n->sc != s) continue;
            RCC_xmmember(S, s, n->d, n->d ? n->d->loc : 0);
            if (n->tag != n->d) RCC_xmmember(S, s, n->tag, n->tag ? n->tag->loc : 0);
            for (l = n->fn; l; l = l->next) RCC_xmmember(S, s, l->d, l->pos ? l->pos->loc : l->d->loc);
        }
    }
    if (x->nmlist > first + 1) qsort(x->mlist + first, (size_t)(x->nmlist - first), sizeof *x->mlist, RCC_xbypos);
}

/* Finds out the return type of d, if its body can tell. */
static void RCC_xmdeduce(RCC_State *S, RCC_Decl *d) {
    if (d->kind == RCC_D_FUNC && d->autoret && !d->tm && (d->btok || d->from) && !d->building) RCC_xneedret(S, d);
}

static RCC_Type *RCC_xmtype(RCC_State *S, const RCC_Refl *r) { /* type_of */
    int i;
    const RCC_Field *p;
    switch (r->k) {
    case RCC_RF_NOTE: return RCC_xisclass(r->ty) ? RCC_xqual(S, r->ty, RCC_CONST) : r->ty;
    case RCC_RF_VALUE: case RCC_RF_OBJ: case RCC_RF_SPEC: return r->ty;
    case RCC_RF_BASE: return RCC_xclsof(r->ty)->base[r->i].ty;
    case RCC_RF_PARM: for (p = r->d->ty->params, i = 0; p && i < r->i; p = p->next) i++; return p ? p->ty : NULL;
    case RCC_RF_DECL:
        if (r->d->tm || r->d->kind == RCC_D_TMPL || r->d->sp == RCC_SP_CTOR || r->d->sp == RCC_SP_DTOR) return NULL;
        if (r->d->kind == RCC_D_BIND) return NULL;
        RCC_xmdeduce(S, r->d);
        if (r->d->kind == RCC_D_VAR && r->d->ty && RCC_xhasauto(r->d->ty)) RCC_xneedvar(S, r->d);
        return r->d->kind == RCC_D_FIELD ? r->d->fld->ty : r->d->ty && RCC_xhasauto(r->d->ty) ? NULL : r->d->ty;
    }
    return NULL;
}

static RCC_Cls *RCC_xmcls(const RCC_Refl *r) { return r->k == RCC_RF_TYPE ? RCC_xclsof(r->ty->uq) : NULL; }
static RCC_Tmpl *RCC_xmtmpl(const RCC_Refl *r) { return r->k == RCC_RF_DECL && r->d->tm && (r->d->kind == RCC_D_TMPL || r->d->kind == RCC_D_FUNC) ? r->d->tm : NULL; }

/* The parameter that r stands for, in the list f of a declaration. */
static const RCC_Field *RCC_xmparm(RCC_State *S, const RCC_Refl *r, const RCC_Field *f) {
    int i = 0;
    if (f && f->d && f->d->name == S->x->y_this && r->d->meth) f = f->next;
    for (; f && i < r->i; f = f->next) i++;
    return f;
}

/* The name of r, or NULL. */
/* Is loc before the place that is being compiled? Bodies are compiled after the
   declarations that follow them, and must not see those. */
static int RCC_xmbefore(RCC_State *S, uint32_t loc) { return (S->x->c.infn && S->x->c.infn->from) || loc <= S->tok.loc; }

static const char *RCC_xmname(RCC_State *S, const RCC_Refl *r) {
    const RCC_Decl *d = r->d;
    const char *s;
    int i;
    if (r->k == RCC_RF_SPEC) return r->y ? r->y->name : NULL;
    if (r->k == RCC_RF_BASE) { RCC_Refl b = {0}; b.k = RCC_RF_TYPE; b.ty = RCC_xclsof(r->ty)->base[r->i].ty; return RCC_xmname(S, &b); }
    if (r->k == RCC_RF_PARM) { /* the declarations so far must agree about it */
        const RCC_Field *p = RCC_xmparm(S, r, d->parms), *q;
        RCC_Sym *y = NULL;
        int any = 0;
        for (i = 0; i < S->x->nagain; i++) if (S->x->again[i].d == d && (q = RCC_xmparm(S, r, S->x->again[i].parms)) != NULL) {
            any = 1;
            if (!q->name || !RCC_xmbefore(S, q->loc)) continue;
            if (y && y != q->name) return NULL;
            y = q->name;
        }
        if (!any && p) y = p->name;
        return y ? y->name : NULL;
    }
    if (r->k == RCC_RF_TYPE && !d) { if (r->ty != r->ty->uq || r->ty->ref || (!r->ty->isenum && !RCC_xclsof(r->ty))) return NULL; d = r->ty->td; if (d && (d->from || (RCC_xclsof(r->ty) && RCC_xclsof(r->ty)->lambda))) return NULL; }
    if (r->k == RCC_RF_TYPE && r->n) return NULL;
    if ((r->k != RCC_RF_TYPE && r->k != RCC_RF_NS && r->k != RCC_RF_DECL) || !d || !d->name || d->sc == S->x->abi || (d->sp && d->sp < RCC_SP_COPYASG)) return NULL;
    if (d->from && d->kind != RCC_D_TYPEDEF) return NULL;
    s = d->name->name;
    if (!strncmp(s, "operator\"\"", 10)) { for (s += 10; *s == ' '; s++) {} return s; }
    return ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || *s == '_' || *s & 128) && !(!strncmp(s, "operator", 8) && s[8] && strchr("\"+-*/%^&|~!=<>,[( ", s[8])) && !strpbrk(s, ".#{") ? s : NULL;
}

/* Has d the C language linkage, as main() has? */
static int RCC_xmlinkc(RCC_State *S, const RCC_Decl *d) { return d->linkc || (d->kind == RCC_D_FUNC && d->sc == S->x->glob && !strcmp(d->name->name, "main")); }

/* The anonymous union or class in c that has the member f, or c itself. */
static RCC_Cls *RCC_xowner(RCC_Cls *c, const RCC_Field *f) {
    const RCC_Field *g;
    for (g = c->ty->rec->fields; g; g = g->next) {
        RCC_Cls *u = !g->name && !g->isbase ? RCC_xclsof(g->ty) : NULL;
        if (g == f || (u && !u->d->name && (u = RCC_xowner(u, f)) != NULL)) return g == f ? c : u;
    }
    return NULL;
}

static int64_t RCC_xmparent(RCC_State *S, const RCC_Refl *r) {
    const RCC_Decl *d = r->d;
    int i;
    if (r->k == RCC_RF_TYPE && !d) d = r->ty == r->ty->uq || r->ty->isenum || RCC_xclsof(r->ty) ? r->ty->uq->td : NULL;
    if (r->k == RCC_RF_BASE) return RCC_xrtype(S, r->ty->uq);
    if (r->k == RCC_RF_PARM) return RCC_xrdecl(S, r->d);
    if ((r->k != RCC_RF_TYPE && r->k != RCC_RF_NS && r->k != RCC_RF_DECL) || !d || d == S->x->glob->d) return RCC_xmfail(S, "it has no parent");
    if (d->kind == RCC_D_ENUM) return RCC_xrtype(S, d->alt ? d->alt->ty : d->ty);
    if (d->kind == RCC_D_FIELD && d->sc->cls) { RCC_Cls *c = RCC_xowner(d->sc->cls, d->fld); if (c) return RCC_xrtype(S, c->ty); }
    if (d->kind == RCC_D_FUNC && !d->meth && RCC_xmlinkc(S, d)) return RCC_xmfail(S, "it has C language linkage");
    for (i = 0; i < S->x->nagain; i++) if (S->x->again[i].d == d && !S->x->again[i].loc) return S->x->again[i].in;
    if (r->k == RCC_RF_NS && d->ns->d == d) return RCC_xrscope(S, d->ns->up);
    if (d->kind == RCC_D_TYPEDEF && d->ns && d->ns->infn && d->ns->lc) return RCC_xrdecl(S, d->ns->infn);
    if (d->ns && d->ns->cls && d->ns->cls->lambda && d->sc) return RCC_xrhere(S, d->sc->infn, d->sc);
    return RCC_xrscope(S, d->sc);
}

/* An expression for what r stands for, or NULL. */
static RCC_Node *RCC_xmnode(RCC_State *S, int64_t v) {
    RCC_Id id;
    RCC_Refl r = RCC_xrefl(S, v);
    memset(&id, 0, sizeof id);
    if (r.k != RCC_RF_DECL && r.k != RCC_RF_VALUE && r.k != RCC_RF_OBJ && r.k != RCC_RF_NOTE) return NULL;
    if (r.k == RCC_RF_DECL && (r.d->tm || r.d->kind == RCC_D_TMPL || r.d->sp == RCC_SP_CTOR || r.d->sp == RCC_SP_DTOR)) return NULL;
    if (r.k == RCC_RF_DECL && r.d->kind == RCC_D_FIELD) { RCC_Node *n = RCC_num(S, RCC_xmemptr(S, r.d->sc->cls->ty, r.d->fld->ty), r.d->fld->off); return r.d->fld->bitw >= 0 || r.d->fld->ty->ref ? NULL : n; }
    if (r.k == RCC_RF_DECL && r.d->kind == RCC_D_FUNC) return r.d->meth && !r.d->stat && !r.d->xobj ? RCC_xmfnode(S, r.d) : RCC_node(S, RCC_N_ADDR, RCC_xptr(S, r.d->ty), RCC_xvarnode(S, r.d, r.d->loc), NULL);
    if (r.k == RCC_RF_DECL && r.d->kind == RCC_D_LOCAL && r.d->cbuf && !r.d->ty->ref) return RCC_xconstnode(S, r.d);
    RCC_xspliced(S, &id, v);
    return RCC_xuse(S, id.l.d, S->tok.loc);
}

/* Evaluates n to the bytes of a t; returns NULL if it is not constant. */
static char *RCC_xmbytes(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_CRel *rel;
    char *b;
    int ok;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    ok = RCC_xconstbytes(S, n, t, &b, &rel);
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    return ok ? b : NULL;
}

static int RCC_xalike(RCC_State *S, RCC_Type *a, RCC_Type *b) { /* may a value of type a be taken as a b? */
    (void)S;
    if (a->uq == b->uq) return 1;
    if (RCC_xisptr(a) && RCC_xisptr(b)) return (a->base->kind == RCC_FUNC || b->base->kind == RCC_FUNC) ? a->base->kind == b->base->kind && RCC_xsamesig(a->base, b->base, 0) && a->base->base == b->base->base && a->base->scoped >= b->base->scoped : RCC_xqualconv(S, a->base, b->base) != 0;
    if (a->xk == RCC_XK_MEMPTR && b->xk == RCC_XK_MEMPTR && a->cls == b->cls) return RCC_xqualconv(S, a->base, b->base) || (a->base->kind == RCC_FUNC && b->base->kind == RCC_FUNC && RCC_xsamesig(a->base, b->base, 1) && a->base->base == b->base->base);
    return 0;
}

/* Copies the n bytes at p of a value being computed. */
static char *RCC_xmcopy(RCC_State *S, int64_t p, int64_t n) {
    char *b = RCC_alloc(S, &S->perm, (size_t)n + 8);
    if (n) memcpy(b, RCC_xcmem(S, p, n, 0), (size_t)n);
    return b;
}

/* Where the variable d of a function that is being evaluated is now, or 0. */
static int64_t RCC_xmlive(RCC_State *S, const RCC_Decl *d) {
    const RCC_CFrame *k;
    int i;
    if (d->kind != RCC_D_LOCAL || d->cbuf || !d->slot) return 0;
    for (i = 0; i < S->x->nagain; i++) if (S->x->again[i].d == d && !S->x->again[i].loc) {
        RCC_Refl in = RCC_xrefl(S, S->x->again[i].in);
        for (k = S->x->cframe; k; k = k->up) if (in.k == RCC_RF_DECL && k->f == in.d->cfn && d->slot < k->f->nslot) {
            int64_t p = RCC_xmkaddr(k->base + d->slot, 0);
            if (d->vla) memcpy(&p, RCC_xcmem(S, p, 8, 0), 8);
            return p;
        }
    }
    return 0;
}

static int64_t RCC_xmextract(RCC_State *S, int64_t v, RCC_Type *t, int64_t to) {
    RCC_Refl r = RCC_xrefl(S, v);
    int64_t at = r.k == RCC_RF_DECL ? RCC_xmlive(S, r.d) : 0;
    RCC_Node *n;
    char *b;
    if (at) { /* a local variable has the value of this moment */
        RCC_Type *o = r.d->ty->ref ? r.d->ty->base : r.d->ty;
        if (r.d->ty->ref) memcpy(&at, RCC_xcmem(S, at, 8, 0), 8);
        if (t->ref ? o->uq != t->base->uq || (RCC_xcv(o) & ~RCC_xcv(t->base) & 3) : o->uq != t->uq || (RCC_xisclass(o) && RCC_xclsof(o)->ntcopy)) return RCC_xmfail(S, "the type to extract does not fit");
        if (t->ref) memcpy(RCC_xcmem(S, to, 8, 1), &at, 8);
        else { b = RCC_xmcopy(S, at, RCC_sizeof(S, o)); memcpy(RCC_xcmem(S, to, RCC_sizeof(S, o), 1), b, (size_t)RCC_sizeof(S, o)); }
        return 0;
    }
    n = RCC_xmnode(S, v);
    if (!n) return RCC_xmfail(S, "there is no value to extract");
    if (t->ref) {
        if (!RCC_xvc(n) || n->ty->kind == RCC_FUNC || r.k == RCC_RF_VALUE || (r.k == RCC_RF_DECL && r.d->kind != RCC_D_VAR && r.d->kind != RCC_D_LOCAL && r.d->kind != RCC_D_BIND) || RCC_xuq(S, n->ty) != RCC_xuq(S, t->base) || RCC_xcv(n->ty) & ~RCC_xcv(t->base)) return RCC_xmfail(S, "the type to extract does not fit");
        n = RCC_xaddr(S, n, t = RCC_xptr(S, t->base));
    } else {
        if (n->ty->kind == RCC_ARRAY && RCC_xisptr(t)) {
            RCC_Val c[6] = {{0}};
            c[0].i = RCC_MO_constant; c[1].i = v;
            if (r.k == RCC_RF_DECL && r.d->kind == RCC_D_VAR && r.d->cexpr && (v = RCC_xmeta(S, c)) != RCC_MFAIL) n = RCC_xmnode(S, v);
            n = RCC_xrval(S, n);
        }
        if (r.k == RCC_RF_DECL && (r.d->kind == RCC_D_VAR || r.d->kind == RCC_D_LOCAL) && RCC_xisclass(n->ty) && RCC_xisclass(t) && n->ty->uq == t->uq) n = RCC_xconvert(S, n, t->uq, 0, "extract");
        else if (r.k == RCC_RF_DECL && r.d->ty->isenum && r.d->kind == RCC_D_ENUM && t->uq != r.d->ty) return RCC_xmfail(S, "the type to extract does not fit");
        else if (!RCC_xalike(S, n->ty, t)) {
            RCC_Type *p = RCC_xisptr(t) && RCC_xisclass(n->ty) && RCC_xclsof(n->ty)->lambda ? t : NULL;
            if (!p) return RCC_xmfail(S, "the type to extract does not fit");
        }
        n = RCC_xconvert(S, n, t->uq, 0, "extract");
    }
    b = RCC_xmbytes(S, n, t->uq);
    if (!b) return RCC_xmfail(S, "the value is not constant");
    memcpy(RCC_xcmem(S, to, RCC_sizeof(S, t), 1), b, (size_t)RCC_sizeof(S, t));
    return 0;
}

/* Runs f on tokens made from s, and catches errors. */
static int64_t RCC_xmtry(RCC_State *S, const char *s, uint32_t loc, int64_t (*f)(RCC_State *S, void *arg), void *arg) {
    RCC_Soft t;
    RCC_Cx k;
    volatile int64_t r = RCC_MFAIL;
    if (RCC_TRY(S, t)) {
        RCC_xenter(S, &k, S->x->glob, RCC_xmaketoks(S, s, NULL, loc));
        S->x->c.infn = NULL;
        S->x->c.noacc = 1;
        r = f(S, arg);
        RCC_xrestorecx(S, &k);
        RCC_xsoftout(S, &t, 0);
    } else { RCC_xsoftout(S, &t, 1); return RCC_xmfail(S, "the arguments do not fit the template"); }
    return r;
}

static int64_t RCC_xmsubst1(RCC_State *S, void *arg) {
    RCC_Targ g;
    RCC_Id id;
    RCC_Node *n;
    (void)arg;
    if (!RCC_xid(S, &id, RCC_ID_REFL, NULL, NULL)) return RCC_MFAIL;
    if (id.l.d && id.l.d->kind == RCC_D_VAL && !id.ty) { /* a concept */
        n = RCC_xuse(S, id.l.d, S->tok.loc);
        if (!RCC_xconstant(S, n, S->x->t_bool, &g)) return RCC_MFAIL;
        return RCC_xrconst(S, &g);
    }
    return RCC_xridref(S, &id, S->tok.loc);
}

static int64_t RCC_xmsubst(RCC_State *S, int64_t tm, int64_t p, int64_t n, int may) {
    RCC_Refl r = RCC_xrefl(S, tm);
    RCC_Buf b = {0};
    const char *s;
    int64_t i, v;
    RCC_Tmpl *t = RCC_xmtmpl(&r);
    if (!t || t->kind == RCC_TM_PARAM) return RCC_xmfail(S, "a template is needed");
    RCC_puts(S, &b, RCC_fmt(S, "%s <", RCC_xinfotoks(S, tm)));
    for (i = 0; i < n; i++) {
        RCC_Refl a;
        memcpy(&v, RCC_xcmem(S, p + i * 8, 8, 0), 8);
        a = RCC_xrefl(S, v);
        if (a.k == RCC_RF_NULL || a.k == RCC_RF_NS || a.k == RCC_RF_PARM || a.k == RCC_RF_BASE || a.k == RCC_RF_SPEC || a.k == RCC_RF_NOTE) { free(b.p); return RCC_xmfail(S, "this is no template argument"); }
        RCC_puts(S, &b, RCC_fmt(S, "%s %s", i ? " ," : "", RCC_xinfotoks(S, v)));
    }
    RCC_puts(S, &b, " > ;");
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n);
    free(b.p);
    v = RCC_xmtry(S, s, S->tok.loc, RCC_xmsubst1, NULL);
    return may && v == RCC_MFAIL ? -1 : v;
}

static int64_t RCC_xmexpr1(RCC_State *S, void *arg) {
    RCC_Targ g;
    RCC_Node *n;
    (void)arg;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xassign(S);
    if (!RCC_xconstant(S, n, NULL, &g)) g.k = 0;
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    return g.k ? RCC_xrconst(S, &g) : RCC_MFAIL;
}

static uint32_t RCC_xmloc(const RCC_Refl *r) {
    if (r->k == RCC_RF_NOTE) return (uint32_t)r->v; /* see RCC_xmnotes */
    if (r->k == RCC_RF_BASE) return RCC_xclsof(r->ty)->d->loc;
    if (r->k == RCC_RF_DECL && r->d->implicit && r->d->sc && r->d->sc->cls) return r->d->sp ? r->d->sc->cls->d->loc : 0;
    if (r->k == RCC_RF_TYPE && !r->d) return r->ty->uq->td ? r->ty->uq->td->loc : 0;
    return r->d && (r->k == RCC_RF_DECL || r->k == RCC_RF_TYPE || r->k == RCC_RF_NS || r->k == RCC_RF_PARM) ? r->d->loc : 0;
}

/* ---- annotations ---- */

/* The opening bracket for the closing one at p. */
static RCC_Tok *RCC_xopener(const RCC_Tok *first, RCC_Tok *p) {
    RCC_Tok *q = p - 1;
    int d = 0;
    for (; q >= first; q--) {
        if (q->k == ')' || q->k == ']' || q->k == '}') d++;
        else if (q->k == '(' || q->k == '[' || q->k == '{') { if (!d) return q; d--; }
    }
    return NULL;
}

/* Evaluates the annotations in the attributes from p on. */
static RCC_Tok *RCC_xmnotes(RCC_State *S, RCC_Tok *p, RCC_Scp *sc, const RCC_Refl *of) {
    RCC_Cx k;
    RCC_Targ who;
    memset(&who, 0, sizeof who);
    who.d = of->k == RCC_RF_TYPE ? of->ty->uq->td : of->d;
    if (who.d && !who.d->ntargs) { /* the same annotation, unless it belongs to different specializations */
        const RCC_Scp *s = who.d->sc;
        while (s && !(s->cls && s->cls->d->ntargs)) s = s->up;
        who.d = s ? s->cls->d : NULL;
    }
    for (; p->k == '[' && p[1].k == '['; p += p->len + 1) {
        RCC_xenter(S, &k, sc, p + 2);
        while (S->tok.k != ']') {
            RCC_Refl r = {0};
            RCC_Targ g;
            RCC_Tok *at = RCC_POS(S);
            if (RCC_accept(S, ',')) continue;
            if (S->tok.k != '=') { if (S->tok.k == '(') RCC_xskip(S); else RCC_next(S); continue; }
            RCC_next(S);
            RCC_xpushfn(S);
            RCC_xevalfn(S);
            if (!RCC_xconstant(S, RCC_xassigncond(S), NULL, &g)) g.k = 0;
            RCC_xdropfn(S);
            RCC_xpopfn(S);
            if (!g.k) continue;
            r.k = RCC_RF_NOTE;
            r.tk = g.k;
            r.ty = g.ty;
            r.d = g.d;
            r.v = g.v;
            r.i = (int)(at - S->x->toks);
            r.args = RCC_xdupargs(S, &who, r.n = 1);
            RCC_xmitem(S, RCC_xmkrefl(S, &r));
            RCC_accept(S, RCC_T_ELLIPSIS);
        }
        RCC_xrestorecx(S, &k);
    }
    return p;
}

/* Adds the annotations of r that are in its declaration at loc. */
static int64_t RCC_xmannots1(RCC_State *S, const RCC_Refl *r, uint32_t loc) {
    RCC_Tok *first = S->x->toks, *end = first + S->x->ntoks, *p, *q, *b;
    const RCC_Decl *d = r->d;
    RCC_Scp *sc;
    int i, type = 0;
    if (r->k == RCC_RF_TYPE && !d) { d = r->ty->uq->td; type = 1; }
    if (r->k == RCC_RF_BASE) { d = RCC_xclsof(r->ty)->d; }
    if (!d || !loc || r->k == RCC_RF_VALUE || r->k == RCC_RF_OBJ) return 0;
    if (d->kind == RCC_D_FIELD) for (i = 0; i < S->x->nmdefs; i++) if (S->x->mdefs[i].f == d->fld) { /* made by define_aggregate */
        const RCC_Refl *m = &S->x->refl[S->x->mdefs[i].spec];
        int j;
        for (j = 0; j < m->n; j++) RCC_xmitem(S, m->args[j].v);
        return 0;
    }
    sc = type && d->ns && d->ns->up ? d->ns->up : type && RCC_xclsof(r->ty) ? RCC_xclsof(r->ty)->sc->up : d->sc;
    if (type && d->from && d->alt) loc = d->alt->loc;
    if (d->kind == RCC_D_FUNC && d->ns && d->from) sc = d->ns;
    if (!sc) sc = S->x->glob;
    if (d->kind == RCC_D_VAR && d->from && d->ntargs == d->from->np) sc = RCC_xtscope(S, d->from, d->targs, sc);
    for (p = first; p < end && p->loc != loc; p++) {}
    if (p == end) return 0;
    if (type || d->kind == RCC_D_NS) { /* struct [[=x]] S */
        for (q = p; q > first && q[-1].k == ']' && (b = RCC_xopener(first, q - 1)) != NULL && b[1].k == '['; q = b) {}
        if (q == p && type && p->k == '[') { RCC_xmnotes(S, p, sc, r); return 0; }
        RCC_xmnotes(S, q, sc, r);
        return 0;
    }
    if (d->kind != RCC_D_ENUM) {
        for (q = p; q > first; q--) {
            int k = q[-1].k;
            if (k == ')' || k == ']') { b = RCC_xopener(first, q - 1); if (!b) break; q = b + 1; continue; }
            if (k == ';' || k == '{' || k == '}' || k == '(' || k == RCC_T_ELLIPSIS || (k == ',' && r->k == RCC_RF_PARM)) break;
            if (k == ':' && q - 2 >= first && (q[-2].k == RCC_K_public || q[-2].k == RCC_K_private || q[-2].k == RCC_K_protected || (r->k == RCC_RF_BASE))) break;
            if (k == ',' && r->k == RCC_RF_BASE) break;
        }
        if (q->k == RCC_K_template && (b = RCC_xangle(q + 1)) != NULL) q = b;
        RCC_xmnotes(S, q, sc, r);
        if (r->k == RCC_RF_BASE) return 0;
    }
    for (p++; p->k == '[' && p[1].k != '['; p += p->len + 1) {}
    RCC_xmnotes(S, p, sc, r);
    return 0;
}

/* Adds the annotations of r, from all declarations so far. */
static void RCC_xmannots(RCC_State *S, const RCC_Refl *r) {
    struct RCC_XState *x = S->x;
    const RCC_Field *p = NULL;
    uint32_t loc = RCC_xmloc(r), last = 0, next;
    int i;
    if (r->k == RCC_RF_PARM) { p = RCC_xmparm(S, r, r->d->parms); loc = p ? p->loc : 0; }
    if (r->k == RCC_RF_BASE) loc = RCC_xclsof(r->ty)->base[r->i].f->loc;
    do { /* in their order in the source */
        next = loc > last ? loc : 0;
        for (i = 0; i < x->nagain; i++) if (x->again[i].d == r->d && r->d) {
            uint32_t l = x->again[i].loc;
            if (r->k == RCC_RF_PARM) { p = RCC_xmparm(S, r, x->again[i].parms); l = p ? p->loc : 0; }
            if (l > last && (!next || l < next)) next = l;
        }
        if (next) RCC_xmannots1(S, r, last = next);
    } while (next);
}

/* ---- classes from lists ---- */

static int64_t RCC_xmdefine1(RCC_State *S, void *arg) {
    RCC_Cls *c = arg;
    S->x->c.sc = c->d->sc;
    c->incomplete = 0;
    c->dflacc = 0;
    RCC_xclassbody(S, c);
    c->d->defined = 1;
    return 0;
}

static int64_t RCC_xmdefine(RCC_State *S, int64_t v, int64_t p, int64_t n) {
    struct RCC_XState *x = S->x;
    RCC_Refl r = RCC_xrefl(S, v);
    RCC_Cls *c = RCC_xmcls(&r);
    RCC_Buf b = {0};
    RCC_Field *f;
    const char *s;
    int64_t i, m;
    if (!c || c->ty->rec->complete || c->d->building || RCC_xcomplete(S, c->ty)) return RCC_xmfail(S, "an incomplete class is needed");
    RCC_puts(S, &b, "{ ");
    for (i = 0; i < n; i++) {
        RCC_Refl a;
        memcpy(&m, RCC_xcmem(S, p + i * 8, 8, 0), 8);
        a = RCC_xrefl(S, m);
        if (a.k != RCC_RF_SPEC) { free(b.p); return RCC_xmfail(S, "a list of 'data_member_spec' is needed"); }
        if (a.i) RCC_puts(S, &b, RCC_fmt(S, "alignas ( %d ) ", a.i));
        if (a.v >> 40) RCC_puts(S, &b, "[ [ no_unique_address ] ] ");
        RCC_puts(S, &b, RCC_fmt(S, "typename %s ", RCC_xinfotoks(S, RCC_xrtype(S, a.ty))));
        if (a.y) RCC_puts(S, &b, RCC_fmt(S, "$%s ", a.y->name));
        if ((int)a.v) RCC_puts(S, &b, RCC_fmt(S, ": %d ", (int)a.v - 1));
        RCC_puts(S, &b, "; ");
    }
    RCC_puts(S, &b, "} ;");
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n);
    free(b.p);
    if (RCC_xmtry(S, s, S->tok.loc, RCC_xmdefine1, c) == RCC_MFAIL) return RCC_xmfail(S, "the class cannot be defined like this");
    for (f = c->ty->rec->fields, i = 0; f; f = f->next, i++) {
        memcpy(&m, RCC_xcmem(S, p + i * 8, 8, 0), 8);
        RCC_GROW(S, x->mdefs, x->nmdefs, x->cmdefs);
        x->mdefs[x->nmdefs].f = f;
        x->mdefs[x->nmdefs++].spec = (int)m;
    }
    return v;
}

/* q: alignment, width, no_unique_address and the annotations, n numbers in all. */
static int64_t RCC_xmspec(RCC_State *S, RCC_Type *t, int64_t name, int64_t q, int64_t n) {
    RCC_Refl r = {0};
    int64_t o[3], i;
    memcpy(o, RCC_xcmem(S, q, 24, 0), 24);
    r.k = RCC_RF_SPEC;
    r.ty = t;
    if (!(t->ref || (t->kind != RCC_VOID && t->kind != RCC_FUNC && !(t->kind == RCC_ARRAY && t->len < 0)))) return RCC_xmfail(S, "a data member cannot have this type");
    if (name) {
        char *s = RCC_xcmem(S, name, 1, 0);
        size_t k;
        r.y = RCC_intern(S, RCC_strn(S, s, strlen(s)));
        for (k = 0; s[k] && (s[k] == '_' || (s[k] >= 'a' && s[k] <= 'z') || (s[k] >= 'A' && s[k] <= 'Z') || (k && s[k] >= '0' && s[k] <= '9') || s[k] & 128); k++) {}
        if (!k || s[k] || r.y->kw || RCC_xistypetrait(r.y) || RCC_xfindtrait(r.y)) return RCC_xmfail(S, "this is not a name");
    } else if (o[1] < 0) return RCC_xmfail(S, "a data member needs a name");
    if (o[0] && (o[0] < 0 || o[0] & (o[0] - 1) || o[1] >= 0 || o[0] < RCC_alignof(S, RCC_xisclass(t) && !RCC_xcomplete(S, t) ? S->x->t_char : t->ref ? S->t_voidp : t))) return RCC_xmfail(S, "a data member cannot have this alignment");
    if (o[1] >= 0 && (!(RCC_xisint(t) || t->isenum) || (!o[1] && name) || (!name && t->quals) || o[2])) return RCC_xmfail(S, "a data member cannot have this width");
    r.i = (int)o[0];
    r.v = (o[1] + 1) | o[2] << 40;
    r.n = (int)n - 3;
    r.args = RCC_alloc(S, &S->perm, (size_t)(r.n + 1) * sizeof *r.args);
    for (i = 0; i < r.n; i++) {
        RCC_Refl a;
        memcpy(&r.args[i].v, RCC_xcmem(S, q + (3 + i) * 8, 8, 0), 8);
        a = RCC_xrefl(S, r.args[i].v);
        if (a.k == RCC_RF_TYPE || a.k == RCC_RF_NS || (a.k == RCC_RF_DECL && (a.d->tm || !a.d->ty || a.d->ty->kind == RCC_FUNC || a.d->ty->kind == RCC_ARRAY))) return RCC_xmfail(S, "an annotation must be a value");
    }
    return RCC_xmkrefl(S, &r);
}

/* ---- properties ---- */

/* what an operator function is called, in the order of std::meta::operators */
static const char RCC_opnames[] = " new\0 delete\0 new[]\0 delete[]\0 co_await\0()\0[]\0->\0->*\0~\0!\0+\0-\0*\0/\0%\0^\0&\0=\0|\0+=\0-=\0*=\0/=\0%=\0^=\0&=\0|=\0==\0!=\0<\0>\0<=\0>=\0<=>\0&&\0||\0<<\0>>\0<<=\0>>=\0++\0--\0,\0";
static int RCC_xmoper(const RCC_Decl *d) {
    const char *s, *n;
    int i = 1;
    if (!d || !d->name || strncmp(d->name->name, "operator", 8)) return 0;
    n = d->name->name + 8;
    for (s = RCC_opnames; *s; s += strlen(s) + 1, i++) if (!strcmp(s, n)) return i;
    return 0;
}

static int RCC_xmlinkage(RCC_State *S, const RCC_Refl *r) { /* 0 none, 1 internal, 2 module, 3 external */
    const RCC_Decl *d = r->d;
    const RCC_Scp *s;
    if (r->k == RCC_RF_TYPE) { if (d || r->ty != r->ty->uq) return 0; d = r->ty->td; if (!d || !d->name) return 0; }
    else if (r->k != RCC_RF_DECL && r->k != RCC_RF_NS) return 0;
    if (!d || d->kind == RCC_D_LOCAL || d->kind == RCC_D_FIELD || d->kind == RCC_D_ENUM || d->kind == RCC_D_BIND || d->lc) return 0;
    for (s = r->k == RCC_RF_NS ? d->ns : d->sc; s; s = s->up) if (s->kind == RCC_S_NS && s->anon) return 1; else if (s->infn) return 0;
    if (r->k != RCC_RF_TYPE && !(d->sc && d->sc->cls) && d->is_static) return 1;
    if (r->k == RCC_RF_DECL && d->tm && (d->tm->kind == RCC_TM_ALIAS || d->tm->kind == RCC_TM_PARAM)) return 0;
    return d->mod && S->x->mods ? 2 : 3;
}

static int64_t RCC_xmpred(RCC_State *S, int op, const RCC_Refl *r) {
    const RCC_Decl *d = r->k == RCC_RF_DECL ? r->d : NULL, *g;
    const RCC_Tmpl *tm = RCC_xmtmpl(r);
    const RCC_Decl *fn = d && d->kind == RCC_D_FUNC && !d->tm ? d : NULL;
    RCC_Type *t = r->k == RCC_RF_TYPE ? r->ty : NULL, *vt;
    RCC_Cls *c = RCC_xmcls(r);
    const RCC_Decl *n = t ? r->d ? r->d : t->uq->td : d; /* what may be a member */
    const RCC_Field *p;
    int i, acc = n && n->sc && n->sc->cls ? n->acc : r->k == RCC_RF_BASE ? RCC_xclsof(r->ty)->base[r->i].acc : -1;
    g = fn && fn->from && fn->from->d ? fn->from->d : fn;
    if (n && n->sc && n->sc->cls && n->from && n->from->d) acc = n->from->d->acc;
    switch (op) {
    case RCC_MO_is_public: return acc == 0;
    case RCC_MO_is_private: return acc == 1;
    case RCC_MO_is_protected: return acc == 2;
    case RCC_MO_is_virtual: return r->k == RCC_RF_BASE ? RCC_xclsof(r->ty)->base[r->i].virt : fn && fn->virt;
    case RCC_MO_is_pure_virtual: return fn && fn->pure;
    case RCC_MO_is_override:
        if (!fn || !fn->virt || !fn->sc->cls) return 0;
        for (i = 0; i < fn->sc->cls->nbase; i++) if (RCC_xoverridden(RCC_xclsof(fn->sc->cls->base[i].ty), fn)) return 1;
        return 0;
    case RCC_MO_is_final: return fn ? fn->final_ : c ? (RCC_xcomplete(S, t->uq), c->final) : 0;
    case RCC_MO_is_deleted: return fn && g->del;
    case RCC_MO_is_defaulted: return fn && (g->dflt || g->implicit);
    case RCC_MO_is_user_declared: return fn && !g->implicit;
    case RCC_MO_is_user_provided: return fn && !g->implicit && !g->del && !(g->dflt && !g->oml);
    case RCC_MO_is_explicit: return fn && fn->expl;
    case RCC_MO_is_noexcept: if (t && t->kind != RCC_FUNC) return 0; return t ? t->scoped : fn && (fn->ty->scoped || RCC_xnothrowfn(S, (RCC_Decl *)fn));
    case RCC_MO_is_bit_field: return (d && d->kind == RCC_D_FIELD && d->fld->bitw >= 0) || (r->k == RCC_RF_SPEC && (int)r->v);
    case RCC_MO_is_enumerator: return d && d->kind == RCC_D_ENUM;
    case RCC_MO_is_annotation: return r->k == RCC_RF_NOTE;
    case RCC_MO_is_const: case RCC_MO_is_volatile:
        i = op == RCC_MO_is_const ? RCC_CONST : RCC_VOLATILE;
        vt = t ? t : RCC_xmtype(S, r);
        if (!vt || r->k == RCC_RF_BASE) return 0;
        if (vt->kind == RCC_FUNC) return (vt->fq & i) != 0;
        return !vt->ref && (RCC_xcv(vt) & i) != 0;
    case RCC_MO_is_mutable_member: return d && d->kind == RCC_D_FIELD && d->fld->mut;
    case RCC_MO_is_lvalue_reference_qualified: vt = t ? t : fn ? fn->ty : NULL; return vt && vt->kind == RCC_FUNC && vt->fq & 4;
    case RCC_MO_is_rvalue_reference_qualified: vt = t ? t : fn ? fn->ty : NULL; return vt && vt->kind == RCC_FUNC && (vt->fq & 8) != 0;
    case RCC_MO_has_static_storage_duration: return (d && d->kind == RCC_D_VAR && !d->tls && !d->tm && !d->ty->ref) || (d && d->kind == RCC_D_VAR && !d->tls && d->ty->ref) || r->k == RCC_RF_OBJ;
    case RCC_MO_has_thread_storage_duration: return d && d->kind == RCC_D_VAR && d->tls;
    case RCC_MO_has_automatic_storage_duration: return d && d->kind == RCC_D_LOCAL;
    case RCC_MO_has_internal_linkage: return RCC_xmlinkage(S, r) == 1;
    case RCC_MO_has_module_linkage: return RCC_xmlinkage(S, r) == 2;
    case RCC_MO_has_external_linkage: return RCC_xmlinkage(S, r) == 3;
    case RCC_MO_has_linkage: return RCC_xmlinkage(S, r) != 0;
    case RCC_MO_has_c_language_linkage: return d && (d->kind == RCC_D_FUNC || (d->kind == RCC_D_VAR && RCC_xmlinkage(S, r) > 1)) && RCC_xmlinkc(S, d);
    case RCC_MO_is_complete_type: return t && (t->kind == RCC_VOID ? 0 : t->isenum ? 1 : RCC_xcompletety(S, t->uq) != 0);
    case RCC_MO_is_enumerable_type: return t && (c ? RCC_xcomplete(S, t->uq) != 0 : t->isenum && t->uq->td && t->uq->td->defined);
    case RCC_MO_is_variable: return d && !d->tm && (d->kind == RCC_D_VAR || d->kind == RCC_D_LOCAL);
    case RCC_MO_is_type: return t != NULL;
    case RCC_MO_is_namespace: return r->k == RCC_RF_NS;
    case RCC_MO_is_type_alias: return t && r->d;
    case RCC_MO_is_namespace_alias: return r->k == RCC_RF_NS && r->d->ns->d != r->d;
    case RCC_MO_is_function: return fn != NULL;
    case RCC_MO_is_conversion_function: return fn && fn->sp == RCC_SP_CONV;
    case RCC_MO_is_operator_function: return fn && fn->sp != RCC_SP_CONV && RCC_xmoper(g);
    case RCC_MO_is_literal_operator: return fn && g->name && !strncmp(g->name->name, "operator\"\"", 10);
    case RCC_MO_is_special_member_function: return fn && (fn->sp == RCC_SP_DTOR || fn->sp == RCC_SP_COPYASG || fn->sp == RCC_SP_MOVEASG || (fn->ck >= 9 && fn->ck <= 11));
    case RCC_MO_is_constructor: return fn && fn->sp == RCC_SP_CTOR;
    case RCC_MO_is_default_constructor: return fn && fn->sp == RCC_SP_CTOR && fn->ck == 9;
    case RCC_MO_is_copy_constructor: return fn && fn->sp == RCC_SP_CTOR && fn->ck == 10;
    case RCC_MO_is_move_constructor: return fn && fn->sp == RCC_SP_CTOR && fn->ck == 11;
    case RCC_MO_is_assignment: return fn && g->name == S->x->y_asg;
    case RCC_MO_is_copy_assignment: return fn && g->name == S->x->y_asg && fn->ck == 10;
    case RCC_MO_is_move_assignment: return fn && g->name == S->x->y_asg && fn->ck == 11;
    case RCC_MO_is_destructor: return fn && fn->sp == RCC_SP_DTOR;
    case RCC_MO_is_function_parameter: return r->k == RCC_RF_PARM;
    case RCC_MO_is_explicit_object_parameter: return r->k == RCC_RF_PARM && !r->i && r->d->xobj;
    case RCC_MO_has_default_argument: if (r->k != RCC_RF_PARM) return 0; p = RCC_xmparm(S, r, r->d->parms); return p && p->def;
    case RCC_MO_is_vararg_function: vt = t ? t : fn ? fn->ty : NULL; return vt && vt->kind == RCC_FUNC && vt->variadic;
    case RCC_MO_is_template: return tm != NULL;
    case RCC_MO_is_function_template: return tm && tm->kind == RCC_TM_FUNC;
    case RCC_MO_is_variable_template: return tm && tm->kind == RCC_TM_VAR;
    case RCC_MO_is_class_template: return tm && tm->kind == RCC_TM_CLASS;
    case RCC_MO_is_alias_template: return tm && tm->kind == RCC_TM_ALIAS;
    case RCC_MO_is_concept: return tm && tm->kind == RCC_TM_CONCEPT;
    case RCC_MO_is_conversion_function_template: return tm && d->sp == RCC_SP_CONV;
    case RCC_MO_is_operator_function_template: return tm && tm->kind == RCC_TM_FUNC && d->sp != RCC_SP_CONV && RCC_xmoper(d);
    case RCC_MO_is_literal_operator_template: return tm && d->name && !strncmp(d->name->name, "operator\"\"", 10);
    case RCC_MO_is_constructor_template: return tm && d->sp == RCC_SP_CTOR;
    case RCC_MO_is_value: return r->k == RCC_RF_VALUE;
    case RCC_MO_is_object: return r->k == RCC_RF_OBJ;
    case RCC_MO_is_structured_binding: return d && d->kind == RCC_D_BIND;
    case RCC_MO_is_class_member: return n && d != S->x->glob->d && n->sc && (n->sc->cls || (n->kind == RCC_D_ENUM && !n->ty->scoped && n->ty->td && n->ty->td->sc && n->ty->td->sc->cls)) && n->kind != RCC_D_LOCAL && n->kind != RCC_D_BIND && !n->lc && (!t || r->d || t == t->uq);
    case RCC_MO_is_namespace_member: { const RCC_Scp *s = r->k == RCC_RF_NS ? r->d == S->x->glob->d ? NULL : r->d->ns->d == r->d ? r->d->ns->up : r->d->sc : n && (!t || r->d || t == t->uq) ? n->sc : NULL; if (n && (n->kind == RCC_D_LOCAL || n->lc)) return 0; while (s && s->kind == RCC_S_TPARM) s = s->up; return s && s->kind == RCC_S_NS && !s->infn && s != S->x->abi; }
    case RCC_MO_is_nonstatic_data_member: return d && d->kind == RCC_D_FIELD && (d->name || d->fld->bitw < 0);
    case RCC_MO_is_static_member: return d && d->sc && d->sc->cls && ((d->kind == RCC_D_VAR && !d->lc) || (d->kind == RCC_D_FUNC && d->stat) || (tm && tm->kind == RCC_TM_VAR));
    case RCC_MO_is_base: return r->k == RCC_RF_BASE;
    case RCC_MO_has_default_member_initializer: return d && d->kind == RCC_D_FIELD && d->fld->def;
    case RCC_MO_has_identifier: return RCC_xmname(S, r) != NULL;
    case RCC_MO_has_template_arguments: return (t && (r->d ? r->n > 0 : c && t->uq->td && t->uq->td->from)) || (d && !d->tm && d->from && d->from->d);
    case RCC_MO_is_data_member_spec: return r->k == RCC_RF_SPEC;
    }
    return 0;
}

/* An argument of a template, as a reflection. */
static void RCC_xmarg(RCC_State *S, const RCC_Targ *g) {
    RCC_Refl r = {0};
    int i;
    switch (g->k) {
    case RCC_A_TYPE: RCC_xmitem(S, RCC_xrtype(S, g->ty)); break;
    case RCC_A_TMPL: RCC_xmitem(S, RCC_xrdecl(S, g->d)); break;
    case RCC_A_PACK: for (i = 0; i < g->n; i++) RCC_xmarg(S, &g->pack[i]); break;
    case RCC_A_ADDR: if (g->ty->ref && g->d) { if (g->d->kind == RCC_D_FUNC) { RCC_xmitem(S, RCC_xrdecl(S, g->d)); break; } r.k = RCC_RF_OBJ; r.ty = g->ty->base; r.d = g->d; r.v = g->v; RCC_xmitem(S, RCC_xmkrefl(S, &r)); break; } /* fall through */
    default: RCC_xmitem(S, RCC_xrconst(S, g));
    }
}

/* Makes the parts of S that say who asks those of the reflection v. */
static void RCC_xmwho(RCC_State *S, int64_t v) {
    RCC_Refl r = RCC_xrefl(S, v);
    S->x->c.infn = NULL;
    S->x->c.fr = NULL;
    S->x->c.trait = S->x->c.noacc = S->x->c.dep = 0;
    S->x->c.sc = S->x->glob;
    if (r.k == RCC_RF_DECL) { S->x->c.infn = r.d; S->x->c.sc = r.d->sc ? r.d->sc : S->x->glob; }
    else if (r.k == RCC_RF_NS) S->x->c.sc = r.d->ns;
    else if (r.k == RCC_RF_TYPE && RCC_xclsof(r.ty)) S->x->c.sc = RCC_xclsof(r.ty)->sc;
}

static int64_t RCC_xmaccess(RCC_State *S, const RCC_Refl *r, int64_t who, int64_t in) {
    RCC_Cx old = S->x->c;
    RCC_Refl k = RCC_xrefl(S, in);
    RCC_Cls *c = in ? RCC_xmcls(&k) : NULL;
    const RCC_Decl *d = r->k == RCC_RF_TYPE && !r->d ? r->ty->uq->td : r->d;
    int ok = 1;
    if (!who) return 1;
    if (r->k == RCC_RF_BASE) {
        RCC_Cls *b = RCC_xclsof(r->ty);
        RCC_xmwho(S, who);
        ok = !b->base[r->i].acc || RCC_xinside(S, b, b->base[r->i].acc == 2, NULL);
        S->x->c = old;
        return ok;
    }
    if (d && d->kind == RCC_D_ENUM && !d->ty->scoped) d = d->ty->td;
    if (d && d->sc && d->sc->cls && d->kind != RCC_D_ENUM && d->kind != RCC_D_LOCAL) {
        if (!c) c = d->sc->cls;
        if (c != d->sc->cls && !RCC_xbase(S, c->ty, d->sc->cls->ty, NULL)) ok = 0;
        RCC_xmwho(S, who);
        ok = ok && RCC_xaccok(S, c, d, c->ty);
    }
    S->x->c = old;
    return ok;
}

/* The object of type t at offset v in d. */
static int64_t RCC_xmobj(RCC_State *S, RCC_Type *t, RCC_Decl *d, int64_t v) {
    RCC_Refl r = {0};
    r.k = RCC_RF_OBJ;
    r.ty = !v && d->ty && RCC_xuq(S, d->ty) == RCC_xuq(S, t) ? d->ty : t;
    r.d = d;
    r.v = v;
    return RCC_xmkrefl(S, &r);
}

/* One call of __rxx_meta(op, r, r2, p, n, q). */
static int64_t RCC_xmeta(RCC_State *S, const RCC_Val *a) {
    struct RCC_XState *x = S->x;
    int op = (int)a[0].i;
    RCC_Refl r = RCC_xrefl(S, a[1].i), r2 = RCC_xrefl(S, a[2].i);
    RCC_Type *t = r.k == RCC_RF_TYPE ? r.ty : NULL, *u;
    RCC_Cls *c = RCC_xmcls(&r);
    RCC_Targ g;
    RCC_CRel *rel;
    const RCC_Field *p;
    int64_t v, n;
    int i;
    if (op < RCC_MO_LASTPRED) return RCC_xmpred(S, op, &r);
    if (op >= RCC_MO_members && op <= RCC_MO_args) x->nmlist = 0;
    switch (op) {
    case RCC_MO_item: return x->mlist[a[4].i].v;
    case RCC_MO_why: return RCC_xmstr(S, x->mwhy ? x->mwhy : "this is not possible");
    case RCC_MO_name: { const char *s = RCC_xmname(S, &r); return s ? RCC_xmstr(S, s) : RCC_xmfail(S, "it has no name"); }
    case RCC_MO_show: {
        RCC_Buf b = {0};
        RCC_Soft *soft = x->soft;
        const char *s = RCC_xmname(S, &r);
        x->soft = NULL;
        if (r.k == RCC_RF_TYPE && r.d) s = r.d->name ? r.d->name->name : "";
        else if (r.k == RCC_RF_TYPE) s = RCC_xtystr(S, r.ty);
        else if (r.k == RCC_RF_BASE) s = RCC_xtystr(S, RCC_xmtype(S, &r));
        else if (r.k == RCC_RF_NS) s = r.d == x->glob->d ? "::" : r.d->name ? r.d->name->name : "(unnamed namespace)";
        else if (r.k == RCC_RF_DECL) s = r.d->kind == RCC_D_FIELD || r.d->kind == RCC_D_LOCAL ? r.d->name ? r.d->name->name : "(unnamed)" : RCC_xdeclstr(S, r.d);
        else if (r.k == RCC_RF_VALUE && r.tk == RCC_A_VAL && RCC_xisint(r.ty)) s = RCC_fmt(S, r.ty->kind == RCC_BOOL ? r.v ? "true" : "false" : "%lld", (long long)r.v);
        else if (!s) s = r.k == RCC_RF_NULL ? "(null reflection)" : r.k == RCC_RF_VALUE || r.k == RCC_RF_OBJ ? "(value)" : r.k == RCC_RF_NOTE ? "(annotation)" : r.k == RCC_RF_SPEC ? "(data member)" : "(parameter)";
        x->soft = soft;
        RCC_puts(S, &b, s);
        RCC_putz(S, &b, "");
        v = RCC_xmstr(S, b.p);
        free(b.p);
        return v;
    }
    case RCC_MO_loc: {
        uint32_t loc = RCC_xmloc(&r), old = x->dloc;
        if (r.k == RCC_RF_NOTE) loc = x->toks[r.i].loc;

        x->dloc = loc ? loc : S->tok.loc;
        v = RCC_xmtry(S, loc ? "std :: source_location :: current ( ) ;" : "std :: source_location ( ) ;", x->dloc, RCC_xmexpr1, NULL);
        x->dloc = old;
        return v;
    }
    case RCC_MO_type: u = RCC_xmtype(S, &r); return u ? RCC_xrtype(S, u) : RCC_xmfail(S, "it has no type");
    case RCC_MO_object: {
        RCC_Node *e;
        char *b;
        if (r.k == RCC_RF_OBJ) return a[1].i;
        if (r.k != RCC_RF_DECL || (r.d->kind != RCC_D_VAR && r.d->kind != RCC_D_BIND)) return RCC_xmfail(S, "it is no object with static storage duration");
        e = RCC_xuse(S, r.d, r.d->loc);
        b = RCC_xmbytes(S, RCC_xaddr(S, e, NULL), RCC_xptr(S, e->ty));
        if (!b || !RCC_xscanaddr(S, b, 8, &rel) || !rel || !rel->d) return RCC_xmfail(S, "it is no object with static storage duration");
        u = e->ty;
        if (r.d->ty && r.d->ty->ref && RCC_xisclass(u) && !(RCC_xcv(rel->d->ty) & RCC_CONST) && !rel->d->cexpr) u = u->uq; /* the object is not const, only the reference to it */
        return RCC_xmobj(S, u, rel->d, rel->add);
    }
    case RCC_MO_constant: {
        RCC_Node *e = r.k == RCC_RF_DECL && (r.d->kind == RCC_D_FIELD || r.d->kind == RCC_D_FUNC) ? NULL : RCC_xmnode(S, a[1].i);
        char *b;
        if (r.k == RCC_RF_DECL && r.d->kind == RCC_D_FUNC && !r.d->tm) return a[1].i;
        if (!e) return RCC_xmfail(S, "it has no value");
        if (e->ty->kind == RCC_ARRAY) {
            u = e->ty;
            b = RCC_xmbytes(S, RCC_xaddr(S, e, NULL), RCC_xptr(S, u));
            if (!b || (memcpy(&v, b, 8), !(b = RCC_xmcopy(S, v, RCC_sizeof(S, u)))) || !RCC_xscanaddr(S, b, RCC_sizeof(S, u), &rel)) return RCC_xmfail(S, "its value is not constant");
            return RCC_xrdecl(S, RCC_xparamobj(S, RCC_xqual(S, u, RCC_CONST), b, rel));
        }
        u = e->ty->uq;
        if (!RCC_xstructural(S, u)) return RCC_xmfail(S, "its type is not structural");
        e = RCC_xconvert(S, e, u, 0, "constant");
        b = RCC_xmbytes(S, e, u);
        if (!b || !RCC_xscanaddr(S, b, RCC_sizeof(S, u), &rel) || !RCC_xfrombytes(S, u, b, rel, &g)) return RCC_xmfail(S, "its value is not constant");
        return RCC_xrconst(S, &g);
    }
    case RCC_MO_parent: return RCC_xmparent(S, &r);
    case RCC_MO_dealias: if (!r.k) return 0; return t ? RCC_xrtype(S, t) : r.k == RCC_RF_NS ? RCC_xrdecl(S, r.d->ns->d) : a[1].i;
    case RCC_MO_template_of:
        if (!RCC_xmpred(S, RCC_MO_has_template_arguments, &r)) return RCC_xmfail(S, "it has no template arguments");
        if (t) return RCC_xrdecl(S, r.d ? r.d : t->uq->td->from->prim ? t->uq->td->from->prim->d : t->uq->td->from->d);
        return RCC_xrdecl(S, r.d->from->d);
    case RCC_MO_args: {
        const RCC_Targ *v0 = t ? r.d ? r.args : t->uq->td ? t->uq->td->targs : NULL : r.k == RCC_RF_DECL ? r.d->targs : NULL;
        if (!RCC_xmpred(S, RCC_MO_has_template_arguments, &r)) return RCC_xmfail(S, "it has no template arguments");
        n = t ? r.d ? r.n : t->uq->td->ntargs : r.d->ntargs;
        for (i = 0; i < n; i++) RCC_xmarg(S, &v0[i]);
        return x->nmlist;
    }
    case RCC_MO_parms:
        if (t && t->kind == RCC_FUNC) { for (p = t->params; p; p = p->next) RCC_xmitem(S, RCC_xrtype(S, p->ty)); return x->nmlist; }
        if (r.k != RCC_RF_DECL || r.d->kind != RCC_D_FUNC || r.d->tm) return RCC_xmfail(S, "a function is needed");
        r2.k = RCC_RF_PARM; r2.d = r.d;
        for (p = r.d->ty->params, i = 0; p; p = p->next) { r2.i = i++; RCC_xmitem(S, RCC_xmkrefl(S, &r2)); }
        return x->nmlist;
    case RCC_MO_variable: {
        const char *s = RCC_xmname(S, &r);
        RCC_Decl *d = NULL;
        if (r.k == RCC_RF_PARM && x->c.infn == r.d) { p = RCC_xmparm(S, &r, r.d->parms); d = p && p->d ? p->d : s ? RCC_xlocal(S, RCC_intern(S, s)) : NULL; }
        return d && d->kind == RCC_D_LOCAL ? RCC_xrdecl(S, d) : RCC_xmfail(S, "it is no parameter of the current function");
    }
    case RCC_MO_ret:
        if (r.k == RCC_RF_DECL) RCC_xmdeduce(S, r.d);
        u = t ? t : r.k == RCC_RF_DECL && r.d->kind == RCC_D_FUNC && r.d->sp != RCC_SP_CTOR && r.d->sp != RCC_SP_DTOR && !r.d->tm ? r.d->ty : NULL;
        return u && u->kind == RCC_FUNC && !RCC_xhasauto(u->base) ? RCC_xrtype(S, u->base) : RCC_xmfail(S, "a function is needed");
    case RCC_MO_members:
        if (r.k == RCC_RF_NS) RCC_xmscope(S, r.d->ns);
        else if (c && (RCC_xcomplete(S, t->uq) || c->d->building)) RCC_xmscope(S, c->sc);
        else return RCC_xmfail(S, "a namespace or complete class is needed");
        return x->nmlist;
    case RCC_MO_bases:
        if (!c || !(RCC_xcomplete(S, t->uq) || c->d->building)) return RCC_xmfail(S, "a complete class is needed");
        r2.k = RCC_RF_BASE; r2.ty = c->ty;
        for (i = 0; i < c->nbase; i++) { r2.i = i; RCC_xmitem(S, RCC_xmkrefl(S, &r2)); }
        return x->nmlist;
    case RCC_MO_enumerators:
        if (!RCC_xmpred(S, RCC_MO_is_enumerable_type, &r) || c) return RCC_xmfail(S, "an enumeration is needed");
        for (i = 0; i < x->mnames; i++) {
            const RCC_Name *m;
            for (m = x->names[i]; m; m = m->next) if (m->sc == t->uq->td->ns && m->d && m->d->kind == RCC_D_ENUM) { RCC_xmitem(S, RCC_xrdecl(S, m->d)); x->mlist[x->nmlist - 1].pos = m->d->loc; }
        }
        if (x->nmlist > 1) qsort(x->mlist, (size_t)x->nmlist, sizeof *x->mlist, RCC_xbypos);
        return x->nmlist;
    case RCC_MO_notes: /* those of type r2, if given */
        RCC_xmannots(S, &r);
        if (r2.k) for (i = 0, n = x->nmlist, x->nmlist = 0; i < n; i++) if (RCC_xrefl(S, x->mlist[i].v).ty->uq == r2.ty->uq && !(RCC_xcv(r2.ty) & RCC_VOLATILE)) x->mlist[x->nmlist++] = x->mlist[i];
        return x->nmlist;
    case RCC_MO_access: return RCC_xmaccess(S, &r, a[2].i, a[4].i);
    case RCC_MO_offset:
        if (r.k == RCC_RF_BASE) { RCC_Cls *b = RCC_xclsof(r.ty); return (b->base[r.i].virt ? RCC_xvbof(b, RCC_xclsof(b->base[r.i].ty)) : b->base[r.i].off) * 8; }
        if (r.k != RCC_RF_DECL || r.d->kind != RCC_D_FIELD) return RCC_xmfail(S, "a data member is needed");
        return r.d->fld->off * 8 + (r.d->fld->bitw >= 0 ? r.d->fld->bitpos : 0);
    case RCC_MO_size: case RCC_MO_align: case RCC_MO_bits:
        u = t ? t : r.k == RCC_RF_PARM || r.k == RCC_RF_NOTE ? NULL : r.k == RCC_RF_DECL && r.d->kind != RCC_D_FIELD && r.d->kind != RCC_D_VAR && r.d->kind != RCC_D_LOCAL ? NULL : RCC_xmtype(S, &r);
        if (op == RCC_MO_bits && r.k == RCC_RF_DECL && r.d->kind == RCC_D_FIELD && r.d->fld->bitw >= 0) return r.d->fld->bitw;
        if (op == RCC_MO_bits && r.k == RCC_RF_SPEC && (int)r.v) return (int)r.v - 1;
        if (!u || (op != RCC_MO_bits && RCC_xmpred(S, RCC_MO_is_bit_field, &r)) || (op == RCC_MO_align && r.k == RCC_RF_VALUE)) return RCC_xmfail(S, "it has no size");
        if (u->ref) { if (r.k == RCC_RF_DECL && r.d->kind != RCC_D_FIELD) return RCC_xmfail(S, "it has no size"); u = S->t_voidp; }
        if (op == RCC_MO_align) while (u->kind == RCC_ARRAY) u = u->base;
        if (!RCC_xcompletety(S, u->uq) || (r.k == RCC_RF_SPEC && r.i && op == RCC_MO_align)) return r.k == RCC_RF_SPEC && r.i ? r.i : RCC_xmfail(S, "its type is incomplete");
        if (op == RCC_MO_align) { n = r.k == RCC_RF_DECL && r.d->align ? r.d->align : r.k == RCC_RF_DECL && r.d->kind == RCC_D_FIELD && r.d->fld->npack ? r.d->fld->npack : r.k == RCC_RF_DECL && r.d->kind == RCC_D_FIELD && r.d->fld->ty->align ? r.d->fld->ty->align : r.k == RCC_RF_DECL && r.d->kind == RCC_D_FIELD && r.d->sc->cls->packed ? 1 : RCC_alignof(S, u); return n; }
        return RCC_sizeof(S, u) * (op == RCC_MO_bits ? 8 : 1);
    case RCC_MO_extract: if (r2.k != RCC_RF_TYPE) return RCC_MFAIL; return RCC_xmextract(S, a[1].i, r2.ty, a[3].i);
    case RCC_MO_subst: return RCC_xmsubst(S, a[1].i, a[3].i, a[4].i, a[5].i != 0);
    case RCC_MO_reflect: { /* the value of type t at p */
        char *b = RCC_xmcopy(S, a[3].i, RCC_sizeof(S, t));
        if (!RCC_xscanaddr(S, b, RCC_sizeof(S, t), &rel) || !RCC_xfrombytes(S, t->uq, b, rel, &g)) return RCC_xmfail(S, "this cannot be a constant");
        if (g.k == RCC_A_ADDR && g.d && (g.d->temp || (g.d->kind == RCC_D_VAR && g.d->is_static && g.d->name && !strncmp(g.d->name->name, ".str", 4)))) return RCC_xmfail(S, "this cannot be a constant");
        return RCC_xrconst(S, &g);
    }
    case RCC_MO_array: /* n elements of type t at p */
        n = a[4].i;
        { char *b = RCC_xmcopy(S, a[3].i, RCC_sizeof(S, t) * n);
          if (!RCC_xscanaddr(S, b, RCC_sizeof(S, t) * n, &rel)) return RCC_xmfail(S, "this cannot be a constant");
          return RCC_xrdecl(S, RCC_xparamobj(S, RCC_xarray(S, RCC_xqual(S, t, RCC_CONST), n, NULL), b, rel)); }
    case RCC_MO_thing: { /* the object or function at p */
        v = a[3].i;
        if (!RCC_xisaddr(v) || RCC_xpobj(v) < RCC_PSYM || !S->lsym[RCC_xpobj(v) - RCC_PSYM].decl) return RCC_xmfail(S, "this has no static storage duration");
        r2.d = S->lsym[RCC_xpobj(v) - RCC_PSYM].decl;
        if (r2.d->kind == RCC_D_FUNC) return RCC_xrdecl(S, r2.d);
        if (r2.d->temp || r2.d->tls) return RCC_xmfail(S, "this has no static storage duration");
        return RCC_xmobj(S, t->ref ? t->base : t, r2.d, RCC_xpoff(v));
    }
    case RCC_MO_spec: return t ? RCC_xmspec(S, t, a[3].i, a[5].i, a[4].i) : RCC_xmfail(S, "a type is needed");
    case RCC_MO_define: if (!x->inblk) return RCC_xmfail(S, "'define_aggregate' is only for 'consteval { }'"); return RCC_xmdefine(S, a[1].i, a[3].i, a[4].i);
    case RCC_MO_std: { /* the member of std called p */
        RCC_Look l;
        char *s = RCC_xcmem(S, a[3].i, 1, 0);
        if (!x->std || !RCC_xlookin(S, x->std, RCC_intern(S, s), &l) || !(l.d || l.tag || l.fn)) return RCC_xmfail(S, "a header is not included");
        return RCC_xrdecl(S, l.d ? l.d : l.tag ? l.tag : l.fn->d);
    }
    case RCC_MO_oper: i = r.k == RCC_RF_DECL && r.d->sp != RCC_SP_CONV ? RCC_xmoper(r.d->from && r.d->from->d ? r.d->from->d : r.d) : 0; return i ? i : RCC_xmfail(S, "an operator function is needed");
    case RCC_MO_symbol: { const char *s = RCC_opnames; for (i = 1; *s && i < a[4].i; s += strlen(s) + 1) i++; return a[4].i > 0 && *s ? RCC_xmstr(S, s + (*s == ' ')) : RCC_xmfail(S, "no such operator"); }
    case RCC_MO_strlit: v = a[3].i; return RCC_xisaddr(v) && RCC_xpobj(v) >= RCC_PSYM && S->lsym[RCC_xpobj(v) - RCC_PSYM].sec > 0 && !S->lsym[RCC_xpobj(v) - RCC_PSYM].decl;
    }
    RCC_xcfail(S, "an unknown function is called");
    return 0;
}

/* Does a value of type t hold a reflection, or lead to one? */
static int RCC_xconly(RCC_Type *t) {
    const RCC_Field *f;
    RCC_Cls *c;
    int i;
    while (t->xk != RCC_XK_INFO && (t->ref || t->kind == RCC_PTR || t->kind == RCC_ARRAY)) t = t->base;
    if (t->xk == RCC_XK_INFO) return 1;
    if (t->kind == RCC_FUNC) {
        for (f = t->params; f; f = f->next) if (RCC_xconly(f->ty)) return 1;
        return RCC_xconly(t->base);
    }
    if (t->xk == RCC_XK_MEMPTR) return RCC_xconly(t->cls) || RCC_xconly(t->base);
    c = RCC_xclsof(t);
    if (!c || !c->ty->rec->complete) return 0;
    if (!c->conly) {
        c->conly = 1;
        for (i = 0; i < c->nbase; i++) if (RCC_xconly(c->base[i].ty)) c->conly = 2;
        for (f = c->ty->rec->fields; f && c->conly == 1; f = f->next) if (RCC_xconly(f->ty)) c->conly = 2;
    }
    return c->conly == 2;
}

/* May the function d turn into a consteval one by itself? */
static int RCC_xescalates(const RCC_State *S, const RCC_Decl *d) {
    const RCC_Scp *s;
    for (s = S->x->c.sc; s; s = s->up) if (s->cls && s->cls->d->from) return 1; /* a friend in a class template */
    if (d->imm || d->from || d->tm || d->dflt || d->implicit || d->lam) return 1;
    for (s = d->sc; s; s = s->up) if (s->cls && (s->cls->lambda || s->cls->d->from)) return 1;
    return 0;
}

/* Complains if d, of type t, needs reflections when the program runs. */
static void RCC_xonlyct(RCC_State *S, const RCC_Decl *d, RCC_Type *t, uint32_t loc) {
    if (!S->x->nrefl || t->dep || d->tm || !RCC_xconly(t)) return;
    if (d->kind == RCC_D_FUNC ? RCC_xescalates(S, d) : d->cexpr || S->x->fn.inceval || (S->x->c.infn && RCC_xescalates(S, S->x->c.infn))) return;
    RCC_error(S, loc, d->kind == RCC_D_FUNC ? "'%s' must be 'consteval': '%s' only exists in the compiler" : "'%s' must be 'constexpr': '%s' only exists in the compiler", RCC_xdeclstr(S, d), RCC_xtystr(S, t));
}

/* Remembers that d is declared at loc too. */
static void RCC_xagain(RCC_State *S, RCC_Decl *d, uint32_t loc, const RCC_Field *parms) {
    struct RCC_XState *x = S->x;
    if (S->std < 2026) return;
    RCC_GROW(S, x->again, x->nagain, x->cagain);
    x->again[x->nagain].d = d;
    x->again[x->nagain].parms = parms;
    x->again[x->nagain].in = 0;
    x->again[x->nagain++].loc = loc;
}

/* n.[: v :], where v stands for a base class; NULL if it does not. */
static RCC_Node *RCC_xbasespl(RCC_State *S, RCC_Node *n, int64_t v, uint32_t loc) {
    RCC_Refl r = RCC_xrefl(S, v);
    const RCC_Base *b;
    RCC_Type *t;
    if (r.k != RCC_RF_BASE) return NULL;
    b = &RCC_xclsof(r.ty)->base[r.i];
    n = RCC_xbaselv(S, n, r.ty, loc);
    if (b->virt) return RCC_xbaselv(S, n, b->ty, loc);
    t = RCC_xqualto(S, b->ty, RCC_xcv(n->ty)); /* it may be an ambiguous base */
    return RCC_xderef(S, RCC_node(S, RCC_N_CAST, RCC_xptr(S, t), RCC_node(S, RCC_ADD, S->t_voidp, RCC_xaddr(S, n, NULL), RCC_num(S, S->t_ptrdiff, b->off)), NULL), t, RCC_xvc(n) ? RCC_xvc(n) : 2);
}

/* A reflection in a link name: by what it stands for, since the numbers differ from file to file. */
static void RCC_mginfo(RCC_State *S, RCC_Mg *m, int64_t v) {
    RCC_Refl r = RCC_xrefl(S, v);
    static const char codes[][3] = {"nu", "ty", "ns", "vr", "vl", "ob", "ba", "pa", "ds", "an"};
    RCC_mgs(S, m, codes[r.k]);
    if (r.k == RCC_RF_BASE || r.k == RCC_RF_PARM || r.k == RCC_RF_SPEC || r.k == RCC_RF_NOTE) RCC_mgs(S, m, RCC_fmt(S, "%d_", r.i));
    if (r.k == RCC_RF_VALUE || r.k == RCC_RF_NOTE) {
        RCC_Targ g;
        memset(&g, 0, sizeof g);
        g.k = r.tk; g.ty = r.ty; g.d = r.d; g.v = r.v;
        RCC_mgargs(S, m, &g, 1);
        return;
    }
    if (r.ty) RCC_mgtype(S, m, r.ty);
    if (r.v) RCC_mgs(S, m, RCC_fmt(S, "%lld_", (long long)r.v));
    if (r.y) RCC_mgs(S, m, RCC_fmt(S, "%d%s", r.y->len, r.y->name));
    if (r.n && r.k == RCC_RF_TYPE) { RCC_mgs(S, m, "I"); RCC_mgargs(S, m, r.args, r.n); RCC_mgs(S, m, "E"); }
    if (!r.d) return;
    if (r.d->kind == RCC_D_FUNC || (r.d->kind == RCC_D_VAR && r.d->name)) RCC_mgencoding(S, m, r.d);
    else {
        const RCC_Scp *s;
        for (s = r.d->sc; s; s = s->up) if (s->name && s->kind != RCC_S_TPARM) RCC_mgs(S, m, RCC_fmt(S, "%d%s", s->name->len, s->name->name));
        RCC_mgs(S, m, r.d->name ? RCC_fmt(S, "%d%s", r.d->name->len, r.d->name->name) : RCC_fmt(S, "Ut%d_", r.d->fld ? (int)r.d->fld->off : 0));
    }
}
