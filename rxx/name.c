/* Scopes and name lookup. */


static RCC_Scp *RCC_xnewscope(RCC_State *S, int kind, RCC_Scp *up, RCC_Sym *name) {
    RCC_Scp *s = RCC_alloc(S, &S->perm, sizeof *s);
    s->kind = (uint8_t)kind;
    s->up = up;
    s->name = name;
    return s;
}

/* The entry for y in scope sc itself. */
static RCC_Name *RCC_xentry(RCC_State *S, const RCC_Scp *sc, RCC_Sym *y, int create) {
    struct RCC_XState *x = S->x;
    uint32_t h = y->hash ^ (uint32_t)((uintptr_t)sc >> 5) * 0x9e3779b1u;
    RCC_Name *n, *any = NULL;
    int mod = x->mods && sc->kind == RCC_S_NS && sc->d ? RCC_xmodfam(x->mods, RCC_xmodhere(S)) : 0;
    if (x->mnames)
        for (n = x->names[h & (uint32_t)(x->mnames - 1)]; n; n = n->next)
            if (n->y == y && n->sc == sc) { if (n->mod == mod || (n->d && n->d->kind == RCC_D_NS)) return n; if (!any && (RCC_xmodsees(S, n->mod) == 2 || ((n->dexp || n->tagexp) && RCC_xmodsees(S, n->mod)))) any = n; }
    if (any && !create) return any;
    if (!create) return NULL;
    if (x->nnames >= x->mnames) {
        int i, m = x->mnames ? x->mnames * 2 : 8192;
        RCC_Name **v = RCC_xrealloc(S, NULL, (size_t)m * sizeof *v), *e, **p;
        memset(v, 0, (size_t)m * sizeof *v);
        for (i = 0; i < x->mnames; i++)
            for (n = x->names[i]; n; n = e) {
                e = n->next;
                p = &v[(n->y->hash ^ (uint32_t)((uintptr_t)n->sc >> 5) * 0x9e3779b1u) & (uint32_t)(m - 1)];
                n->next = *p;
                *p = n;
            }
        free(x->names);
        x->names = v;
        x->mnames = m;
    }
    n = RCC_alloc(S, &S->perm, sizeof *n);
    n->sc = (RCC_Scp *)sc;
    n->mod = mod;
    n->y = y;
    n->next = x->names[h & (uint32_t)(x->mnames - 1)];
    x->names[h & (uint32_t)(x->mnames - 1)] = n;
    x->nnames++;
    return n;
}

static int RCC_xisfn(const RCC_Decl *d) { return d->kind == RCC_D_FUNC || (d->kind == RCC_D_TMPL && d->tm->kind == RCC_TM_FUNC); }
static int RCC_xistag(const RCC_Decl *d) { return d->kind == RCC_D_TYPEDEF && d->ty->td == d; }

/* Do two templates take the same kinds of arguments? */
static int RCC_xsamehead(const RCC_Tmpl *a, const RCC_Tmpl *b) {
    int i;
    for (i = 0; i < a->np && i < b->np; i++) if (a->p[i].k != b->p[i].k || a->p[i].pack != b->p[i].pack) return 0;
    return a->np == b->np;
}

/* A name has one meaning in a scope, except that a class or enumeration may share it with something that is no type. */
static void RCC_xclash(RCC_State *S, const RCC_Decl *o, const RCC_Decl *d, const RCC_Sym *y) {
    if (o && o != d && !(o->ty && o->ty->dep) && !(d->ty && d->ty->dep)) RCC_error(S, S->tok.loc, "'%s' is already declared as something else", y->name);
}

