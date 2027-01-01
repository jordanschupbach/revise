/* Link names, as the Itanium C++ ABI defines them. */



static void RCC_mgs(RCC_State *S, RCC_Mg *m, const char *s) { RCC_puts(S, &m->b, s); }

static void RCC_mgseq(RCC_State *S, RCC_Mg *m, const char *pre, int i) { /* S_, S0_, ... or T_, T0_, ... */
    char b[16];
    int n = 15;
    RCC_mgs(S, m, pre);
    b[n] = 0;
    if (i--) {
        do { b[--n] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[i % (*pre == 'S' ? 36 : 10)]; i /= *pre == 'S' ? 36 : 10; } while (i);
        RCC_mgs(S, m, b + n);
    }
    RCC_mgs(S, m, "_");
}

/* Writes a reference to an earlier component, if p was one. */
static int RCC_mgsub(RCC_State *S, RCC_Mg *m, const void *p) {
    int i;
    for (i = 0; i < m->nsub; i++) if (m->sub[i] == p) { RCC_mgseq(S, m, "S", i); return 1; }
    return 0;
}
static void RCC_mgadd(RCC_Mg *m, const void *p) { if (m->nsub < 256) m->sub[m->nsub++] = p; }

static void RCC_mgname(RCC_State *S, RCC_Mg *m, const RCC_Sym *y) { RCC_mgs(S, m, RCC_fmt(S, "%d%s", y->len, y->name)); }

static int RCC_mgisstd(RCC_State *S, const RCC_Scp *s) { return s == S->x->std; }

/* The scope that contributes to a name: skips extern "C" and template scopes. */
static const RCC_Scp *RCC_mgscope(const RCC_Scp *s) {
    while (s && s->kind == RCC_S_TPARM) s = s->up;
    return s;
}

static const struct { const char *name, *code; } RCC_mgops[] = {
    {"operator new", "nw"}, {"operator new[]", "na"}, {"operator delete", "dl"}, {"operator delete[]", "da"}, {"operator~", "co"},
    {"operator+", "pl"}, {"operator-", "mi"}, {"operator*", "ml"}, {"operator/", "dv"}, {"operator%", "rm"}, {"operator&", "an"},
    {"operator|", "or"}, {"operator^", "eo"}, {"operator=", "aS"}, {"operator+=", "pL"}, {"operator-=", "mI"}, {"operator*=", "mL"},
    {"operator/=", "dV"}, {"operator%=", "rM"}, {"operator&=", "aN"}, {"operator|=", "oR"}, {"operator^=", "eO"}, {"operator<<", "ls"},
    {"operator>>", "rs"}, {"operator<<=", "lS"}, {"operator>>=", "rS"}, {"operator==", "eq"}, {"operator!=", "ne"}, {"operator<", "lt"},
    {"operator>", "gt"}, {"operator<=", "le"}, {"operator>=", "ge"}, {"operator!", "nt"}, {"operator&&", "aa"}, {"operator||", "oo"},
    {"operator++", "pp"}, {"operator--", "mm"}, {"operator,", "cm"}, {"operator->*", "pm"}, {"operator->", "pt"}, {"operator()", "cl"},
    {"operator[]", "ix"}, {"operator<=>", "ss"}, {"operator co_await", "aw"}};

/* Tags. A function gets those of its return type and a variable those of its
   type, unless they show in another part of the name. */
static void RCC_xaddtag(RCC_Tags *t, const RCC_Sym *y) {
    int i, k;
    for (i = 0; i < t->n; i++) { k = strcmp(t->y[i]->name, y->name); if (!k) return; if (k > 0) break; }
    if (t->n == 8) return;
    for (k = t->n++; k > i; k--) t->y[k] = t->y[k - 1];
    t->y[i] = y;
}
static void RCC_xaddtags(RCC_Tags *t, const RCC_Tags *from) {
    int i;
    for (i = 0; from && i < from->n; i++) RCC_xaddtag(t, from->y[i]);
}
/* Is d declared in a function? */
static int RCC_mgislocal(const RCC_Decl *d) { return d->sc && d->sc->kind == RCC_S_TPARM && d->sc->infn; }

