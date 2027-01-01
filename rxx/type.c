/* Types. Every type exists once, so equal types are equal pointers. */

static uint32_t RCC_xmix(uint32_t h, uint32_t v) { return (h ^ v) * 0x9e3779b1u + (h >> 15); }

static uint32_t RCC_xarghash(const RCC_Targ *a, int n, uint32_t h) {
    for (; n--; a++) {
        h = RCC_xmix(h, (uint32_t)(a->k | a->exp << 4 | a->n << 8));
        if (a->k == RCC_A_PACK) h = RCC_xarghash(a->pack, a->n, h);
        else {
            if (a->ty) h = RCC_xmix(h, a->ty->id);
            h = RCC_xmix(h, (uint32_t)a->v);
            if (a->d) h = RCC_xmix(h, (uint32_t)((uintptr_t)a->d >> 4));
            if (a->key) h = RCC_xmix(h, a->key->hash);
        }
    }
    return h;
}

static int RCC_xsameargs(const RCC_Targ *a, const RCC_Targ *b, int n) {
    for (; n--; a++, b++) {
        if (a->k != b->k || a->exp != b->exp || a->ty != b->ty || a->v != b->v || a->d != b->d || a->n != b->n || a->key != b->key) return 0;
        if (a->k == RCC_A_PACK && !RCC_xsameargs(a->pack, b->pack, a->n)) return 0;
    }
    return 1;
}

static uint32_t RCC_xtyhash(const RCC_Type *t) {
    uint32_t h = (uint32_t)(t->kind | t->ref << 8 | t->xk << 10 | t->variadic << 16 | t->scoped << 17 | t->fq << 18 | t->pack << 22);
    const RCC_Field *p;
    if (t->base) h = RCC_xmix(h, t->base->id);
    if (t->cls) h = RCC_xmix(h, t->cls->id);
    if (t->td) h = RCC_xmix(h, (uint32_t)((uintptr_t)t->td >> 4));
    if (t->nm) h = RCC_xmix(h, t->nm->hash);
    h = RCC_xmix(h, (uint32_t)t->len);
    h = RCC_xmix(h, (uint32_t)t->idx);
    for (p = t->params; p; p = p->next) h = RCC_xmix(h, p->ty->id * 2 + p->pack);
    return RCC_xarghash(t->args, t->nargs, h);
}

/* Returns the unique type equal to *k; params and args must be permanent. */
static RCC_Type *RCC_xintern(RCC_State *S, RCC_Type *k) {
    struct RCC_XState *x = S->x;
    uint32_t h = RCC_xtyhash(k);
    RCC_Type *t;
    const RCC_Field *p, *q;
    int i;
    if (x->ntypes >= x->mtypes) {
        int m = x->mtypes ? x->mtypes * 2 : 4096;
        RCC_Type **v = RCC_xrealloc(S, NULL, (size_t)m * sizeof *v), *n;
        memset(v, 0, (size_t)m * sizeof *v);
        for (i = 0; i < x->mtypes; i++)
            for (t = x->types[i]; t; t = n) { n = t->hnext; t->hnext = v[RCC_xtyhash(t) & (uint32_t)(m - 1)]; v[RCC_xtyhash(t) & (uint32_t)(m - 1)] = t; }
        free(x->types);
        x->types = v;
        x->mtypes = m;
    }
    for (t = x->types[h & (uint32_t)(x->mtypes - 1)]; t; t = t->hnext) {
        if (t->kind != k->kind || t->ref != k->ref || t->xk != k->xk || t->base != k->base || t->cls != k->cls || t->td != k->td || t->nm != k->nm ||
            t->len != k->len || t->idx != k->idx || t->variadic != k->variadic || t->scoped != k->scoped || t->fq != k->fq || t->pack != k->pack || t->nargs != k->nargs) continue;
        for (p = t->params, q = k->params; p && q && p->ty == q->ty && p->pack == q->pack; p = p->next, q = q->next) {}
        if (p || q || !RCC_xsameargs(t->args, k->args, t->nargs)) continue;
        return t;
    }
    t = RCC_alloc(S, &S->perm, sizeof *t);
    *t = *k;
    t->uq = t;
    t->ptr = t->lref = t->rref = NULL;
    memset(t->cv, 0, sizeof t->cv);
    t->id = ++x->tyid;
    t->hnext = x->types[h & (uint32_t)(x->mtypes - 1)];
    x->types[h & (uint32_t)(x->mtypes - 1)] = t;
    x->ntypes++;
    return t;
}