/* Adds a declaration to a scope. The caller has dealt with redeclarations. */
static void RCC_xaddname(RCC_State *S, RCC_Scp *sc, RCC_Decl *d, RCC_Sym *y) {
    RCC_Name *n = RCC_xentry(S, sc, y, 1);
    const RCC_Decl *tm = n->tag && n->tag->kind == RCC_D_TMPL ? n->tag : NULL;
    if (sc->cls && sc->cls->curacc && d->sc == sc) d->acc = (uint8_t)sc->cls->curacc;
    if (RCC_xisfn(d)) {
        RCC_Fl **p = &n->fn, *f;
        RCC_xclash(S, n->d ? n->d : tm, d, y);
        for (; *p; p = &(*p)->next) {
            RCC_Decl *o = (*p)->d;
            if (o == d) return;
            if (sc->kind == RCC_S_CLASS && o->sc != sc && d->sc == sc && !o->tm == !d->tm && o->ty && d->ty && y != S->x->y_ctor && (!d->tm || RCC_xsamehead(d->tm, o->tm)) && RCC_xsamesig(o->ty, d->ty, 1) && (d->tm ? RCC_xsamecon(d->tm, o->tm) : RCC_xsamereq(d->reqtok, NULL, o->reqtok, NULL))) { (*p)->d = d; S->x->serial++; return; } /* hides one from a using-declaration */
        }
        f = RCC_alloc(S, &S->perm, sizeof *f);
        f->d = d;
        f->acc = sc->cls ? (uint8_t)sc->cls->curacc : 0;
        f->exp = S->x->exporting;
        f->pos = RCC_POS(S);
        if (f->pos < S->x->toks || f->pos >= S->x->toks + S->x->ntoks) f->pos = NULL;
        *p = f;
    } else if (RCC_xistag(d) || (d->kind == RCC_D_TMPL && d->tm->kind == RCC_TM_CLASS)) {
        if (d->kind == RCC_D_TMPL || (n->d && (n->d->kind == RCC_D_NS || (n->d->kind == RCC_D_TYPEDEF && n->d->ty->uq != d->ty->uq)))) RCC_xclash(S, n->d ? n->d : n->fn ? n->fn->d : NULL, d, y);
        n->tag = d;
        n->tagexp = S->x->exporting;
    } else {
        if (!d->twice) RCC_xclash(S, n->fn ? n->fn->d : d->kind == RCC_D_NS || (d->kind == RCC_D_TYPEDEF && n->tag && d->ty->uq != n->tag->ty) ? n->tag : tm, d, y);
        n->d = d;
        n->dexp = S->x->exporting;
    }
    S->x->serial++;
}

static RCC_Decl *RCC_xnewdecl(RCC_State *S, int kind, RCC_Sym *name, RCC_Type *ty) {
    RCC_Decl *d = RCC_newdecl(S, kind, name, ty);
    d->sc = S->x->c.sc;
    d->linkc = (uint8_t)S->x->linkc;
    if (S->x->mods) { d->foreign = (uint8_t)RCC_xforeign(S); if (!S->x->nomod) d->mod = RCC_xmodhere(S); }
    return d;
}

/* Is d called '_' and allowed to share that name with others? */
static int RCC_xnameless(RCC_State *S, const RCC_Decl *d) {
    return S->std >= 2026 && d->name->name[0] == '_' && !d->name->name[1] && (d->kind == RCC_D_LOCAL || d->kind == RCC_D_BIND || d->kind == RCC_D_FIELD || d->kind == RCC_D_PACK);
}

/* A name in the function being parsed. */
static void RCC_xbindlocal(RCC_State *S, RCC_Decl *d) {
    const RCC_Decl *o = d->name ? d->name->decl : NULL;
    d->lc = S->x->c.lc;
    /* the names in the head of a statement or function belong to the block after it, too */
    if (o && o != d && o->lc == d->lc && (o->scope == d->scope || (o->scope == d->scope - 1 && S->x->fn.bctx && S->x->fn.bctx->open && !(S->x->fn.bctx->up && S->x->fn.bctx->up->open))) && !o->tmplt && !d->tmplt) {
        if (RCC_xnameless(S, d)) d->twice = 1;
        else if ((d->kind == RCC_D_LOCAL || d->kind == RCC_D_BIND || (d->kind == RCC_D_VAR && !d->is_extern)) && (o->kind == RCC_D_LOCAL || o->kind == RCC_D_BIND || (o->kind == RCC_D_VAR && !o->is_extern)))
            RCC_error(S, d->loc ? d->loc : S->tok.loc, "'%s' is already declared in this block", d->name->name);
    }
    if (d->name) { RCC_bind(S, d->name, d, 0); S->x->serial++; }
}

static int RCC_xvisible(RCC_State *S, const RCC_Decl *d) {
    const RCC_Lctx *want = d->tmplt ? d->sc->lcur : d->lc, *c;
    if (want) for (c = S->x->c.lc; c; c = c->up) if (c->id == want->id) return 1;
    return 0;
}