/* The attribute, before its '(' if there is one. */
static void RCC_xtags(RCC_State *S, RCC_Decl *a) {
    RCC_Tok *p = RCC_POS(S), *e = p + (p->k == '(' ? p->len : 0);
    if (!a->tags) a->tags = RCC_alloc(S, &S->perm, sizeof *a->tags);
    for (; p < e; p++) if (p->k == RCC_T_STR && p->len > 2) RCC_xaddtag(a->tags, RCC_intern(S, RCC_strn(S, p->u.s + 1, (size_t)p->len - 2)));
    S->x->hastags = 1;
}
static void RCC_xscopetags(RCC_Tags *t, const RCC_Scp *s);
static void RCC_xtypetags(RCC_Tags *t, const RCC_Type *ty);
static void RCC_xargtags(RCC_Tags *t, const RCC_Targ *a, int n) {
    for (; n > 0; n--, a++) { if (a->k == RCC_A_TYPE) RCC_xtypetags(t, a->ty); else if (a->k == RCC_A_PACK) RCC_xargtags(t, a->pack, a->n); }
}
static void RCC_xdecltags(RCC_Tags *t, const RCC_Decl *d) {
    RCC_xaddtags(t, d->tags);
    if (d->from) { RCC_xaddtags(t, d->from->d->tags); RCC_xargtags(t, d->targs, d->ntargs); }
    RCC_xscopetags(t, d->sc);
}
static void RCC_xscopetags(RCC_Tags *t, const RCC_Scp *s) {
    for (; s; s = s->up) { if (s->kind == RCC_S_CLASS) { RCC_xdecltags(t, s->cls->d); return; } RCC_xaddtags(t, s->tags); }
}
static void RCC_xtypetags(RCC_Tags *t, const RCC_Type *ty) {
    const RCC_Field *p;
    for (;; ty = ty->base) {
        if (!ty) return;
        if (ty->xk == RCC_XK_MEMPTR) RCC_xtypetags(t, ty->cls);
        if (ty->kind == RCC_FUNC) for (p = ty->params; p; p = p->next) RCC_xtypetags(t, p->ty);
        if (ty->kind != RCC_PTR && ty->kind != RCC_ARRAY && ty->kind != RCC_FUNC) break;
    }
    if ((ty->isenum || RCC_isrec(ty)) && ty->td) RCC_xdecltags(t, ty->td);
}
static void RCC_mgtags(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    RCC_Tags own, name, type;
    int i, k;
    memset(&own, 0, sizeof own);
    RCC_xaddtags(&own, d->tags);
    if (d->from) RCC_xaddtags(&own, d->from->d->tags);
    else if (d->ty && (d->kind == RCC_D_FUNC || (d->kind == RCC_D_VAR && !d->sc->infn))) {
        memset(&name, 0, sizeof name);
        memset(&type, 0, sizeof type);
        RCC_xtypetags(&type, d->kind == RCC_D_FUNC ? d->ty->base : d->ty);
        if (type.n) {
            const RCC_Field *p;
            RCC_xscopetags(&name, d->sc);
            if (d->kind == RCC_D_FUNC) for (p = d->ty->params; p; p = p->next) RCC_xtypetags(&name, p->ty);
        }
        for (i = 0; i < type.n; i++) { for (k = 0; k < name.n && name.y[k] != type.y[i]; k++) {} if (k == name.n) RCC_xaddtag(&own, type.y[i]); }
    }
    for (i = 0; i < own.n; i++) { RCC_mgs(S, m, "B"); RCC_mgname(S, m, own.y[i]); }
}

/* W1m for what belongs to the module m */
static void RCC_mgmodule(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    const RCC_Decl *p = d->from ? d->from->d : d;
    const RCC_Scp *s = p->sc;
    char b[256];
    size_t n = 0, k;
    if (!p->mod || !s || s->kind != RCC_S_NS || p->linkc) return;
    snprintf(b, sizeof b, "%.250s", S->x->mods->m[p->mod].fam->name);
    for (k = strlen(b); k; ) { /* the longest part that was used before */
        int i;
        const void *key = RCC_intern(S, RCC_fmt(S, "module %.*s", (int)k, b));
        for (i = 0; i < m->nsub && m->sub[i] != key; i++) {}
        if (i < m->nsub) { RCC_mgsub(S, m, key); n = k; break; }
        while (k && b[--k] != '.') {}
    }
    while (b[n]) {
        if (b[n] == '.') n++;
        k = strcspn(b + n, ".");
        RCC_mgs(S, m, RCC_fmt(S, "W%d%.*s", (int)k, (int)k, b + n));
        n += k;
        RCC_mgadd(m, RCC_intern(S, RCC_fmt(S, "module %.*s", (int)n, b)));
    }
}

static void RCC_mgunqual(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    if (S->x->mods) RCC_mgmodule(S, m, d);
    RCC_mgbare(S, m, d);
    if (S->x->hastags && !(d->sp >= RCC_SP_CTOR && d->sp <= RCC_SP_CONV)) RCC_mgtags(S, m, d);
}