static RCC_Type RCC_xkey(int kind) {
    RCC_Type k;
    memset(&k, 0, sizeof k);
    k.kind = (uint8_t)kind;
    return k;
}

/* A new type that equals no other: classes and enumerations. */
static RCC_Type *RCC_xnewtype(RCC_State *S, int kind) {
    RCC_Type *t = RCC_newtype(S, kind, NULL);
    t->id = ++S->x->tyid;
    return t;
}

static RCC_Type *RCC_xarray(RCC_State *S, RCC_Type *t, int64_t len, RCC_Targ *dep) {
    RCC_Type k = RCC_xkey(RCC_ARRAY);
    k.base = t;
    k.len = len;
    k.dep = t->dep;
    if (dep) { k.args = dep; k.nargs = 1; k.dep = 1; }
    return RCC_xintern(S, &k);
}

/* Exactly the given qualifiers, not in addition to those of t. */
static RCC_Type *RCC_xqualto(RCC_State *S, RCC_Type *t, int q) {
    RCC_Type *u = t->uq, *n;
    q &= RCC_CONST | RCC_VOLATILE;
    if (t->ref || (t->kind == RCC_FUNC && !t->dep)) return t;
    if (t->kind == RCC_ARRAY) {
        RCC_Type *b = RCC_xqualto(S, t->base, q);
        return b == t->base ? t : RCC_xarray(S, b, t->len, t->args);
    }
    if (!q) return u;
    if (!u->cv[q]) {
        n = RCC_alloc(S, &S->perm, sizeof *n);
        *n = *u;
        n->uq = u;
        n->ptr = n->lref = n->rref = NULL;
        n->quals = (uint8_t)q;
        n->id = ++S->x->tyid;
        u->cv[q] = n;
    }
    return u->cv[q];
}

static int RCC_xcv(const RCC_Type *t) {
    while (t->kind == RCC_ARRAY) t = t->base;
    return t->ref ? 0 : t->quals & (RCC_CONST | RCC_VOLATILE);
}

static RCC_Type *RCC_xqual(RCC_State *S, RCC_Type *t, int q) { return RCC_xqualto(S, t, q | RCC_xcv(t)); }
static RCC_Type *RCC_xuq(RCC_State *S, RCC_Type *t) { return t->kind == RCC_ARRAY ? RCC_xqualto(S, t, 0) : t->ref ? t : t->uq; }

static RCC_Type *RCC_xptr(RCC_State *S, RCC_Type *t) {
    if (!t->ptr) {
        RCC_Type *p = t->ptr = RCC_newtype(S, RCC_PTR, t);
        p->dep = t->dep;
        p->id = ++S->x->tyid;
    }
    return t->ptr;
}

/* A reference to t; references to references collapse. */
static RCC_Type *RCC_xref(RCC_State *S, RCC_Type *t, int ref) {
    RCC_Type **c, *r;
    if (t->ref) {
        if (t->ref == 1 || ref == 2) return t;
        t = t->base;
    }
    c = ref == 1 ? &t->lref : &t->rref;
    if (!*c) {
        r = *c = RCC_newtype(S, RCC_PTR, t);
        r->ref = (uint8_t)ref;
        r->dep = t->dep;
        r->id = ++S->x->tyid;
    }
    return *c;
}

static RCC_Type *RCC_xnoref(RCC_Type *t) { return t->ref ? t->base : t; }

