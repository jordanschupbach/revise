/* Initialization: turns initializers into "value" nodes, which are later
   generated straight into the object. */


/* Is d the constructor that copies or moves its class bit by bit? */
static int RCC_xtrivcopy(const RCC_Decl *d) {
    const RCC_Cls *c = d->sc->cls;
    if (d->ck != 10 && d->ck != 11) return 0; /* 10: copy, 11: move */
    if (!(d->implicit || d->dflt)) return 0;
    return d->ck == 10 ? !c->ntcopy : !c->ntmove;
}

static RCC_Node *RCC_xmkctor(RCC_State *S, RCC_Type *t, RCC_Decl *d, RCC_Node *args, uint32_t loc) {
    RCC_Node *n, *a, *next, **pa;
    RCC_Field *p;
    if (d->del) RCC_xdeleted(S, d, loc);
    if (d->sc->cls) RCC_xaccess(S, d->sc->cls, d, NULL, loc);
    if (args && !args->next && RCC_xtrivcopy(d)) {
        a = RCC_xconvert(S, args, RCC_xparms(d)->ty, 0, "copy");
        n = RCC_node(S, RCC_N_CAST, t->uq, a, NULL);
        n->loc = loc;
        return n;
    }
    if (!RCC_xnothrowfn(S, d)) S->x->c.throws = 1;
    n = RCC_node(S, RCC_N_XCTOR, t->uq, NULL, NULL);
    n->loc = loc;
    n->u.d = d;
    pa = &n->b;
    p = RCC_xparms(d);
    for (a = args; a; a = next) {
        next = a->next;
        a->next = NULL;
        if (p) { a = RCC_xarg(S, a, p->ty); p = p->next; }
        else a = RCC_xdotsarg(S, a);
        if (a->next) { RCC_Node *b = RCC_alloc(S, &S->tmp, sizeof *b); *b = *a; a = b; }
        *pa = a;
        a->next = NULL;
        pa = &a->next;
    }
    for (; p; p = p->next) {
        if (!p->def) RCC_error(S, loc, "too few arguments for '%s'", RCC_xdeclstr(S, d));
        a = RCC_xarg(S, RCC_xdefarg(S, d, p, loc), p->ty);
        *pa = a;
        a->next = NULL;
        pa = &a->next;
    }
    if (S->f) S->f->hascall = 1;
    return d->imm ? RCC_ximmediate(S, n, loc) : n;
}

static RCC_Decl *RCC_xpickctor(RCC_State *S, RCC_Type *t, RCC_Node *args, int fl, uint32_t loc) {
    RCC_Fl *f = RCC_xctors(S, t);
    RCC_CandIn small[64], *in = small;
    RCC_Node *a;
    RCC_Decl *d;
    int n = 0, cnt = 0, why = 0;
    RCC_Fl *g;
    for (g = f; g; g = g->next) cnt++;
    if (cnt > 64) in = RCC_alloc(S, &S->tmp, (size_t)cnt * sizeof *in);
    cnt = 0;
    for (a = args; a; a = a->next) n++;
    for (g = f; g; g = g->next) {
        if (g->d->expl && !(fl & (RCC_I_DIRECT | RCC_I_LIST)) && !g->d->tm) continue;
        in[cnt].d = g->d;
        in[cnt++].obj = NULL;
    }
    d = RCC_xbest(S, in, cnt, NULL, 0, args, n, (fl & (RCC_I_NOUSER | RCC_I_LIST)) | (fl & (RCC_I_DIRECT | RCC_I_LIST) ? 0 : RCC_I_NOEXPL), loc, &why);
    if (!d) RCC_xnomatch(S, why, t->td && t->td->name ? t->td->name->name : "constructor", in, cnt, args, loc);
    if (d->expl && !(fl & RCC_I_DIRECT)) RCC_error(S, loc, "'%s' is explicit", RCC_xdeclstr(S, d));
    return d;
}

