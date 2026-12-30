/* Access: may a member be named here? Wherever a rule is hard to apply, the
   name is let through: a missing error is better than a wrong one. */

typedef struct RCC_Friend { struct RCC_Friend *next; const RCC_Scp *sc; const RCC_Sym *y; const RCC_Cls *k; } RCC_Friend; /* everything called y in sc, or in any scope if that is NULL; or the class k */

static void RCC_xdeleted(RCC_State *S, const RCC_Decl *d, uint32_t loc) {
    if (d->from && d->from->d && !d->section) d = d->from->d;
    RCC_error(S, loc, "use of deleted function '%s'%s%s", RCC_xdeclstr(S, d), d->section ? ": " : "", d->section ? d->section : "");
}

static void RCC_xaddfriend(RCC_State *S, RCC_Cls *c, const RCC_Scp *sc, const RCC_Sym *y, const RCC_Cls *k) {
    RCC_Friend *f = RCC_alloc(S, &S->perm, sizeof *f);
    f->sc = sc;
    f->y = y;
    f->k = k;
    f->next = c->friends;
    c->friends = f;
}

static void RCC_xfriendtype(RCC_State *S, RCC_Cls *c, const RCC_Type *t) {
    const RCC_Cls *k = t && !t->ref ? RCC_xclsof(t) : NULL;
    if (k && k->d) RCC_xaddfriend(S, c, k->d->sc, k->d->name, k);
}

/* Is what is called y in sc, or the class k if that is not NULL, a friend of c? */
static int RCC_xisfriend(const RCC_Cls *c, const RCC_Scp *sc, const RCC_Sym *y, const RCC_Cls *k) {
    const RCC_Friend *f;
    for (f = c->friends; f; f = f->next) if (f->k ? f->k == k : f->y == y && (!f->sc || f->sc == sc)) return 1;
    return 0;
}

/* Is the current position in a member or friend of c? With derived set, or of
   a class derived from c, which then gives access to obj if that is not NULL. */
static int RCC_xinside(RCC_State *S, RCC_Cls *c, int derived, RCC_Type *obj) {
    const RCC_Scp *s = S->x->c.sc;
    const RCC_Decl *f = S->x->c.infn;
    int fn = 0;
    if (S->x->c.trait) return 0; /* std::is_constructible and the like ask on behalf of nobody */
    if (S->x->accy && RCC_xisfriend(c, S->x->accsc, S->x->accy, NULL)) return 1;
    if (S->x->c.fr && RCC_xisfriend(c, S->x->c.fr->sc, S->x->c.fr->name, NULL)) return 1;
    for (;;) {
        for (; s; s = s->up) {
            RCC_Cls *k = s->cls;
            if (k) {
                if (k == c || RCC_xisfriend(c, k->d->sc, k->d->name, k)) return 1;
                if (derived && obj && RCC_xclsof(obj) && RCC_xisfriend(RCC_xclsof(obj), k->d->sc, k->d->name, k)) return 1;
                if (derived && k->ty != c->ty && RCC_xbase(S, k->ty, c->ty, NULL) && (!obj || obj->uq == k->ty || RCC_xbase(S, obj, k->ty, NULL))) return 1;
            }
            if (s->infn && !f) f = s->infn;
        }
        if (!f || ++fn > 50) return 0;
        if (RCC_xisfriend(c, f->sc, f->name, NULL)) return 1;
        if (derived && f->name) { /* a friend of a derived class */
            RCC_Type *t = obj;
            if (t && RCC_xclsof(t) && t->uq != c->ty && RCC_xisfriend(RCC_xclsof(t), f->sc, f->name, NULL)) return 1;
        }
        s = f->ns ? f->ns : f->sc;
        if (f->ns && f->sc != f->ns && f->sc && f->sc->cls && f->sc->cls != f->ns->cls && RCC_xisfriend(c, f->sc->cls->d->sc, f->sc->cls->d->name, f->sc->cls)) return 1;
        f = NULL;
    }
}

/* How d is accessible as a member of c: 0 public, 1 private, 2 protected, 3 not
   at all, -1 not a member. */
static int RCC_xaccin(RCC_State *S, RCC_Cls *c, const RCC_Decl *d) {
    const RCC_Decl *g = d->from && d->kind == RCC_D_FUNC && d->from->d ? d->from->d : d;
    const RCC_Name *n;
    const RCC_Fl *f;
    int i, best = -1;
    if (d->sc == c->sc || g->sc == c->sc) return g->acc;
    n = d->name || d->sp ? RCC_xentry(S, c->sc, d->name, 0) : NULL;
    if (n && (n->d == d || n->tag == d)) return n->acc; /* from a using-declaration */
    for (f = n ? n->fn : NULL; f; f = f->next) if (f->d == d || f->d == g) return f->acc;
    for (i = 0; i < c->nbase; i++) {
        int a = RCC_xaccin(S, RCC_xclsof(c->base[i].ty), d), b = c->base[i].acc;
        if (a < 0) continue;
        a = a == 1 || a == 3 ? 3 : b == 1 ? 1 : b == 2 ? 2 : a;
        if (best < 0 || a == 0 || best == 3 || (best == 1 && a == 2)) best = a;
    }
    return best;
}