static void RCC_mgbare(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    const char *n = d->name ? d->name->name : "";
    size_t i;
    if (m->in && (d->sp == RCC_SP_CTOR || d->sp == RCC_SP_DTOR)) { RCC_mgs(S, m, d->sp == RCC_SP_CTOR ? "C4" : "D4"); return; } /* all variants */
    if (d->sp == RCC_SP_CTOR) { RCC_mgs(S, m, d->variant == 2 ? "C2" : "C1"); return; }
    if (d->sp == RCC_SP_DTOR) { RCC_mgs(S, m, d->variant == 2 ? "D2" : d->variant == 3 ? "D0" : "D1"); return; }
    if (d->sp == RCC_SP_CONV) { RCC_mgs(S, m, "cv"); RCC_mgtype(S, m, d->from ? d->from->d->ty->base : d->ty->base); return; }
    if (!strncmp(n, "operator", 8) && !(S->cls[(uint8_t)n[8]] & RCC_C_ID)) {
        if (n[8] == '"') { RCC_mgs(S, m, RCC_fmt(S, "li%d%s", (int)strlen(n + 10), n + 10)); return; }
        for (i = 0; i < sizeof RCC_mgops / sizeof *RCC_mgops; i++)
            if (!strcmp(n, RCC_mgops[i].name)) {
                int np = 0;
                const RCC_Field *p;
                const char *c = RCC_mgops[i].code;
                if (d->ty && d->ty->kind == RCC_FUNC) for (p = d->ty->params; p; p = p->next) np++;
                if (d->ty && d->ty->kind == RCC_FUNC && np + (d->meth && !d->stat) == 1) /* the unary forms */
                    c = !strcmp(c, "pl") ? "ps" : !strcmp(c, "mi") ? "ng" : !strcmp(c, "ml") ? "de" : !strcmp(c, "an") ? "ad" : c;
                RCC_mgs(S, m, c);
                return;
            }
    }
    if (d->kind == RCC_D_TYPEDEF && RCC_xisclass(d->ty) && d->ty->rec->cls->lambda) { /* closure type */
        RCC_Decl *op = NULL;
        RCC_Look l;
        const RCC_Field *p;
        RCC_mgs(S, m, "Ul");
        memset(&l, 0, sizeof l);
        RCC_xclslook(S, d->ty->rec->cls, S->x->y_call, &l);
        if (l.fn) op = l.fn->d;
        if (op && op->ty) {
            for (p = op->ty->params; p; p = p->next) { if (p->pack) RCC_mgs(S, m, "Dp"); RCC_mgtype(S, m, p->ty); }
            if (!op->ty->params) RCC_mgs(S, m, "v");
        }
        RCC_mgs(S, m, "E");
        RCC_mgseq(S, m, "", (int)d->val);
        return;
    }
    if (!d->name || *n == '.') { RCC_mgs(S, m, "Ut"); RCC_mgseq(S, m, "", (int)d->val); return; }
    RCC_mgname(S, m, d->name);
}


/* A closure outside of functions belongs to what it initializes: <name> M */
static void RCC_mgowner(RCC_State *S, RCC_Mg *m, const RCC_Scp *s) {
    const RCC_Decl *v = s ? s->ofvar : NULL;
    if (s && s->ofmem) RCC_mgname(S, m, s->ofmem);
    else if (v && v->name) {
        if (v->is_static && !v->stat) RCC_mgs(S, m, "L");
        RCC_mgunqual(S, m, v);
        if (v->from) { RCC_mgargs(S, m, v->targs, v->ntargs); return; }
    } else return;
    RCC_mgs(S, m, "M");
}

static int RCC_mgabbr(RCC_State *S, const RCC_Decl *d, int full) { /* Sa, Ss, ... */
    const char *n;
    const RCC_Targ *a = d->targs;
    if (!d->name || !RCC_mgisstd(S, RCC_mgscope(d->sc))) return 0;
    n = d->name->name;
    if (!full) return !strcmp(n, "allocator") ? 'a' : !strcmp(n, "basic_string") ? 'b' : 0;
    if (!a || !d->ntargs || a->k != RCC_A_TYPE || a->ty != S->x->t_char) return 0;
    if (d->ntargs == 2 && a[1].k == RCC_A_TYPE && a[1].ty->td && a[1].ty->td->name && !strcmp(a[1].ty->td->name->name, "char_traits"))
        return !strcmp(n, "basic_istream") ? 'i' : !strcmp(n, "basic_ostream") ? 'o' : !strcmp(n, "basic_iostream") ? 'd' : 0;
    return d->ntargs == 3 && !strcmp(n, "basic_string") ? 's' : 0;
}