static RCC_Type *RCC_xdecayty(RCC_State *S, RCC_Type *t) {
    t = RCC_xnoref(t);
    if (t->kind == RCC_ARRAY) return RCC_xptr(S, t->base);
    if (t->kind == RCC_FUNC && !t->dep) return RCC_xptr(S, t);
    if (t->kind == RCC_FUNC) return RCC_xptr(S, t);
    return t->uq;
}

/* A function type. Its parameter list holds only types. */
static RCC_Type *RCC_xfunc(RCC_State *S, RCC_Type *ret, RCC_Field *params, int variadic, int fq, int noexc) {
    RCC_Type k = RCC_xkey(RCC_FUNC), *t;
    RCC_Field **pf, *f;
    RCC_Field small[24];
    int n = 0;
    k.base = ret;
    k.variadic = (uint8_t)variadic;
    k.fq = (uint8_t)fq;
    k.scoped = (uint8_t)noexc;
    k.dep = ret->dep;
    pf = &k.params;
    for (; params; params = params->next) {
        f = n < 24 ? &small[n] : RCC_alloc(S, &S->tmp, sizeof *f);
        n++;
        memset(f, 0, sizeof *f);
        f->bitw = -1;
        f->ty = params->ty->ref ? params->ty : params->ty->uq;
        f->pack = params->pack;
        if (f->ty->dep || f->pack) k.dep = 1;
        *pf = f;
        pf = &f->next;
    }
    t = RCC_xintern(S, &k);
    if (t->params == k.params && k.params) { /* new: make the list permanent */
        pf = &t->params;
        for (f = k.params; f; f = f->next) {
            *pf = RCC_alloc(S, &S->perm, sizeof **pf);
            **pf = *f;
            pf = &(*pf)->next;
        }
    }
    return t;
}

static RCC_Type *RCC_xmemptr(RCC_State *S, RCC_Type *cls, RCC_Type *t) {
    RCC_Type k = RCC_xkey(t->kind == RCC_FUNC ? RCC_STRUCT : S->longsize == 8 ? RCC_LONG : RCC_LLONG);
    k.xk = RCC_XK_MEMPTR;
    k.cls = cls->uq;
    k.base = t;
    k.dep = cls->dep | t->dep;
    if (t->kind == RCC_FUNC) k.rec = S->x->t_pmf->rec;
    return RCC_xintern(S, &k);
}

static RCC_Type *RCC_xdeptype(RCC_State *S, int xk) {
    RCC_Type k = RCC_xkey(RCC_DEPENDENT);
    k.xk = (uint8_t)xk;
    k.dep = 1;
    return RCC_xintern(S, &k);
}

static RCC_Type *RCC_xparmtype(RCC_State *S, int idx, int pack) {
    RCC_Type k = RCC_xkey(RCC_DEPENDENT);
    k.xk = RCC_XK_PARAM;
    k.dep = 1;
    k.idx = idx;
    k.pack = (uint8_t)pack;
    return RCC_xintern(S, &k);
}

/* A class template (or template parameter) applied to arguments that depend on parameters. */
static RCC_Type *RCC_xtid(RCC_State *S, RCC_Decl *d, int idx, RCC_Targ *args, int n) {
    RCC_Type k = RCC_xkey(RCC_DEPENDENT);
    k.xk = d ? RCC_XK_TID : RCC_XK_TTPARAM;
    k.dep = 1;
    k.td = d;
    k.idx = idx;
    k.args = args;
    k.nargs = n;
    return RCC_xintern(S, &k);
}

static RCC_Type *RCC_xdepname(RCC_State *S, RCC_Type *cls, RCC_Sym *y, RCC_Targ *args, int n) {
    RCC_Type k = RCC_xkey(RCC_DEPENDENT);
    k.xk = RCC_XK_DEPNAME;
    k.dep = 1;
    k.cls = cls->uq;
    k.nm = y;
    k.args = args;
    k.nargs = n;
    return RCC_xintern(S, &k);
}