static RCC_Decl *RCC_xlocal(RCC_State *S, const RCC_Sym *y) {
    int i;
    if (!y->decl) return NULL;
    if (RCC_xvisible(S, y->decl)) return y->decl;
    /* the innermost binding belongs to a function further out: look below it */
    for (i = S->nscope; i-- > 0;)
        if (S->scope[i].sym == y && !S->scope[i].kind && S->scope[i].old && RCC_xvisible(S, S->scope[i].old)) return S->scope[i].old;
    return NULL;
}

/* ---- lookup ---- */

static int RCC_xfound(const RCC_Look *l) { return l->d || l->tag || l->fn; }

static void RCC_xmerge(RCC_State *S, RCC_Look *l, const RCC_Name *n) {
    if (!n) return;
    if (n->d && n->d->twice) l->amb = 1;
    if (n->d) { if (!l->d) l->d = n->d; else if (l->d != n->d && !(l->d->kind == RCC_D_TYPEDEF && n->d->kind == RCC_D_TYPEDEF && l->d->ty == n->d->ty) && !(l->d->kind == RCC_D_NS && n->d->kind == RCC_D_NS && l->d->ns == n->d->ns)) l->amb = 1; }
    if (n->tag) { if (!l->tag) l->tag = n->tag; else if (l->tag != n->tag) l->amb = 1; }
    if (n->fn) {
        if (!l->fn) l->fn = n->fn;
        else {
            RCC_Fl *a, *b, *r;
            for (b = n->fn; b; b = b->next) {
                for (a = l->fn; a && a->d != b->d; a = a->next) {}
                if (a) continue;
                r = RCC_alloc(S, &S->tmp, sizeof *r); /* the lists are shared: add in front */
                r->d = b->d;
                r->next = l->fn;
                l->fn = r;
            }
        }
    }
}

/* The same for all modules that are visible. */
static void RCC_xmodlook(RCC_State *S, const RCC_Scp *s, const RCC_Sym *y, RCC_Look *l) {
    struct RCC_XState *x = S->x;
    uint32_t h = y->hash ^ (uint32_t)((uintptr_t)s >> 5) * 0x9e3779b1u;
    const RCC_Name *n;
    RCC_Name k;
    const RCC_Fl *f;
    int see;
    if (x->mnames) for (n = x->names[h & (uint32_t)(x->mnames - 1)]; n; n = n->next) {
        if (n->y != y || n->sc != s || !(see = n->d && n->d->kind == RCC_D_NS ? 2 : RCC_xmodsees(S, n->mod))) continue;
        if (see == 2) { RCC_xmerge(S, l, n); continue; }
        k = *n;
        if (!n->dexp) k.d = NULL;
        if (!n->tagexp) k.tag = NULL;
        for (f = n->fn, k.fn = NULL; f; f = f->next) if (f->exp) { k.fn = RCC_xfl(S, f->d, k.fn); k.fn->pos = f->pos; }
        RCC_xmerge(S, l, &k);
    }
}

/* A namespace and those that count as part of it. dirs: also using directives. */
static void RCC_xnslook(RCC_State *S, RCC_Scp *s, RCC_Sym *y, RCC_Look *l, int dirs) {
    int i;
    if (s->busy) return;
    s->busy = 1;
    if (S->x->mods && s->d) RCC_xmodlook(S, s, y, l);
    else RCC_xmerge(S, l, RCC_xentry(S, s, y, 0));
    for (i = 0; i < s->nuse; i++)
        if (s->use[i]->inl && s->use[i]->up == s) RCC_xnslook(S, s->use[i], y, l, dirs);
        else if (dirs) { /* what it declares itself hides what it uses */
            RCC_Look k;
            memset(&k, 0, sizeof k);
            RCC_xnslook(S, s->use[i], y, &k, 0);
            RCC_xnslook(S, s->use[i], y, l, !RCC_xfound(&k));
        }
    s->busy = 0;
}

static int RCC_xnsin(const RCC_Scp *s, const RCC_Scp *out) {
    for (; s; s = s->up) if (s == out) return 1;
    return 0;
}

/* The names of u, which a using directive in the scope t brings in, count as
   members of the closest scope around both: is that s? */
static void RCC_xdir(RCC_State *S, const RCC_Scp *t, RCC_Scp *u, const RCC_Scp *s, RCC_Sym *y, RCC_Look *l) {
    for (; t != s; t = t->up) if (RCC_xnsin(u, t)) break;
    if (t == s && RCC_xnsin(u, s)) RCC_xnslook(S, u, y, l, 0);
}