/* The template itself or a plain name, with its scope as prefix. */
static void RCC_mgtmplname(RCC_State *S, RCC_Mg *m, const RCC_Decl *d, const void *key, int nested) {
    const RCC_Scp *s = RCC_mgscope(d->sc);
    int c = RCC_mgabbr(S, d, 0);
    if (c) { char b[3] = {'S', 0, 0}; b[1] = (char)c; RCC_mgs(S, m, b); return; }
    if (RCC_mgsub(S, m, key)) return;
    if (!RCC_mgislocal(d)) {
        if (RCC_mgisstd(S, s)) RCC_mgs(S, m, "St");
        else if (s && s->up && nested) RCC_mgprefix(S, m, s);
        RCC_mgowner(S, m, d->sc);
    }
    RCC_mgunqual(S, m, d);
    RCC_mgadd(m, key);
}

static int RCC_mgnested(RCC_State *S, const RCC_Decl *d) {
    const RCC_Scp *s = RCC_mgscope(d->sc);
    if (d->sc && (d->sc->ofvar || d->sc->ofmem)) return 1;
    return s && s->up && !RCC_mgisstd(S, s);
}

/* A class or enumeration as part of a longer name. */
static void RCC_mgclass(RCC_State *S, RCC_Mg *m, const RCC_Decl *d, int nested) {
    const void *key = d->ty->uq;
    int c = d->from ? RCC_mgabbr(S, d, 1) : 0;
    if (c) { char b[3] = {'S', 0, 0}; b[1] = (char)c; RCC_mgs(S, m, b); return; }
    if (RCC_mgsub(S, m, key)) return;
    if (d->from) {
        RCC_mgtmplname(S, m, d->from->d, d->from->d, nested);
        RCC_mgargs(S, m, d->targs, d->ntargs);
        RCC_mgadd(m, key);
    } else RCC_mgtmplname(S, m, d, key, nested);
}

static void RCC_mgprefix(RCC_State *S, RCC_Mg *m, const RCC_Scp *s) {
    if (s->kind == RCC_S_CLASS) { RCC_mgclass(S, m, s->cls->d, 1); return; }
    if (RCC_mgisstd(S, s)) { RCC_mgs(S, m, "St"); return; }
    if (RCC_mgsub(S, m, s)) return;
    if (RCC_mgscope(s->up) && RCC_mgscope(s->up)->up) RCC_mgprefix(S, m, RCC_mgscope(s->up));
    if (s->name) RCC_mgname(S, m, s->name); else RCC_mgs(S, m, "12_GLOBAL__N_1");
    RCC_mgadd(m, s);
}

/* Things declared in functions: Z <function> E <name> [<discriminator>] */
static void RCC_mglocal(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    int in = m->in;
    m->in = 1;
    RCC_mgs(S, m, "Z");
    RCC_mgencoding(S, m, d->sc->infn);
    RCC_mgs(S, m, "E");
    m->in = in;
}

static void RCC_mgdiscr(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    if (d->vidx) RCC_mgs(S, m, d->vidx < 11 ? RCC_fmt(S, "_%d", d->vidx - 1) : RCC_fmt(S, "__%d_", d->vidx - 1));
}

/* The class declared in a function that d is, or that it is somewhere inside of. */
static const RCC_Decl *RCC_mglocalof(const RCC_Decl *d) {
    const RCC_Scp *s;
    while (!RCC_mgislocal(d)) {
        s = RCC_mgscope(d->sc);
        if (!s || s->kind != RCC_S_CLASS) return NULL;
        d = s->cls->d;
    }
    return d;
}

static void RCC_mgclassname(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    const RCC_Decl *lc = RCC_mglocalof(d);
    if (lc) {
        if (RCC_mgsub(S, m, d->ty->uq)) return;
        RCC_mglocal(S, m, lc);
        if (lc == d) { RCC_mgunqual(S, m, d); RCC_mgadd(m, d->ty->uq); }
        else { RCC_mgs(S, m, "N"); RCC_mgclass(S, m, d, 1); RCC_mgs(S, m, "E"); }
        RCC_mgdiscr(S, m, lc);
        return;
    }
    if (d->from && RCC_mgabbr(S, d, 1)) { RCC_mgclass(S, m, d, 1); return; }
    {
        int i;
        for (i = 0; i < m->nsub; i++) if (m->sub[i] == d->ty->uq) { RCC_mgseq(S, m, "S", i); return; }
    }
    if (RCC_mgnested(S, d)) {
        RCC_mgs(S, m, "N");
        RCC_mgclass(S, m, d, 1);
        RCC_mgs(S, m, "E");
    } else RCC_mgclass(S, m, d, 0);
}

static void RCC_mgfntype(RCC_State *S, RCC_Mg *m, const RCC_Type *t, int ret) {
    const RCC_Field *p;
    if (ret) RCC_mgtype(S, m, t->base);
    if (!t->params && !t->variadic) RCC_mgs(S, m, "v");
    for (p = t->params; p; p = p->next) {
        if (p->pack && p->ty->dep) { RCC_mgs(S, m, "Dp"); RCC_mgtype(S, m, p->ty); RCC_mgadd(m, p); }
        else RCC_mgtype(S, m, p->ty);
    }
    if (t->variadic) RCC_mgs(S, m, "z");
}