/* ---- questions about types ---- */

static int RCC_xcat(const RCC_Type *t) {
    if (t->dep || t->kind == RCC_DEPENDENT) return RCC_C_OTHER;
    if (t->ref) return RCC_C_REF;
    if (t->xk == RCC_XK_MEMPTR) return RCC_C_MEMPTR;
    if (t->xk == RCC_XK_VEC) return RCC_C_OTHER;
    if (t->xk == RCC_XK_NULLPTR) return RCC_C_NULL;
    if (t->xk == RCC_XK_INFO) return RCC_C_INFO;
    if (t->isenum) return RCC_C_ENUM;
    if (t->xk >= RCC_XK_AUTO) return RCC_C_OTHER;
    if (t->kind == RCC_VOID) return RCC_C_VOID;
    if (t->kind <= RCC_ULLONG) return RCC_C_INT;
    if (t->kind <= RCC_LDOUBLE) return RCC_C_FLOAT;
    if (t->kind == RCC_PTR) return RCC_C_PTR;
    if (t->kind == RCC_ARRAY) return RCC_C_ARRAY;
    if (t->kind == RCC_FUNC) return RCC_C_FUNC;
    return RCC_C_CLASS;
}

static int RCC_xisclass(const RCC_Type *t) { return (t->kind == RCC_STRUCT || t->kind == RCC_UNION) && !t->xk && t->rec->cls; }
static int RCC_xisarith(const RCC_Type *t) { int c = RCC_xcat(t); return c == RCC_C_INT || c == RCC_C_FLOAT; }
static int RCC_xisint(const RCC_Type *t) { return RCC_xcat(t) == RCC_C_INT; }
static int RCC_xisptr(const RCC_Type *t) { return t->kind == RCC_PTR && !t->ref && t->xk != RCC_XK_NULLPTR && t->xk != RCC_XK_INFO; }
static int RCC_xispmf(const RCC_Type *t) { return t->xk == RCC_XK_MEMPTR && t->base->kind == RCC_FUNC; }
static RCC_Cls *RCC_xclsof(const RCC_Type *t) { return RCC_xisclass(t) ? t->rec->cls : NULL; }

/* ---- names of types, for messages ---- */


static void RCC_xargnames(RCC_State *S, RCC_Buf *b, const RCC_Targ *a, int n, int first) {
    for (; n--; a++) {
        if (a->k == RCC_A_PACK) { RCC_xargnames(S, b, a->pack, a->n, first); if (a->n) first = 0; continue; }
        if (!first) RCC_puts(S, b, ", ");
        first = 0;
        if (a->k == RCC_A_TYPE) RCC_xtyname(S, b, a->ty);
        else if (a->k == RCC_A_VAL) {
            if (a->ty && a->ty->kind == RCC_BOOL) RCC_puts(S, b, a->v ? "true" : "false");
            else RCC_puts(S, b, RCC_fmt(S, "%lld", (long long)a->v));
        } else if (a->k == RCC_A_ADDR) RCC_puts(S, b, a->d && a->d->name ? RCC_fmt(S, "&%s", a->d->name->name) : "0");
        else if (a->k == RCC_A_TMPL) RCC_puts(S, b, a->d ? a->d->name->name : "?");
        else RCC_puts(S, b, a->key ? a->key->name : a->v >= 0 ? RCC_fmt(S, "0d", (int)a->v) : "?");
        if (a->exp) RCC_puts(S, b, "...");
    }
}

static void RCC_xscpname(RCC_State *S, RCC_Buf *b, const RCC_Scp *s) {
    if (!s || !s->up) return;
    if (s->kind == RCC_S_TPARM) { RCC_xscpname(S, b, s->up); return; }
    if (s->kind == RCC_S_CLASS) RCC_xtyname(S, b, s->cls->ty);
    else {
        RCC_xscpname(S, b, s->up);
        RCC_puts(S, b, s->name ? s->name->name : "(anonymous namespace)");
    }
    RCC_puts(S, b, "::");
}