static void RCC_xdirs(RCC_State *S, const RCC_Scp *t, RCC_Scp *w, const RCC_Scp *s, RCC_Sym *y, RCC_Look *l) {
    int i;
    if (w->busy) return;
    w->busy = 1;
    for (i = 0; i < w->nuse; i++) {
        RCC_Scp *u = w->use[i];
        if (!(u->inl && u->up == w)) RCC_xdir(S, t, u, s, y, l);
        RCC_xdirs(S, t, u, s, y, l);
    }
    w->busy = 0;
}

/* Unqualified lookup at the level of the namespace s, from the current position. */
static void RCC_xunqns(RCC_State *S, RCC_Scp *s, RCC_Sym *y, RCC_Look *l) {
    RCC_Scp *t = S->x->c.sc;
    const RCC_Decl *d;
    RCC_xnslook(S, s, y, l, 0);
    if (!S->x->ndirs || s->kind != RCC_S_NS) return;
    while (t->kind != RCC_S_NS) t = t->up;
    for (d = RCC_xlocal(S, S->x->y_dir); d; d = d->alt) { RCC_xdir(S, t, d->ns, s, y, l); RCC_xdirs(S, t, d->ns, s, y, l); }
    for (;; t = t->up) {
        RCC_xdirs(S, t, t, s, y, l);
        if (t == s) break;
    }
}

static void RCC_xclslook(RCC_State *S, RCC_Cls *c, RCC_Sym *y, RCC_Look *l) {
    RCC_Name *n;
    int i, unq = S->x->unq;
    S->x->unq = 0; /* only for the class itself */
    if ((y == S->x->y_asg || y == S->x->y_dtor || y == S->x->y_ctor) && c->ty->rec->complete) RCC_xdeclimplicit(S, c);
    n = RCC_xentry(S, c->sc, y, 0);
    if (n && (n->d || n->tag || n->fn)) {
        l->d = n->d;
        l->tag = n->tag;
        l->fn = n->fn;
        l->cls = c;
        return;
    }
    if (y == S->x->y_ctor || y == S->x->y_dtor) return;
    for (i = 0; i < c->nbase; i++) {
        RCC_Look m;
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (!b || (unq && c->base[i].dep)) continue; /* unqualified names are not looked up in dependent bases */
        memset(&m, 0, sizeof m);
        RCC_xclslook(S, b, y, &m);
        if (!RCC_xfound(&m)) continue;
        if (!RCC_xfound(l)) *l = m;
        else if (l->d != m.d || l->tag != m.tag || (l->fn != m.fn && !(l->fn && m.fn && l->fn->d == m.fn->d))) {
            if (l->d && m.d && l->d->kind == RCC_D_TYPEDEF && m.d->kind == RCC_D_TYPEDEF && l->d->ty == m.d->ty) continue;
            if (l->d && m.d && l->d->kind == RCC_D_TYPEDEF && m.d->kind == RCC_D_TYPEDEF && l->d->implicit && m.d->implicit && l->d->ty->td->from && l->d->ty->td->from == m.d->ty->td->from) continue; /* the template */
            /* a name in a virtual base is hidden by one in a class derived from it */
            { int k, hid = 0; for (k = 0; k < l->cls->nvb; k++) hid |= RCC_xclsof(l->cls->vb[k].ty) == m.cls;
              if (hid) continue;
              for (k = 0; k < m.cls->nvb; k++) hid |= RCC_xclsof(m.cls->vb[k].ty) == l->cls;
              if (hid) { *l = m; continue; } }
            l->amb = 1;
        }
    }
}

/* Lookup in a given scope: after "X::", or in a class. */
static int RCC_xlookin(RCC_State *S, RCC_Scp *s, RCC_Sym *y, RCC_Look *l) {
    memset(l, 0, sizeof *l);
    if (s->kind == RCC_S_CLASS) {
        if (s->cls) RCC_xcomplete(S, s->cls->ty);
        RCC_xclslook(S, s->cls, y, l);
        l->in = s->cls;
    } else {
        RCC_xnslook(S, s, y, l, 0);
        if (!RCC_xfound(l)) RCC_xnslook(S, s, y, l, 1);
    }
    return RCC_xfound(l);
}