static void RCC_mgtype(RCC_State *S, RCC_Mg *m, const RCC_Type *t) {
    static const char codes[] = "vbcahstijlmxyfde";
    static const char *const xcodes[] = {"", "w", "Ds", "Di", "Du", "g", "Dm", "Dn"};
    char b[2] = {0, 0};
    if (t->ref == 0 && t->quals & (RCC_CONST | RCC_VOLATILE)) {
        if (RCC_mgsub(S, m, t)) return;
        if (t->quals & RCC_VOLATILE) RCC_mgs(S, m, "V");
        if (t->quals & RCC_CONST) RCC_mgs(S, m, "K");
        RCC_mgtype(S, m, t->uq);
        RCC_mgadd(m, t);
        return;
    }
    if (t->xk == RCC_XK_MEMPTR) {
        if (RCC_mgsub(S, m, t)) return;
        RCC_mgs(S, m, "M");
        RCC_mgtype(S, m, t->cls);
        RCC_mgtype(S, m, t->base);
        RCC_mgadd(m, t);
        return;
    }
    if (t->xk == RCC_XK_VEC) {
        if (RCC_mgsub(S, m, t)) return;
        RCC_mgs(S, m, RCC_fmt(S, "Dv%d_", (int)t->len));
        RCC_mgtype(S, m, t->base);
        RCC_mgadd(m, t);
        return;
    }
    if (t->kind != RCC_DEPENDENT && t->xk && t->xk <= RCC_XK_NULLPTR) { RCC_mgs(S, m, xcodes[t->xk]); return; }
    if (RCC_xisint128(S, t)) { RCC_mgs(S, m, t->td->targs->v ? "n" : "o"); return; }
    if (t->td && t->td->from && t->td->from->d->name == S->x->y_cplx) {
        if (RCC_mgsub(S, m, t)) return;
        RCC_mgs(S, m, "C");
        RCC_mgtype(S, m, t->td->targs->ty);
        RCC_mgadd(m, t);
        return;
    }
    if ((t->isenum || RCC_isrec(t)) && t->td && t->kind != RCC_DEPENDENT) { RCC_mgclassname(S, m, t->td); return; }
    if (t->kind == RCC_STRUCT) { RCC_mgs(S, m, "13__va_list_tag"); return; }
    if (t->kind <= RCC_LDOUBLE) {
        if (t == &S->types[RCC_LDOUBLE] && S->arch == RCC_ARM64 && S->os == RCC_LINUX) RCC_mgs(S, m, "e");
        else { b[0] = codes[t->kind]; RCC_mgs(S, m, b); }
        return;
    }
    if (RCC_mgsub(S, m, t)) return;
    switch (t->kind) {
    case RCC_PTR:
        RCC_mgs(S, m, t->ref == 1 ? "R" : t->ref ? "O" : "P");
        RCC_mgtype(S, m, t->base);
        break;
    case RCC_ARRAY:
        if (t->args) { RCC_mgs(S, m, "A"); if (t->args->v >= 0 && !t->args->key) RCC_mgseq(S, m, "T", (int)t->args->v); RCC_mgs(S, m, "_"); }
        else RCC_mgs(S, m, t->len < 0 ? "A_" : RCC_fmt(S, "A%lld_", (long long)t->len));
        RCC_mgtype(S, m, t->base);
        break;
    case RCC_FUNC:
        if (t->fq & RCC_VOLATILE) RCC_mgs(S, m, "V");
        if (t->fq & RCC_CONST) RCC_mgs(S, m, "K");
        if (t->scoped) RCC_mgs(S, m, "Do");
        RCC_mgs(S, m, "F");
        RCC_mgfntype(S, m, t, 1);
        RCC_mgs(S, m, t->fq & 4 ? "RE" : t->fq & 8 ? "OE" : "E");
        break;
    default:
        switch (t->xk) {
        case RCC_XK_PARAM: RCC_mgseq(S, m, "T", t->idx); break;
        case RCC_XK_TTPARAM:
            RCC_mgseq(S, m, "T", t->idx);
            RCC_mgadd(m, t->args);
            RCC_mgargs(S, m, t->args, t->nargs);
            break;
        case RCC_XK_TID: {
            int nest = RCC_mgnested(S, t->td);
            if (nest) RCC_mgs(S, m, "N");
            RCC_mgtmplname(S, m, t->td, t->td, 1);
            RCC_mgargs(S, m, t->args, t->nargs);
            if (nest) RCC_mgs(S, m, "E");
            break;
        }
        case RCC_XK_DEPNAME: {
            const RCC_Type *q = t->cls;
            RCC_mgs(S, m, "N");
            if (q->xk == RCC_XK_TID && !RCC_mgnested(S, q->td) && !RCC_mgsub(S, m, q)) {
                RCC_mgtmplname(S, m, q->td, q->td, 1);
                RCC_mgargs(S, m, q->args, q->nargs);
                RCC_mgadd(m, q);
            } else if (q->xk != RCC_XK_TID || RCC_mgnested(S, q->td)) {
                int n0 = (int)m->b.n;
                RCC_mgtype(S, m, q);
                if (m->b.p[n0] == 'N') { /* nested prefixes are not nested names */
                    memmove(m->b.p + n0, m->b.p + n0 + 1, m->b.n - (size_t)n0 - 1);
                    m->b.n -= 2;
                }
            }
            RCC_mgname(S, m, t->nm);
            if (t->args) { RCC_mgadd(m, t->nm); RCC_mgargs(S, m, t->args, t->nargs); }
            RCC_mgs(S, m, "E");
            break;
        }
        case RCC_XK_AUTO: RCC_mgs(S, m, "Da"); return;
        case RCC_XK_DECLAUTO: RCC_mgs(S, m, "Dc"); return;
        default: /* an expression: a name that no other template has, good enough within r++ */
            RCC_mgs(S, m, "DTu");
            RCC_mgs(S, m, t->nm ? RCC_fmt(S, "%08x", (unsigned)t->nm->hash) : "0");
            RCC_mgs(S, m, "E");
        }
    }
    RCC_mgadd(m, t);
}