static void RCC_xdeclname(RCC_State *S, RCC_Buf *b, const RCC_Decl *d) {
    if (d->from && d->from->d->name == S->x->y_cplx) { RCC_puts(S, b, "__complex__ "); RCC_xtyname(S, b, d->targs->ty); return; }
    if (d->from && d->from->d->name == S->x->y_wide && d->ty && RCC_xisclass(d->ty)) { RCC_puts(S, b, d->targs->v ? "__int128" : "unsigned __int128"); return; }
    RCC_xscpname(S, b, d->sc);
    if (d->sp == RCC_SP_DTOR) RCC_puts(S, b, "~");
    if ((d->sp == RCC_SP_DTOR || d->sp == RCC_SP_CTOR) && d->sc && d->sc->cls) RCC_puts(S, b, d->sc->cls->d && d->sc->cls->d->name ? d->sc->cls->d->name->name : "(unnamed)");
    else if (d->sp == RCC_SP_CONV) { RCC_puts(S, b, "operator "); RCC_xtyname(S, b, d->ty->base); }
    else RCC_puts(S, b, d->name ? d->name->name : "(unnamed)");
    if (S->x->pretty && d->from) {
        int i;
        if (d->kind == RCC_D_FUNC) return;
        for (i = 0; i < d->from->np; i++) { RCC_puts(S, b, i ? ", " : "<"); RCC_puts(S, b, d->from->p[i].name ? d->from->p[i].name->name : "<anonymous>"); if (d->from->p[i].pack) RCC_puts(S, b, " ..."); }
        RCC_puts(S, b, ">");
        return;
    }
    if (d->targs || d->from) { RCC_puts(S, b, "<"); RCC_xargnames(S, b, d->targs, d->ntargs, 1); RCC_puts(S, b, ">"); }
}

static void RCC_xptrname(RCC_State *S, RCC_Buf *b, const RCC_Type *t) { /* the pointers and references around a type */
    if (t->kind != RCC_PTR || t->xk) return;
    RCC_xptrname(S, b, t->base);
    RCC_puts(S, b, t->ref == 1 ? "&" : t->ref ? "&&" : "*");
    if (t->quals & RCC_CONST) RCC_puts(S, b, " const");
}