/* Is the local name d further out than some local class around this position? Returns that class. */
static RCC_Scp *RCC_xbeyond(RCC_State *S, const RCC_Decl *d) {
    RCC_Scp *s, *r, *in = NULL;
    const RCC_Lctx *want = d->tmplt ? d->sc->lcur : d->lc, *c;
    for (s = S->x->c.sc; s && s->kind != RCC_S_NS; s = s->up) {
        if (s->kind != RCC_S_CLASS || s->cls->lambda) continue;
        for (r = s; r && !r->lc; r = r->up) {}
        if (!r) break;
        for (c = r->lc; c && (!want || c->id != want->id); c = c->up) {}
        if (c) in = in ? in : s;
        else break;
    }
    return in;
}

/* The class or enumeration y, even if something else has that name too. */
static RCC_Decl *RCC_xlooktag(RCC_State *S, RCC_Sym *y) {
    RCC_Decl *d = y->decl;
    RCC_Scp *s;
    RCC_Look l;
    int i;
    for (i = S->nscope; d && i-- > 0;)
        if (S->scope[i].sym == y && !S->scope[i].kind) { if (RCC_xistag(d) && RCC_xvisible(S, d)) return d; d = S->scope[i].old; }
    for (s = S->x->c.sc; s; s = s->up) {
        if (s->kind == RCC_S_TPARM) continue;
        memset(&l, 0, sizeof l);
        if (s->kind == RCC_S_CLASS) RCC_xclslook(S, s->cls, y, &l);
        else RCC_xunqns(S, s, y, &l);
        if (l.tag) return l.tag;
        if (l.d && l.d->kind == RCC_D_TYPEDEF) return l.d;
    }
    return NULL;
}

/* Only functions declared before this position count: those that follow a
   template are not visible in it, even if it is instantiated later. */
static void RCC_xbefore(RCC_State *S, RCC_Look *l) {
    const RCC_Tok *at = RCC_POS(S);
    RCC_Fl *f, *r = NULL, **p = &r;
    if (at < S->x->toks || at >= S->x->toks + S->x->ntoks) return;
    for (f = l->fn; f && !(f->pos > at); f = f->next) {}
    if (!f) return;
    for (f = l->fn; f; f = f->next) if (!(f->pos > at)) { *p = RCC_alloc(S, &S->tmp, sizeof **p); **p = *f; p = &(*p)->next; }
    *p = NULL;
    l->fn = r;
}

/* RCC_xlookup for a name before "::", where only classes and namespaces count. */
static void RCC_xlookq(RCC_State *S, RCC_Sym *y, RCC_Look *l) {
    RCC_Scp *s;
    RCC_Look first;
    int k;
    if (!RCC_xlookup(S, y, l) || l->tag || (!l->d && !l->fn)) return;
    k = l->d ? l->d->kind : RCC_D_FUNC;
    if (k != RCC_D_VAR && k != RCC_D_LOCAL && k != RCC_D_FUNC && k != RCC_D_FIELD && k != RCC_D_ENUM && k != RCC_D_BIND && k != RCC_D_PACK) return;
    first = *l;
    for (s = S->x->c.sc; s; s = s->up) {
        if (s->kind == RCC_S_TPARM || (s->kind == RCC_S_CLASS && s->cls->lambda)) continue;
        memset(l, 0, sizeof *l);
        if (s->kind == RCC_S_CLASS) RCC_xclslook(S, s->cls, y, l); else RCC_xunqns(S, s, y, l);
        if (l->tag || (l->d && (l->d->kind == RCC_D_NS || l->d->kind == RCC_D_TYPEDEF || l->d->kind == RCC_D_TMPL))) return;
    }
    *l = first;
}