static void RCC_mgint(RCC_State *S, RCC_Mg *m, const RCC_Type *t, int64_t v) {
    if (v < 0 && !RCC_isunsigned(S, t)) RCC_mgs(S, m, RCC_fmt(S, "n%llu", 0 - (unsigned long long)v));
    else RCC_mgs(S, m, RCC_fmt(S, "%llu", (unsigned long long)v));
}

/* The value of type t that is stored at off in the constant object d. */
static void RCC_mgvalue(RCC_State *S, RCC_Mg *m, RCC_Type *t, const RCC_Decl *d, int64_t off) {
    const RCC_CRel *r;
    int64_t v = 0, size = RCC_sizeof(S, t), i, end = size;
    if (t->kind == RCC_ARRAY || RCC_xisclass(t)) {
        RCC_mgs(S, m, "tl");
        RCC_mgtype(S, m, t);
        for (r = d->crel, i = 0; r; r = r->next) if (r->off >= off && r->off < off + size && r->off + 8 - off > i) i = r->off + 8 - off;
        while (end > i && !d->cbuf[off + end - 1]) end--; /* zeros at the end are left out */
        if (t->kind == RCC_ARRAY) for (i = 0; i < t->len && i * RCC_sizeof(S, t->base) < end; i++) RCC_mgvalue(S, m, t->base, d, off + i * RCC_sizeof(S, t->base));
        else {
            RCC_Field *f;
            for (f = t->rec->fields; f && f->off < end; f = f->next) {
                if (!f->name && !f->isbase) continue;
                if (RCC_xclsof(t)->isunion) { RCC_mgs(S, m, "di"); RCC_mgname(S, m, f->name); }
                if (f->bitw >= 0) {
                    uint64_t w = 0;
                    memcpy(&w, d->cbuf + off + f->off, (size_t)RCC_sizeof(S, f->ty));
                    w <<= 64 - f->bitpos - f->bitw;
                    RCC_mgs(S, m, "L");
                    RCC_mgtype(S, m, f->ty);
                    RCC_mgint(S, m, f->ty, RCC_isunsigned(S, f->ty) ? (int64_t)(w >> (64 - f->bitw)) : (int64_t)w >> (64 - f->bitw));
                    RCC_mgs(S, m, "E");
                } else RCC_mgvalue(S, m, f->ty, d, off + f->off);
                if (RCC_xclsof(t)->isunion) break;
            }
        }
        RCC_mgs(S, m, "E");
        return;
    }
    for (r = d->crel; r && r->off != off; r = r->next) {}
    if (r && r->d) {
        RCC_mgs(S, m, "adL_Z");
        RCC_mgencoding(S, m, r->d);
        RCC_mgs(S, m, "E");
        return;
    }
    memcpy(&v, d->cbuf + off, (size_t)(size > 8 ? 8 : size));
    RCC_mgs(S, m, "L");
    RCC_mgtype(S, m, t->uq);
    if (RCC_isflo(t)) for (i = (size == 16 && S->arch == RCC_X64 ? 10 : size) - 1; i >= 0; i--) RCC_mgs(S, m, RCC_fmt(S, "%02x", (unsigned)(uint8_t)d->cbuf[off + i]));
    else if (t->xk == RCC_XK_INFO) RCC_mginfo(S, m, v);
    else RCC_mgint(S, m, t, RCC_xisint(t) || t->isenum ? RCC_wrap(S, t, v) : v);
    RCC_mgs(S, m, "E");
}