static void RCC_xtyname(RCC_State *S, RCC_Buf *b, const RCC_Type *t) {
    static const char *const names[] = {"void", "bool", "char", "signed char", "unsigned char", "short int", "short unsigned int", "int", "unsigned int",
                                        "long int", "long unsigned int", "long long int", "long long unsigned int", "float", "double", "long double"};
    const RCC_Field *p;
    if (b->n > 1500) return;
    if (t->quals & RCC_CONST && t->kind != RCC_PTR) RCC_puts(S, b, "const ");
    if (t->quals & RCC_VOLATILE && t->kind != RCC_PTR) RCC_puts(S, b, "volatile ");
    if (t->xk == RCC_XK_MEMPTR) { RCC_xtyname(S, b, t->base); RCC_puts(S, b, " "); RCC_xtyname(S, b, t->cls); RCC_puts(S, b, "::*"); return; }
    if (t->xk == RCC_XK_VEC) { RCC_puts(S, b, RCC_fmt(S, "__vector(%d) ", (int)t->len)); RCC_xtyname(S, b, t->base); return; }
    if (t->xk && t->kind != RCC_DEPENDENT) {
        static const char *const xn[] = {"", "wchar_t", "char16_t", "char32_t", "char8_t", "__float128", "std::meta::info", "std::nullptr_t"};
        RCC_puts(S, b, xn[t->xk]);
    } else if (t->td && (t->isenum || RCC_isrec(t)) && t->kind != RCC_DEPENDENT) {
        RCC_xdeclname(S, b, t->td);
    } else if (t->kind == RCC_DEPENDENT) {
        switch (t->xk) {
        case RCC_XK_AUTO: RCC_puts(S, b, "auto"); break;
        case RCC_XK_DECLAUTO: RCC_puts(S, b, "decltype(auto)"); break;
        case RCC_XK_OVL: RCC_puts(S, b, "<overloaded function>"); break;
        case RCC_XK_BRACE: RCC_puts(S, b, "<braced initializer>"); break;
        case RCC_XK_PARAM: if (S->x->pretty && S->x->pretty != (void *)S->x && t->idx < S->x->pretty->np && S->x->pretty->p[t->idx].name) { RCC_puts(S, b, S->x->pretty->p[t->idx].name->name); break; } RCC_puts(S, b, RCC_fmt(S, "T%d", t->idx)); break;
        case RCC_XK_DEPNAME: RCC_puts(S, b, "typename "); RCC_xtyname(S, b, t->cls); RCC_puts(S, b, "::"); RCC_puts(S, b, t->nm->name); if (t->nargs) { RCC_puts(S, b, "<"); RCC_xargnames(S, b, t->args, t->nargs, 1); RCC_puts(S, b, ">"); } break;
        case RCC_XK_TID: RCC_xdeclname(S, b, t->td); RCC_puts(S, b, "<"); RCC_xargnames(S, b, t->args, t->nargs, 1); RCC_puts(S, b, ">"); break;
        default: RCC_puts(S, b, "<dependent type>");
        }
    } else if (t->kind <= RCC_LDOUBLE) {
        RCC_puts(S, b, names[t->kind]);
    } else if (t->kind == RCC_PTR || t->kind == RCC_ARRAY || t->kind == RCC_FUNC) {
        const RCC_Type *u = t;
        while (u->kind == RCC_PTR && !u->xk) u = u->base;
        if (u->kind != RCC_ARRAY && u->kind != RCC_FUNC) { RCC_xtyname(S, b, u); RCC_xptrname(S, b, t); return; }
        RCC_xtyname(S, b, u->base);
        if (u != t || u->kind == RCC_ARRAY) RCC_puts(S, b, " ");
        if (u != t) { RCC_puts(S, b, "("); RCC_xptrname(S, b, t); RCC_puts(S, b, ")"); }
        t = u;
        if (t->kind == RCC_ARRAY) { RCC_puts(S, b, t->len < 0 ? "[]" : RCC_fmt(S, "[%lld]", (long long)t->len)); return; }
        RCC_puts(S, b, "(");
        for (p = t->params; p; p = p->next) { RCC_xtyname(S, b, p->ty); if (p->next || t->variadic) RCC_puts(S, b, ", "); }
        RCC_puts(S, b, t->variadic ? "...)" : ")");
        if (t->fq & RCC_CONST) RCC_puts(S, b, " const");
    } else {
        RCC_puts(S, b, "(unnamed class)");
    }
}

/* The name of a type or declaration as a temporary string. */
static const char *RCC_xtystr(RCC_State *S, const RCC_Type *t) {
    RCC_Buf b = {0};
    char *s;
    if (S->x->soft) return ""; /* nobody will read it */
    RCC_xtyname(S, &b, t);
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n);
    free(b.p);
    return s;
}

static const char *RCC_xdeclstr(RCC_State *S, const RCC_Decl *d) {
    RCC_Buf b = {0};
    const RCC_Field *p;
    char *s;
    if (S->x->soft) return "";
    RCC_xdeclname(S, &b, d);
    if (d->ty && d->ty->kind == RCC_FUNC) {
        RCC_puts(S, &b, "(");
        for (p = d->ty->params; p; p = p->next) { RCC_xtyname(S, &b, p->ty); if (p->next) RCC_puts(S, &b, ", "); }
        RCC_puts(S, &b, ")");
        if (d->ty->fq & RCC_CONST) RCC_puts(S, &b, " const");
    }
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n);
    free(b.p);
    return s;
}