/* T(): zero, then the default constructor if there is work for it. */
static RCC_Node *RCC_xvalueinit(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Node *n;
    t = RCC_xuq(S, t);
    if (t->ref) RCC_error(S, loc, "a reference must be initialized");
    if (RCC_xisclass(t)) {
        RCC_Cls *c = RCC_xclsof(t);
        RCC_Decl *d;
        if (!RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
        d = RCC_xpickctor(S, t, NULL, RCC_I_DIRECT, loc);
        if (d->ck == 9 && (d->implicit || d->dflt) && !c->ntdef) { /* trivial */
            if (d->del) RCC_xdeleted(S, d, loc);
            return RCC_node(S, RCC_N_XZERO, t, NULL, NULL);
        }
        n = RCC_xmkctor(S, t, d, NULL, loc);
        n->sub = (uint8_t)(d->implicit || (d->dflt && d->inclass));
        return n;
    }
    if (t->kind == RCC_ARRAY) {
        if (!RCC_xisclass(t->base) && t->base->kind != RCC_ARRAY) return RCC_node(S, RCC_N_XZERO, t, NULL, NULL);
        n = RCC_xvalueinit(S, t->base, loc);
        if (n->op == RCC_N_XZERO) return RCC_node(S, RCC_N_XZERO, t, NULL, NULL);
        return RCC_node(S, RCC_N_XVEC, t, NULL, n);
    }
    if (t->xk == RCC_XK_VEC) return RCC_node(S, RCC_N_XZERO, t, NULL, NULL);
    if (t->xk == RCC_XK_MEMPTR) return t->kind == RCC_STRUCT ? RCC_node(S, RCC_N_XZERO, t, NULL, NULL) : RCC_num(S, t, -1);
    if (t->kind == RCC_VOID) { n = RCC_num(S, RCC_INT_T(S), 0); return RCC_node(S, RCC_N_CAST, t, n, NULL); }
    if (RCC_isflo(t)) return RCC_flt(S, t, 0);
    return RCC_num(S, t, 0);
}

/* Initializes a t from arguments in parentheses, or after '='. */
/* T(n), if only an explicit conversion function of n's class makes a T. */
static RCC_Node *RCC_xexplconv(RCC_State *S, RCC_Type *t, RCC_Node *n, uint32_t loc) {
    RCC_Decl *v[64];
    RCC_CandIn in[128];
    RCC_Fl *g;
    int i, why, cnt = 0, m = RCC_xcomplete(S, n->ty) ? RCC_xconvfns(S, RCC_xclsof(n->ty), v, 0, 64) : 0;
    for (i = 0; i < m && !(v[i]->expl && !v[i]->tm && RCC_xnoref(v[i]->ty->base)->uq == t && !(RCC_xcv(n->ty) & ~v[i]->ty->fq & 3)); i++) {}
    if (i >= m) return NULL;
    for (g = RCC_xctors(S, t); g; g = g->next) if (cnt < 128) { in[cnt].d = g->d; in[cnt++].obj = NULL; }
    if (cnt && RCC_xbest(S, in, cnt, NULL, 0, n, 1, 0, loc, &why)) return NULL;
    n = RCC_xapplyconv(S, v[i], n, t, loc);
    return RCC_xvc(n) ? RCC_xconvert(S, n, t, 0, "initialization") : n;
}

/* Does t(args) give the members of an aggregate their values? */
static int RCC_xparenagg(RCC_State *S, RCC_Type *t, RCC_Node *args) {
    RCC_Ics c;
    if (S->std < 2020 || !args) return 0;
    if (t->kind == RCC_ARRAY) return args->next || args->op == RCC_N_XBRACE || args->ty->kind != RCC_ARRAY || args->ty->uq->base != t->base;
    if (!RCC_xisagg(S, t) || !RCC_xelems(t)) return 0;
    if (args->next) return 1;
    if (args->op == RCC_N_XBRACE) return !(RCC_xelemcount(args) == 1 && args->b->ty->uq == t);
    memset(&c, 0, sizeof c); /* maybe it is a t, or can be converted to one */
    RCC_xics(S, args, RCC_xref(S, RCC_xqual(S, t, RCC_CONST), 1), 0, &c);
    return c.rank == RCC_CV_NO;
}

static int RCC_xelems(const RCC_Type *t) {
    const RCC_Field *f;
    for (f = t->rec->fields; f && !(f->name || f->isbase || f->bitw < 0); f = f->next) {}
    return f != NULL;
}

static RCC_Node *RCC_xaggparen(RCC_State *S, RCC_Type *t, RCC_Node *args, uint32_t loc) {
    RCC_Agg g;
    RCC_Node *n;
    if (t->kind == RCC_ARRAY && t->len < 0) t = RCC_xarray(S, t->base, RCC_xcount(args), NULL);
    n = RCC_node(S, RCC_N_XAGG, t, NULL, NULL);
    n->loc = loc;
    memset(&g, 0, sizeof g);
    g.tail = &n->b;
    g.paren = 1;
    g.at = loc;
    RCC_xaggr(S, &g, t, 0, &args, loc);
    if (args) RCC_error(S, args->loc, "too many initializers for '%s'", RCC_xtystr(S, t));
    n->sub = (uint8_t)g.holes;
    n->c = g.self;
    return n;
}

static RCC_Node *RCC_xconstruct(RCC_State *S, RCC_Type *t, RCC_Node *args, int fl, uint32_t loc) {
    RCC_Node *a;
    if (t->dep) { a = RCC_xdepnode(S); a->ty = t; return a; }
    for (a = args; a; a = a->next) if (RCC_xisdep(a) && a->op != RCC_N_XOVL && a->op != RCC_N_XBRACE) { a = RCC_xdepnode(S); a->ty = t; return a; }
    if (!t->ref) t = RCC_xuq(S, t);
    if (!args) return RCC_xvalueinit(S, t, loc);
    if (t->ref && args->next && S->std >= 2020) args = RCC_xconstruct(S, RCC_xuq(S, t->base), args, fl, loc);
    if (t->kind == RCC_ARRAY && !args->next && args->op != RCC_N_XBRACE) {
        if ((a = RCC_xstrinit(S, t, args)) != NULL) return a;
        if (args->ty->uq == t) return RCC_node(S, RCC_N_CAST, t, args, NULL);
    }
    if (RCC_xisclass(t)) {
        if (!RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
        if (RCC_xclsof(t)->abstract) RCC_error(S, loc, "'%s' is an abstract class", RCC_xtystr(S, t));
        if (!args->next && args->op != RCC_N_XBRACE && args->op != RCC_N_XOVL && args->ty->uq == t && !RCC_xvc(args)) return args;
        if (fl & RCC_I_DIRECT && RCC_xparenagg(S, t, args)) {
            RCC_Ics c;
            memset(&c, 0, sizeof c);
            if (!args->next && args->op == RCC_N_XBRACE) RCC_xics(S, args, t, 0, &c);
            return c.rank == RCC_CV_NO || args->next || args->op != RCC_N_XBRACE ? RCC_xaggparen(S, t, args, loc) : RCC_xbraceinit(S, t, args, RCC_I_LIST, loc); /* T({x, y}) copies a T */
        }
        if (!args->next && fl & RCC_I_DIRECT && RCC_xisclass(args->ty) && args->ty->uq != t && (a = RCC_xexplconv(S, t, args, loc)) != NULL) return a;
        {
            RCC_Decl *d = RCC_xpickctor(S, t, args, fl, loc);
            return RCC_xmkctor(S, t, d, args, loc);
        }
    }
    if (t->kind == RCC_ARRAY && fl & RCC_I_DIRECT && RCC_xparenagg(S, t, args)) return RCC_xaggparen(S, t, args, loc);
    if (args->next) RCC_error(S, loc, "too many initializers for '%s'", RCC_xtystr(S, t));
    return RCC_xconvert(S, args, t, fl, "initialization");
}

/* ---- aggregates ---- */


static void RCC_xelt(RCC_State *S, RCC_Agg *g, RCC_Node *v, RCC_Type *t, int64_t off, RCC_Field *bf) {
    RCC_Node *n;
    if (t->ref) { v = RCC_xaddr(S, v, t); }
    n = RCC_node(S, RCC_N_XELT, t, v, NULL);
    n->u.i = off;
    if (bf && bf->bitw >= 0) { n->sub = 1; n->c = (RCC_Node *)(void *)bf; }
    *g->tail = n;
    g->tail = &n->next;
}

static int RCC_xisagg(RCC_State *S, RCC_Type *t) {
    if (t->kind == RCC_ARRAY) return 1;
    return RCC_xisclass(t) && RCC_xcomplete(S, t) && RCC_xclsof(t)->isagg;
}

static int RCC_xischar(const RCC_Type *t) { return (t->kind >= RCC_CHAR && t->kind <= RCC_UCHAR) || (t->xk >= RCC_XK_WCHAR && t->xk <= RCC_XK_CHAR8); }

/* A string literal initializing an array of characters. */
static RCC_Node *RCC_xstrinit(RCC_State *S, RCC_Type *t, RCC_Node *e) {
    RCC_Type *a = e->ty;
    RCC_LSym *y;
    int64_t w, n;
    char *p;
    if (t->kind != RCC_ARRAY || a->kind != RCC_ARRAY || e->op != RCC_N_VAR || e->u.d->name || !RCC_xischar(t->base) || !e->u.d->link) return NULL;
    if (t->base->xk != a->base->xk && !(t->base->kind <= RCC_UCHAR && a->base->kind <= RCC_UCHAR)) return NULL;
    if (t->len < 0) { e = RCC_node(S, RCC_N_CAST, RCC_xarray(S, t->base, a->len, NULL), e, NULL); return e; }
    if (a->len > t->len) RCC_error(S, e->loc, "string literal is too long");
    if (a->len == t->len) { RCC_Node *r = RCC_node(S, RCC_N_CAST, t, e, NULL); return r; }
    w = RCC_sizeof(S, t->base);
    n = t->len * w;
    p = RCC_alloc(S, &S->tmp, (size_t)n);
    y = &S->lsym[e->u.d->link - 1];
    memcpy(p, S->sec[y->sec].d.p + y->val, (size_t)(a->len * w));
    { RCC_Decl *d = RCC_newdecl(S, RCC_D_VAR, NULL, t);
      d->link = RCC_blob(S, RCC_RODATA, p, (size_t)n, (int)w) + 1;
      e = RCC_node(S, RCC_N_VAR, t, NULL, NULL);
      e->u.d = d; }
    return RCC_node(S, RCC_N_CAST, t, e, NULL);
}


static void RCC_xaggelem(RCC_State *S, RCC_Agg *g, RCC_Type *t, int64_t off, RCC_Field *bf, RCC_Node **cur, uint32_t loc) {
    RCC_Node *e = *cur, *s;
    if (e->op == RCC_N_XBRACE) {
        *cur = e->next;
        e->next = NULL;
        RCC_xelt(S, g, RCC_xbraceinit(S, t, e, RCC_I_LIST, loc), t, off, bf);
        return;
    }
    if (!t->ref && (s = RCC_xstrinit(S, t, e)) != NULL) { *cur = e->next; RCC_xelt(S, g, s, t, off, bf); return; }
    if (!t->ref && !g->paren && RCC_xisagg(S, t)) {
        RCC_Ics c;
        memset(&c, 0, sizeof c);
        c.rank = RCC_CV_NO;
        if (t->kind != RCC_ARRAY) RCC_xics(S, e, t, 0, &c);
        if (c.rank == RCC_CV_NO) { RCC_xaggr(S, g, t, off, cur, loc); return; } /* braces left out */
    }
    *cur = e->next;
    e->next = NULL;
    if (!t->ref && !g->paren && RCC_xnarrows(S, e, t)) RCC_error(S, e->loc, "narrowing conversion from '%s' to '%s' in a braced list", RCC_xtystr(S, e->ty), RCC_xtystr(S, t));
    RCC_xelt(S, g, RCC_xconvert(S, e, t, 0, "initialization"), t, off, bf);
}

/* What an element without an initializer gets; plain ones are cleared together. */
static void RCC_xaggrest(RCC_State *S, RCC_Agg *g, RCC_Type *t, int64_t off, uint32_t loc) {
    RCC_Node *v;
    RCC_Type *el = t;
    int64_t i;
    if (t->ref) RCC_error(S, loc, "a reference member has no initializer");
    while (el->kind == RCC_ARRAY) el = el->base;
    if (RCC_xisclass(t)) v = RCC_xbraceinit(S, t, RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, NULL), RCC_I_LIST, loc);
    else if (t->kind == RCC_ARRAY && t->len < 1000 && RCC_xisclass(el) && RCC_xcomplete(S, el) && (RCC_xclsof(el)->ctors ? !RCC_xfindck(S, RCC_xclsof(el), 0, 9) : RCC_xclsof(el)->isagg && RCC_xdeldefault(S, RCC_xclsof(el)))) { /* from {}, one by one */
        for (i = 0; i < t->len; i++) RCC_xaggrest(S, g, t->base, off + i * RCC_sizeof(S, t->base), loc);
        return;
    } else v = RCC_xvalueinit(S, t, loc);
    if ((v->op == RCC_N_XZERO && !RCC_xhasmp(t)) || (v->op == RCC_N_CONST && !v->u.i) || (v->op == RCC_N_FCONST)) { g->holes = 1; return; }
    RCC_xelt(S, g, v, t, off, NULL);
}

static void RCC_xaggr(RCC_State *S, RCC_Agg *g, RCC_Type *t, int64_t off, RCC_Node **cur, uint32_t loc) {
    int64_t i;
    if (t->kind == RCC_ARRAY) {
        int64_t sz = RCC_xsizeofty(S, t->base, loc);
        for (i = 0; i < t->len && *cur; i++) RCC_xaggelem(S, g, t->base, off + i * sz, NULL, cur, loc);
        if (i < t->len) RCC_xaggrest(S, g, RCC_xarray(S, t->base, t->len - i, NULL), off + i * sz, loc);
        return;
    }
    {
        RCC_Cls *c = RCC_xclsof(t);
        RCC_Field *f;
        int first = 1, dflt = 0;
        if (c->isunion && !*cur) for (f = t->rec->fields; f; f = f->next) dflt |= f->def != NULL;
        for (f = t->rec->fields; f; f = f->next) {
            int skip = 0;
            if (c->isunion && !first) break;
            if (dflt && !f->def) continue; /* the member with an initializer */
            if (!f->name && (f->bitw >= 0 || !RCC_xisclass(f->ty))) continue;
            if (*cur && (*cur)->op == RCC_N_XDESIG) { /* is it meant for this member? */
                RCC_Sym *y = (RCC_Sym *)(void *)(*cur)->b;
                if (f->name == y) { RCC_Node *v = (*cur)->a, *w; if (v->next) { w = RCC_alloc(S, &S->tmp, sizeof *w); *w = *v; v = w; } v->next = (*cur)->next; *cur = v; }
                else if (!f->name && !f->isbase && RCC_xentry(S, RCC_xclsof(f->ty)->sc, y, 0)) { RCC_xaggr(S, g, f->ty, off + f->off, cur, loc); first = 0; continue; }
                else if (c->isunion) continue;
                else skip = 1;
            }
            if (*cur && !skip) {
                RCC_xaggelem(S, g, f->ty, off + f->off, f, cur, loc);
            } else if (f->def) {
                RCC_Node *self = g->self;
                if (!self && S->f) self = g->self = RCC_slotnode(S, RCC_xptr(S, t), RCC_newslot(S, 8, 8));
                RCC_xelt(S, g, RCC_xnsdmi(S, c, f, self ? off ? RCC_xoffset(S, self, off, RCC_xptr(S, t)) : self : RCC_num(S, RCC_xptr(S, t), 0), g->at ? g->at : loc), f->ty, off + f->off, f);
            } else RCC_xaggrest(S, g, f->ty, off + f->off, loc);
            first = 0;
        }
        if (c->isunion) g->holes = 1;
    }
}

static RCC_Node *RCC_xbraceinit(RCC_State *S, RCC_Type *t, RCC_Node *b, int fl, uint32_t loc) {
    RCC_Node *n, *e;
    RCC_Type *el;
    int k = RCC_xelemcount(b);
    if (t->dep) { n = RCC_xdepnode(S); n->ty = t; return n; }
    for (e = b->b; e; e = e->next) if (RCC_xisdep(e) && e->op != RCC_N_XOVL && e->op != RCC_N_XBRACE) { n = RCC_xdepnode(S); n->ty = t; return n; }
    if (t->ref) {
        RCC_Type *u = t->base;
        if (k == 1 && b->b->op != RCC_N_XBRACE && b->b->op != RCC_N_XOVL) {
            int dist;
            if (RCC_xrelated(S, b->b->ty, u, &dist)) return RCC_xconvert(S, b->b, t, fl, "initialization");
        }
        n = RCC_xtemp(S, RCC_xbraceinit(S, RCC_xuq(S, u), b, fl, loc));
        if (n->ty != u && u->kind == RCC_ARRAY && u->len < 0) u = RCC_xarray(S, u->base, n->ty->len, NULL);
        if (t->ref == 1 && !(RCC_xcv(u) & RCC_CONST)) RCC_error(S, loc, "cannot bind a temporary to '%s'", RCC_xtystr(S, t));
        return RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, u)), u, t->ref);
    }
    t = RCC_xuq(S, t);
    if (RCC_xisvec(t) && !(k == 1 && b->b->ty->uq == t)) { /* as an array */
        RCC_Node **p;
        for (p = &b->b; *p; p = &(*p)->next) if ((*p)->op != RCC_N_XBRACE && RCC_xisarith((*p)->ty)) { /* narrowing is fine */
            e = RCC_xprval(S, RCC_xscalar(S, *p, t->base), t->base);
            if (e == (*p)->next || e->next) { RCC_Node *w = RCC_alloc(S, &S->tmp, sizeof *w); *w = *e; e = w; }
            e->next = (*p)->next;
            *p = e;
        }
        n = RCC_xbraceinit(S, RCC_xarray(S, t->base, t->len, NULL), b, fl, loc);
        n->ty = t;
        return n;
    }
    if (t->kind == RCC_ARRAY || (RCC_xisclass(t) && RCC_xcomplete(S, t) && RCC_xclsof(t)->isagg)) {
        RCC_Agg g;
        RCC_Node *cur = b->b, *s;
        if (k == 1 && t->kind == RCC_ARRAY && (s = RCC_xstrinit(S, t, b->b)) != NULL) return s;
        if (k == 1 && t->kind != RCC_ARRAY && b->b->op != RCC_N_XBRACE && RCC_xisclass(b->b->ty) && (b->b->ty->uq == t || RCC_xbase(S, b->b->ty, t, NULL)))
            return RCC_xconstruct(S, t, b->b, fl & ~RCC_I_LIST, loc);
        if (t->kind == RCC_ARRAY && t->len < 0) { /* the list determines the size */
            int64_t len = 0;
            if (RCC_xisagg(S, t->base)) {
                for (e = b->b; e; e = e->next) if (e->op != RCC_N_XBRACE && !(t->base->kind == RCC_ARRAY && e->op == RCC_N_VAR && !e->u.d->name)) break;
                len = k;
                if (e && !(RCC_xisclass(t->base) && RCC_xisclass(e->ty))) {
                    RCC_Agg h; RCC_Node *all = NULL;
                    memset(&h, 0, sizeof h); /* braces left out: count what one element takes */
                    h.tail = &all;
                    for (len = 0; cur; len++) RCC_xaggelem(S, &h, t->base, len * RCC_sizeof(S, t->base), NULL, &cur, loc);
                    n = RCC_node(S, RCC_N_XAGG, RCC_xarray(S, t->base, len, NULL), NULL, all);
                    n->sub = (uint8_t)h.holes;
                    n->c = h.self;
                    return n;
                }
            } else len = k;
            t = RCC_xarray(S, t->base, len, NULL);
        }
        n = RCC_node(S, RCC_N_XAGG, t, NULL, NULL);
        n->loc = loc;
        memset(&g, 0, sizeof g);
        g.at = b->u.i ? (uint32_t)b->u.i : loc;
        g.tail = &n->b;
        RCC_xaggr(S, &g, t, 0, &cur, loc);
        if (cur) RCC_error(S, cur->loc, "too many initializers for '%s'", RCC_xtystr(S, t));
        n->sub = (uint8_t)g.holes;
        n->c = g.self;
        return n;
    }
    if (RCC_xisclass(t)) {
        RCC_Fl *f;
        if (!RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
        if ((el = RCC_xilist(S, t)) != NULL && !(k == 1 && b->b->op != RCC_N_XBRACE && b->b->ty->uq == t)) { /* std::initializer_list: an array and its length */
            RCC_Type *at = RCC_xarray(S, RCC_xqual(S, el, RCC_CONST), k, NULL);
            RCC_Agg g;
            RCC_Node *a = NULL, *l = RCC_node(S, RCC_N_XAGG, t, NULL, NULL);
            RCC_Field *fd = t->rec->fields;
            memset(&g, 0, sizeof g);
            g.tail = &l->b;
            l->paren = 5; /* keeps the array alive, see RCC_xextend */
            if (k) {
                a = RCC_xtemp(S, RCC_xbraceinit(S, at, b, fl, loc));
                a = RCC_xaddr(S, a, fd->ty);
            } else a = RCC_num(S, fd->ty, 0);
            RCC_xelt(S, &g, a, fd->ty, 0, NULL);
            RCC_xelt(S, &g, fd->next && fd->next->ty->kind == RCC_PTR ? RCC_node(S, RCC_ADD, fd->next->ty, a, RCC_num(S, S->t_ptrdiff, k * RCC_sizeof(S, el))) : RCC_num(S, S->t_size, k), fd->next ? fd->next->ty : S->t_size, 8, NULL);
            return l;
        }
        if (!k) {
            for (f = RCC_xctors(S, t); f; f = f->next) { int mn, mx; RCC_xarity(f->d, &mn, &mx); if (!mn && !(f->d->tm)) return RCC_xconstruct(S, t, NULL, fl, loc); }
        }
        for (f = RCC_xctors(S, t); f; f = f->next) { /* does a constructor for a list fit? */
            RCC_CandIn in[64];
            RCC_Fl *h;
            RCC_Decl *d;
            int cnt = 0, why;
            if (!f->d->ty || !f->d->ty->params || !RCC_xilist(S, RCC_xnoref(f->d->ty->params->ty))) continue;
            for (h = f; h; h = h->next) {
                RCC_Field *p = h->d->ty ? h->d->ty->params : NULL;
                if (p && RCC_xilist(S, RCC_xnoref(p->ty)) && (!p->next || RCC_xparms(h->d)->next->def) && cnt < 64) { in[cnt].d = h->d; in[cnt++].obj = NULL; }
            }
            b->next = NULL;
            d = RCC_xbest(S, in, cnt, NULL, 0, b, 1, 0, loc, &why);
            if (d) return RCC_xmkctor(S, t, d, b, loc);
            break;
        }
        if (k == 1 && b->b->op != RCC_N_XBRACE && b->b->ty->uq == t && !RCC_xvc(b->b)) return b->b;
        /* narrowing is only checked for scalars given to scalars */
        {
            RCC_Decl *d = RCC_xpickctor(S, t, b->b, fl | RCC_I_LIST, loc);
            RCC_Field *p = RCC_xparms(d);
            for (e = b->b; e && p; e = e->next, p = p->next)
                if (e->op != RCC_N_XBRACE && e->op != RCC_N_XOVL && !p->ty->ref && RCC_xnarrows(S, e, p->ty)) RCC_error(S, e->loc, "narrowing conversion from '%s' to '%s' in a braced list", RCC_xtystr(S, e->ty), RCC_xtystr(S, p->ty));
            return RCC_xmkctor(S, t, d, b->b, loc);
        }
    }
    if (!k) return RCC_xvalueinit(S, t, loc);
    if (k > 1) RCC_error(S, loc, "too many initializers for '%s'", RCC_xtystr(S, t));
    e = b->b;
    if (e->op != RCC_N_XBRACE && e->op != RCC_N_XOVL && !(fl & RCC_I_CAST && t->isenum) && RCC_xnarrows(S, e, t)) RCC_error(S, e->loc, "narrowing conversion from '%s' to '%s' in a braced list", RCC_xtystr(S, e->ty), RCC_xtystr(S, t));
    if (t->isenum && t->fixed && fl & RCC_I_DIRECT && RCC_xisint(e->ty)) return RCC_xscalar(S, e, t);
    return RCC_xconvert(S, e, t, fl & ~RCC_I_LIST, "initialization");
}

/* "T x;" - NULL if there is nothing to do. */
static RCC_Node *RCC_xdefaultinit(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Node *n;
    if (t->dep) return NULL;
    if (t->kind == RCC_ARRAY) {
        n = RCC_xdefaultinit(S, t->base, loc);
        return n && t->len ? RCC_node(S, RCC_N_XVEC, RCC_xuq(S, t), NULL, n) : NULL;
    }
    if (!RCC_xisclass(t)) return NULL;
    if (!RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
    if (RCC_xclsof(t)->abstract) RCC_error(S, loc, "'%s' is an abstract class", RCC_xtystr(S, t));
    {
        RCC_Decl *d = RCC_xpickctor(S, t, NULL, RCC_I_DIRECT, loc);
        if (d->del) RCC_xdeleted(S, d, loc);
        if (d->ck == 9 && (d->implicit || d->dflt) && !RCC_xclsof(t)->ntdef) return NULL;
        return RCC_xmkctor(S, t, d, NULL, loc);
    }
}