static void RCC_mgargs(RCC_State *S, RCC_Mg *m, const RCC_Targ *a, int n) {
    RCC_mgs(S, m, "I");
    for (; n--; a++) {
        if (a->exp) RCC_mgs(S, m, "Dp");
        switch (a->k) {
        case RCC_A_TYPE: RCC_mgtype(S, m, a->ty); if (a->exp) RCC_mgadd(m, a); break;
        case RCC_A_VAL:
            RCC_mgs(S, m, "L");
            RCC_mgtype(S, m, a->ty);
            if (a->ty->xk == RCC_XK_INFO) RCC_mginfo(S, m, a->v);
            else if (RCC_isflo(a->ty)) RCC_mgs(S, m, RCC_fmt(S, a->ty->kind == RCC_FLOAT ? "%08llx" : "%016llx", (unsigned long long)(a->ty->kind == RCC_FLOAT ? (uint32_t)a->v : (uint64_t)a->v)));
            else if (a->ty->xk != RCC_XK_NULLPTR) RCC_mgint(S, m, a->ty, a->v);
            else RCC_mgs(S, m, "0");
            RCC_mgs(S, m, "E");
            break;
        case RCC_A_ADDR:
            if (RCC_xobjarg(a->ty)) { int cls = RCC_xisclass(a->ty); RCC_mgs(S, m, cls ? "X" : ""); RCC_mgvalue(S, m, a->ty, a->d, 0); RCC_mgs(S, m, cls ? "E" : ""); }
            else if (a->d) {
                RCC_mgs(S, m, a->ty->ref ? "L" : "XadL");
                RCC_mgs(S, m, a->d->linkc && !(a->d->sc && a->d->sc->up) ? "_Z" : "_Z");
                RCC_mgencoding(S, m, a->d);
                RCC_mgs(S, m, a->ty->ref ? "E" : "EE");
            } else { RCC_mgs(S, m, "L"); RCC_mgtype(S, m, a->ty); RCC_mgs(S, m, "0E"); }
            break;
        case RCC_A_TMPL:
            if (!a->d) { RCC_mgseq(S, m, "T", a->v < 0 ? 0 : (int)a->v); break; }
            if (RCC_mgnested(S, a->d)) { RCC_mgs(S, m, "N"); RCC_mgtmplname(S, m, a->d, a->d, 1); RCC_mgs(S, m, "E"); }
            else RCC_mgtmplname(S, m, a->d, a->d, 1);
            break;
        case RCC_A_PACK: {
            const RCC_Targ *p = a->pack;
            size_t at = m->b.n;
            RCC_mgargs(S, m, p, a->n);
            m->b.p[at] = 'J';
            break;
        }
        case RCC_A_EXPR:
            if (a->v >= 0) { RCC_mgs(S, m, a->exp ? "X" : ""); RCC_mgseq(S, m, "T", (int)a->v); if (a->exp) RCC_mgs(S, m, "E"); }
            else RCC_mgs(S, m, RCC_fmt(S, "Xu%08xE", a->key ? (unsigned)a->key->hash : 0));
            break;
        }
    }
    RCC_mgs(S, m, "E");
}

/* <name> <signature> */
static void RCC_mgencoding(RCC_State *S, RCC_Mg *m, const RCC_Decl *d) {
    const RCC_Scp *s = RCC_mgscope(d->sc);
    const RCC_Decl *pat = d->from ? d->from->d : d;
    const RCC_Type *ft = pat->ty;
    int fn = d->kind == RCC_D_FUNC, fq = fn ? d->ty->fq : 0;
    if (d->linkc && !d->from && !(s && s->kind == RCC_S_CLASS) && fn && d->name) { RCC_mgname(S, m, d->name); return; }
    if (RCC_mgislocal(d) && !d->meth) {
        RCC_mglocal(S, m, d);
        RCC_mgunqual(S, m, d);
        RCC_mgdiscr(S, m, d);
        return;
    }
    if (!fn && s && !s->up && d->name && !d->from) { RCC_mgunqual(S, m, d); return; }
    if (!fn && d->from) pat = d->from->d;
    if (s && s->up && !RCC_mgisstd(S, s)) {
        const RCC_Decl *lc = s->kind == RCC_S_CLASS ? RCC_mglocalof(s->cls->d) : NULL;
        if (lc) RCC_mglocal(S, m, lc); /* a member of a local class */
        RCC_mgs(S, m, d->xobj ? "NH" : "N");
        if (fq & RCC_VOLATILE) RCC_mgs(S, m, "V");
        if (fq & RCC_CONST) RCC_mgs(S, m, "K");
        if (fq & 4) RCC_mgs(S, m, "R");
        if (fq & 8) RCC_mgs(S, m, "O");
        RCC_mgprefix(S, m, s);
        RCC_mgunqual(S, m, d);
        if (d->from) { RCC_mgadd(m, pat); RCC_mgargs(S, m, d->targs, d->ntargs); }
        RCC_mgs(S, m, "E");
        if (lc) RCC_mgdiscr(S, m, lc);
    } else {
        if (RCC_mgisstd(S, s)) RCC_mgs(S, m, "St");
        RCC_mgunqual(S, m, d);
        if (d->from) { RCC_mgadd(m, pat); RCC_mgargs(S, m, d->targs, d->ntargs); }
    }
    if (!fn) return;
    if (d->from && ft && ft->kind == RCC_FUNC) RCC_mgfntype(S, m, ft, !(d->sp >= RCC_SP_CTOR && d->sp <= RCC_SP_CONV));
    else RCC_mgfntype(S, m, d->ty, 0);
}