/* Lookup of an unqualified name from the current position. */
static int RCC_xlookup(RCC_State *S, RCC_Sym *y, RCC_Look *l) {
    RCC_Scp *s;
    RCC_Decl *d = RCC_xlocal(S, y);
    memset(l, 0, sizeof *l);
    if (d && S->x->c.sc->kind != RCC_S_NS && (s = RCC_xbeyond(S, d)) != NULL) { /* members of local classes come first */
        for (; s && s->kind != RCC_S_NS && !s->lc; s = s->up) if (s->kind == RCC_S_CLASS) { RCC_xclslook(S, s->cls, y, l); if (RCC_xfound(l)) return 1; }
        if (s && s->kind == RCC_S_CLASS) { RCC_xclslook(S, s->cls, y, l); if (RCC_xfound(l)) return 1; }
    }
    if (d) {
        if (d->kind == RCC_D_SET) { *l = *(RCC_Look *)(void *)d->cbuf; return 1; }
        l->local = 1;
        if (RCC_xisfn(d)) { /* a function declared in a block, with the overloads declared there */
            RCC_Fl *f = RCC_alloc(S, &S->tmp, sizeof *f);
            f->d = d;
            l->fn = f;
        } else l->d = d;
        l->amb = d->twice;
        return 1;
    }
    for (s = S->x->c.sc; s; s = s->up) {
        if (s->kind == RCC_S_TPARM) continue;
        if (s->kind == RCC_S_CLASS) {
            if (s->cls->lambda) continue;
            S->x->unq = 1;
            RCC_xclslook(S, s->cls, y, l);
            l->in = s->cls;
        } else { RCC_xunqns(S, s, y, l); RCC_xbefore(S, l); }
        if (RCC_xfound(l)) return 1;
    }
    return 0;
}

/* ---- argument-dependent lookup ---- */


static void RCC_xassocns(RCC_Assoc *a, RCC_Scp *s) {
    int i;
    while (s && s->kind == RCC_S_TPARM) s = s->up;
    while (s && s->kind == RCC_S_NS && s->inl && s->up) s = s->up;
    if (!s) return;
    for (i = 0; i < a->n; i++) if (a->s[i] == s) return;
    if (a->n < 64) a->s[a->n++] = s;
}

static RCC_Scp *RCC_xnsof(RCC_Scp *s) {
    while (s->kind != RCC_S_NS) s = s->up;
    return s;
}


static void RCC_xassoc(RCC_State *S, RCC_Assoc *a, RCC_Type *t) {
    const RCC_Field *p;
    int i;
    for (;;) {
        if (t->xk == RCC_XK_MEMPTR) RCC_xassoc(S, a, t->cls);
        if (t->xk == RCC_XK_MEMPTR || (t->kind == RCC_PTR && t->xk != RCC_XK_INFO) || t->kind == RCC_ARRAY) t = t->base;
        else break;
    }
    if (t->kind == RCC_FUNC) {
        RCC_xassoc(S, a, t->base);
        for (p = t->params; p; p = p->next) RCC_xassoc(S, a, p->ty);
        return;
    }
    if (t->isenum && t->td) { RCC_xassocns(a, RCC_xnsof(t->td->sc)); return; }
    if (t->xk == RCC_XK_INFO && S->x->std) {
        const RCC_Name *n = RCC_xentry(S, S->x->std, RCC_intern(S, "meta"), 0);
        if (n && n->d && n->d->kind == RCC_D_NS) RCC_xassocns(a, n->d->ns);
        return;
    }
    if (!RCC_xisclass(t)) return;
    t = t->uq;
    for (i = 0; i < a->nseen; i++) if (a->seen[i] == t) return;
    if (a->nseen < 64) a->seen[a->nseen++] = t;
    {
        RCC_Cls *c = t->rec->cls;
        RCC_Decl *d = c->d;
        RCC_xcomplete(S, t);
        if (c->sc->fsc) RCC_xassocns(a, c->sc->fsc);
        RCC_xassocns(a, RCC_xnsof(c->sc->up ? c->sc->up : S->x->glob));
        for (i = 0; i < c->nbase; i++) RCC_xassoc(S, a, c->base[i].ty);
        if (c->sc->up && c->sc->up->kind == RCC_S_CLASS && c->sc->up->fsc) RCC_xassocns(a, c->sc->up->fsc);
        if (d && d->targs) RCC_xassocargs(S, a, d->targs, d->ntargs);
    }
}

static void RCC_xassocargs(RCC_State *S, RCC_Assoc *a, const RCC_Targ *t, int n) {
    for (; n--; t++) {
        if (t->k == RCC_A_TYPE) RCC_xassoc(S, a, t->ty);
        else if (t->k == RCC_A_TMPL && t->d) RCC_xassocns(a, RCC_xnsof(t->d->sc));
        else if (t->k == RCC_A_PACK) RCC_xassocargs(S, a, t->pack, t->n);
    }
}