static int RCC_xaccok(RCC_State *S, RCC_Cls *c, const RCC_Decl *d, RCC_Type *obj) {
    int i, a = RCC_xaccin(S, c, d);
    const RCC_Name *n = d->name ? RCC_xentry(S, c->sc, d->name, 0) : NULL;
    if (a <= 0) return 1;
    if (a < 3 && RCC_xinside(S, c, a == 2, d->kind == RCC_D_FIELD || (d->kind == RCC_D_FUNC && !d->stat && d->meth) ? obj : NULL)) return 1;
    for (i = 0; !(n && (n->d == d || n->tag == d)) && i < c->nbase; i++) { /* as a member of an accessible base */
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        int k = c->base[i].acc;
        if (RCC_xaccin(S, b, d) < 0 || (k && !RCC_xinside(S, c, k == 2, NULL))) continue;
        if (RCC_xaccok(S, b, d, obj)) return 1;
    }
    return 0;
}

/* May the base b of c be used as such here? */
static int RCC_xbaseok(RCC_State *S, RCC_Cls *c, const RCC_Cls *b) {
    int i;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *k = RCC_xclsof(c->base[i].ty);
        int a = c->base[i].acc;
        if ((k == b || RCC_xbase(S, k->ty, b->ty, NULL)) && (!a || RCC_xinside(S, c, a == 2, NULL)) && (k == b || RCC_xbaseok(S, k, b))) return 1;
    }
    return 0;
}

static void RCC_xaccbase(RCC_State *S, const RCC_Type *d, const RCC_Type *b, uint32_t loc) {
    struct RCC_XState *x = S->x;
    RCC_Cls *c = RCC_xclsof(d);
    if (!c || !c->nonpub || x->c.dep || x->c.noacc || x->anybase || c == RCC_xclsof(b) || (RCC_insys(S, loc) && !x->soft)) return;
    if (!RCC_xbaseok(S, c, RCC_xclsof(b))) RCC_error(S, loc, "'%s' is not an accessible base of '%s'", RCC_xtystr(S, b), RCC_xtystr(S, d));
}

/* An object whose destructor is d comes into being. */
static void RCC_xusedtor(RCC_State *S, const RCC_Decl *d, uint32_t loc) {
    if (!d || !d->sc->cls) return;
    if (d->del) RCC_xdeleted(S, d, loc);
    RCC_xaccess(S, d->sc->cls, d, NULL, loc);
}

static void RCC_xaccerr(RCC_State *S, const RCC_Cls *c, const RCC_Decl *d, uint32_t loc) {
    int a = RCC_xaccin(S, (RCC_Cls *)c, d);
    RCC_error(S, loc, "'%s' is %s", RCC_xdeclstr(S, d), a == 1 ? "private" : a == 2 ? "protected" : RCC_fmt(S, "not accessible through '%s'", RCC_xtystr(S, c->ty)));
}

/* Complains unless d, looked up in c, may be used here. obj: the type of the object, if there is one. */
static void RCC_xaccess(RCC_State *S, RCC_Cls *c, const RCC_Decl *d, RCC_Type *obj, uint32_t loc) {
    struct RCC_XState *x = S->x;
    if (c && d->inherit) { while (d->inherit) d = d->inherit; c = d->sc->cls; obj = NULL; } /* as the constructor it stands for */
    if (!c || (!(d->from && d->kind == RCC_D_FUNC && d->from->d ? d->from->d->acc : d->acc) && !c->nonpub)) return;
    if (x->c.infn && (x->c.infn->dflt || x->c.infn->implicit == 1)) obj = NULL; /* works on the bases themselves */
    if (x->c.dep || x->c.noacc || c->lambda || (RCC_insys(S, loc) && !x->soft) || RCC_xaccok(S, c, d, obj)) return;
    if (x->c.defer && !x->c.trait) { /* a declaration of a member may name what is private there */
        if (x->nacc < 16) { x->acc[x->nacc].c = c; x->acc[x->nacc].d = d; x->acc[x->nacc++].loc = loc; }
        return;
    }
    RCC_xaccerr(S, c, d, loc);
}

/* The declared name is known: may it use the names in front of it? */
static void RCC_xaccdone(RCC_State *S, const RCC_Id *id, int base) {
    struct RCC_XState *x = S->x;
    int i;
    RCC_Scp *sc = x->c.sc;
    if (x->nacc > base) {
        if (id && id->sc && id->qual) x->c.sc = id->sc;
        x->accy = id ? id->y : NULL;
        x->accsc = x->c.sc;
        for (i = base; i < x->nacc; i++) if (!RCC_xaccok(S, x->acc[i].c, x->acc[i].d, NULL)) { x->nacc = base; x->accy = NULL; RCC_xaccerr(S, x->acc[i].c, x->acc[i].d, x->acc[i].loc); }
        x->accy = NULL;
        x->c.sc = sc;
        x->nacc = base;
    }
    x->c.defer = 0;
}

/* Would the special member function d of a member or base of c be usable by c? */
static int RCC_xhidden1(const RCC_Cls *c, const RCC_Cls *m, const RCC_Decl *d, int isbase) {
    return d && d->acc && m != c && !(isbase && d->acc == 2) && !RCC_xisfriend(m, c->d->sc, c->d->name, c);
}