static char *RCC_mgdone(RCC_State *S, RCC_Mg *m) {
    char *r;
    RCC_putz(S, &m->b, "");
    r = RCC_strn(S, m->b.p, m->b.n - 1);
    free(m->b.p);
    return r;
}

/* Numbers a closure or a class without a name. All files must agree on it, so
   it counts what looks the same in one function, variable or class. */
static void RCC_xordinal(RCC_State *S, RCC_Decl *d) {
    const RCC_Scp *s = RCC_mgscope(d->sc), *o = d->sc;
    const void *in = !o ? NULL : o->infn ? (void *)o->infn : o->ofvar ? (void *)o->ofvar : s && s->kind == RCC_S_CLASS ? s : NULL;
    RCC_Mg m;
    RCC_Name *n;
    int at = 0;
    if (!in) { d->val = ++S->x->unnamed; return; }
    d->val = 0;
    memset(&m, 0, sizeof m);
    if (o->ofmem) RCC_mgname(S, &m, o->ofmem);
    else if (in == s && d->ns && d->ns->cls && d->ns->cls->lambda) { /* made when something needs it, in any order */
        RCC_File *f;
        at = RCC_line_at(S, d->loc, &f) * 1000;
        RCC_mgs(S, &m, RCC_fmt(S, "%d", at));
    }
    RCC_mgbare(S, &m, d);
    n = RCC_xentry(S, (const RCC_Scp *)in, RCC_intern(S, RCC_mgdone(S, &m)), 1); /* not a scope, just a key */
    d->val = n->d ? n->d->val + 1 : at;
    n->d = d;
}


/* The link name of a function or variable, without the underscore of macOS. */
static const char *RCC_xmangle(RCC_State *S, RCC_Decl *d) {
    RCC_Mg m;
    const RCC_Scp *s = RCC_mgscope(d->sc);
    if (d->kind != RCC_D_FUNC && d->kind != RCC_D_VAR) return d->name->name;
    if (d->kind == RCC_D_FUNC && ((d->linkc && !d->meth) || (d->name && !strcmp(d->name->name, "main") && s && !s->up && !d->from))) return d->name->name;
    memset(&m, 0, sizeof m);
    if (d->kind == RCC_D_VAR && !d->from && !(d->mod && !d->linkc) && ((s && !s->up && !(d->sc->infn && d->sc->kind == RCC_S_TPARM)) || (d->linkc && s && s->kind == RCC_S_NS))) {
        if (S->x->hastags && !d->linkc) RCC_mgtags(S, &m, d);
        if (!m.b.n) return d->name->name;
        m.b.n = 0;
    }
    RCC_mgs(S, &m, "_Z");
    RCC_mgencoding(S, &m, d);
    return RCC_mgdone(S, &m);
}

/* The name of the object that the template argument g stands for. */
static const char *RCC_xmangleobj(RCC_State *S, const RCC_Targ *g) {
    RCC_Mg m;
    memset(&m, 0, sizeof m);
    RCC_mgs(S, &m, "_ZTAX");
    RCC_mgvalue(S, &m, g->ty, g->d, 0);
    RCC_mgs(S, &m, "E");
    return RCC_mgdone(S, &m);
}

/* Special names: "_ZTV" + type and so on. */
static const char *RCC_xmangletype(RCC_State *S, const char *pre, const RCC_Type *t) {
    RCC_Mg m;
    memset(&m, 0, sizeof m);
    RCC_mgs(S, &m, pre);
    RCC_mgtype(S, &m, t);
    return RCC_mgdone(S, &m);
}
