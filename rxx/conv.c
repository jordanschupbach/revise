/* Conversions and overload resolution. */

/* The value category of a node lives in sub2: 1 lvalue, 2 xvalue; 0 means
   that it follows from the operation. */


enum { RCC_I_DIRECT = 1, RCC_I_LIST = 2, RCC_I_NOUSER = 4, RCC_I_NONARROW = 8, RCC_I_NARROWOK = 16, RCC_I_CAST = 32, RCC_I_NOEXPL = 64, RCC_I_THIS = 128, RCC_I_ENUMOP = 256, RCC_I_OPER = 512, RCC_I_GUIDE = 1024 };

static int RCC_xvc(const RCC_Node *n) {
    if (n->sub2) return n->sub2;
    switch (n->op) {
    case RCC_N_VAR: case RCC_N_DEREF: case RCC_N_SLOT: case RCC_N_ASSIGN: case RCC_N_ASGOP: return 1;
    case RCC_N_MEMBER: { int v = RCC_xvc(n->a); return v ? v : 2; }
    case RCC_N_COMMA: case RCC_N_XLET: return RCC_xvc(n->b);
    case RCC_N_XTEMP: return 2;
    case RCC_N_XFULL: return RCC_xvc(n->a);
    case RCC_N_REGION: return n->sub;
    case RCC_N_XOVL: return 1;
    default: return 0;
    }
}

static RCC_Node *RCC_xdepnode(RCC_State *S) { return RCC_node(S, RCC_N_XDEP, S->x->t_dep, NULL, NULL); }
static int RCC_xisdep(const RCC_Node *n) { return n->ty->dep || n->op == RCC_N_XDEP; }

static RCC_Node *RCC_xderef(RCC_State *S, RCC_Node *p, RCC_Type *t, int vc) {
    RCC_Node *n;
    if (p->op == RCC_N_ADDR && p->a->ty == t && RCC_xvc(p->a) == vc) return p->a;
    n = RCC_node(S, RCC_N_DEREF, t, p, NULL);
    n->sub2 = (uint8_t)vc;
    return n;
}

/* The address of a glvalue, as a pointer of type t (or pointer to its type). */
static RCC_Node *RCC_xaddr(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Node *r;
    if (!t) t = RCC_xptr(S, n->ty);
    if (n->op == RCC_N_DEREF) {
        r = n->a;
        if (r->ty != t) r = RCC_node(S, RCC_N_CAST, t, r, NULL);
        return r;
    }
    if (n->op == RCC_N_COMMA || n->op == RCC_N_XLET) {
        r = RCC_node(S, n->op, t, n->a, RCC_xaddr(S, n->b, t));
        r->u = n->u;
        return r;
    }
    if (n->op == RCC_N_COND) {
        r = RCC_node(S, RCC_N_COND, t, n->a, RCC_xaddr(S, n->b, t));
        r->c = RCC_xaddr(S, n->c, t);
        return r;
    }
    return RCC_node(S, RCC_N_ADDR, t, n, NULL);
}

/* n is a temporary object: for 'noexcept', can its destructor throw? */
static void RCC_xdies(RCC_State *S, const RCC_Node *n) {
    RCC_Decl *d;
    if (S->x->c.throws || !RCC_xisclass(n->ty) || RCC_xvc(n) || !n->ty->rec->complete) return;
    d = RCC_xdtorof(S, n->ty);
    if (d && !RCC_xnothrowfn(S, d)) S->x->c.throws = 1;
}

static RCC_Node *RCC_xtemp(RCC_State *S, RCC_Node *n) {
    if (n->op == RCC_N_XTEMP) return n;
    if (S->x->c.uneval) RCC_xdies(S, n);
    return RCC_node(S, RCC_N_XTEMP, n->ty, n, NULL);
}

/* An lvalue for something that must be evaluated only once: "p" stays valid. */
static int RCC_xsimple(const RCC_Node *n) {
    for (;; n = n->a) {
        if (n->op == RCC_N_VAR || n->op == RCC_N_CONST || n->op == RCC_N_SLOT) return 1;
        if (n->op != RCC_N_MEMBER && n->op != RCC_N_ADDR && n->op != RCC_N_CAST && n->op != RCC_N_DEREF) return 0;
    }
}

/* ---- class hierarchy ---- */


static void RCC_xpath1(RCC_Cls *d, RCC_Cls *b, int64_t off, RCC_Cls *virt, int dist, RCC_Path *p) {
    int i;
    if (d == b) {
        if (!p->n || p->virt != virt || p->off != off) { p->n++; if (p->n == 1) { p->off = off; p->virt = virt; p->dist = dist; } }
        return;
    }
    for (i = 0; i < d->nbase; i++) {
        RCC_Cls *c = RCC_xclsof(d->base[i].ty);
        if (!c) continue;
        if (d->base[i].virt) RCC_xpath1(c, b, 0, c, dist + 1, p);
        else RCC_xpath1(c, b, off + d->base[i].off, virt, dist + 1, p);
    }
}

/* Is b a base of d? The result counts the ways (several: ambiguous). */
/* Does d have b as a base through public inheritance only? */
static int RCC_xpublic(const RCC_Cls *d, const RCC_Cls *b) {
    int i;
    if (d == b) return 1;
    for (i = 0; i < d->nbase; i++) if (!d->base[i].acc && RCC_xpublic(RCC_xclsof(d->base[i].ty), b)) return 1;
    return 0;
}

static int RCC_xbase(RCC_State *S, RCC_Type *d, RCC_Type *b, RCC_Path *p) {
    RCC_Path q;
    RCC_Cls *dc, *bc;
    if (!p) p = &q;
    memset(p, 0, sizeof *p);
    dc = RCC_xclsof(d);
    bc = RCC_xclsof(b);
    if (!dc || !bc || dc == bc) return 0;
    RCC_xcomplete(S, d);
    if (!dc->nbase) return 0;
    RCC_xpath1(dc, bc, 0, NULL, 0, p);
    return p->n;
}

static RCC_Node *RCC_xoffset(RCC_State *S, RCC_Node *p, int64_t off, RCC_Type *t) {
    if (!off) return p->ty == t ? p : RCC_node(S, RCC_N_CAST, t, p, NULL);
    return RCC_node(S, RCC_ADD, t, p, RCC_num(S, S->t_ptrdiff, off));
}


/* Converts the address of a d to that of its base b. */
static RCC_Node *RCC_xupcast(RCC_State *S, RCC_Node *p, RCC_Type *d, RCC_Type *b, int nonnull, uint32_t loc) {
    RCC_Path w;
    RCC_Type *t = RCC_xptr(S, b);
    RCC_Node *q, *vt, *r, *let;
    int slot;
    if (d->uq == b->uq) return p->ty == t ? p : RCC_node(S, RCC_N_CAST, t, p, NULL);
    if (!RCC_xbase(S, d, b, &w)) RCC_error(S, loc, "'%s' is not a base of '%s'", RCC_xtystr(S, b), RCC_xtystr(S, d));
    if (w.n > 1) RCC_error(S, loc, "'%s' is an ambiguous base of '%s'", RCC_xtystr(S, b), RCC_xtystr(S, d));
    if (nonnull && !w.virt) return RCC_xoffset(S, p, w.off, t);
    if (!w.virt && !w.off) return RCC_node(S, RCC_N_CAST, t, p, NULL);
    if (!S->f || S->x->c.uneval) return RCC_xoffset(S, p, w.off + 1, t); /* only the type matters */
    q = p;
    let = NULL;
    if (!RCC_xsimple(p)) {
        slot = RCC_newslot(S, 8, 8);
        q = RCC_slotnode(S, p->ty, slot);
        let = p;
    }
    if (w.virt) {
        vt = RCC_node(S, RCC_N_DEREF, S->t_ptrdiff, RCC_node(S, RCC_ADD, RCC_xptr(S, S->t_ptrdiff), RCC_node(S, RCC_N_DEREF, S->t_charp, RCC_node(S, RCC_N_CAST, RCC_xptr(S, S->t_charp), q, NULL), NULL),
                                                             RCC_num(S, S->t_ptrdiff, RCC_xvboff(S, RCC_xclsof(d), w.virt))), NULL);
        r = RCC_xoffset(S, RCC_node(S, RCC_ADD, S->t_charp, q, vt), w.off, t);
    } else r = RCC_xoffset(S, q, w.off, t);
    if (!nonnull) {
        RCC_Node *z = RCC_num(S, t, 0);
        r = RCC_node(S, RCC_N_COND, t, RCC_node(S, RCC_N_CAST, S->x->t_bool, q, NULL), r);
        r->c = z;
    }
    if (let) {
        r = RCC_node(S, RCC_N_XLET, t, let, r);
        r->u.i = q->u.i;
    }
    return r;
}

/* A glvalue of a class as a glvalue of one of its bases. */
static RCC_Node *RCC_xbaselv(RCC_State *S, RCC_Node *n, RCC_Type *b, uint32_t loc) {
    int vc = RCC_xvc(n);
    if (n->ty->uq == b->uq) return n;
    b = RCC_xqualto(S, b, RCC_xcv(n->ty));
    if (!vc) { n = RCC_xtemp(S, n); vc = 2; }
    return RCC_xderef(S, RCC_xupcast(S, RCC_xaddr(S, n, NULL), n->ty, b, 1, loc), b, vc);
}

/* ---- implicit conversion sequences ---- */

static int RCC_xisnull0(const RCC_Node *n) { /* a null pointer constant */
    return n && n->op == RCC_N_CONST && ((n->sub == 7 && !n->u.i && RCC_isint(n->ty) && n->ty->kind != RCC_BOOL) || n->ty->xk == RCC_XK_NULLPTR);
}

/* Are the pointers to a convertible to pointers to b by adding qualifiers? 0 no, 1 equal, 2 yes */
static int RCC_xqualconv(RCC_State *S, const RCC_Type *a, const RCC_Type *b) {
    int same = 1, allconst = 1, first = 1;
    for (;;) {
        int x = RCC_xcv(a), y = RCC_xcv(b);
        if (x & ~y) return 0;
        if (x != y) { same = 0; if (!allconst) return 0; }
        if (!(y & RCC_CONST) && !first) allconst = 0;
        if (first && !(y & RCC_CONST)) allconst = 0;
        first = 0;
        a = RCC_xqualto(S, (RCC_Type *)a, 0);
        b = RCC_xqualto(S, (RCC_Type *)b, 0);
        if (a == b) return same ? 1 : 2;
        if (RCC_xisptr(a) && RCC_xisptr(b)) { a = a->base; b = b->base; continue; }
        if (a->xk == RCC_XK_MEMPTR && b->xk == RCC_XK_MEMPTR && a->cls == b->cls) { a = a->base; b = b->base; continue; }
        if (a->kind == RCC_ARRAY && b->kind == RCC_ARRAY && (a->len == b->len || b->len < 0)) { a = a->base; b = b->base; same = 0; continue; }
        if (a->kind == RCC_FUNC && b->kind == RCC_FUNC && a->scoped && !b->scoped && a->base == b->base && a->variadic == b->variadic && a->fq == b->fq) {
            const RCC_Field *p = a->params, *q = b->params;
            for (; p && q && p->ty == q->ty; p = p->next, q = q->next) {}
            return !p && !q ? 3 : 0;
        }
        return 0;
    }
}

/* Integral promotion of t, or NULL. */
static RCC_Type *RCC_xpromoted(RCC_State *S, const RCC_Type *t) {
    if (t->isenum) { if (t->scoped) return NULL; if (t->fixed && t->under) { RCC_Type *p = RCC_xpromoted(S, t->under); return p ? p : t->under; } return &S->types[t->idx ? t->idx : RCC_INT]; }
    if (t->kind >= RCC_BOOL && t->kind < RCC_INT) return RCC_INT_T(S);
    if (t->xk == RCC_XK_WCHAR || t->xk == RCC_XK_CHAR16 || t->xk == RCC_XK_CHAR32 || t->xk == RCC_XK_CHAR8) return t->kind < RCC_INT ? RCC_INT_T(S) : &S->types[t->kind];
    return NULL;
}

/* Standard conversion from a value of type f (n is its node, if known) to t. */
static int RCC_xstdconv(RCC_State *S, RCC_Type *f, RCC_Type *t, const RCC_Node *n, RCC_Ics *c) {
    int fc, tc, k;
    RCC_Path w;
    f = RCC_xdecayty(S, f);
    t = t->uq;
    c->from = f;
    c->to = t;
    if (f == t) return c->rank = RCC_CV_EXACT;
    if (n && RCC_xopaque(S, n, t)) return c->rank = RCC_CV_CONV;
    fc = RCC_xcat(f);
    tc = RCC_xcat(t);
    switch (tc) {
    case RCC_C_INT: case RCC_C_FLOAT:
        if (t->kind == RCC_BOOL && !t->xk && (fc == RCC_C_PTR || fc == RCC_C_MEMPTR)) { c->tobool = 1; return c->rank = RCC_CV_CONV; }
        if (fc != RCC_C_INT && fc != RCC_C_FLOAT && !(fc == RCC_C_ENUM && !f->scoped)) break;
        if (n && n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0 && t->kind == RCC_INT && RCC_bfpromo(S, n)) return c->rank = RCC_CV_PROMO;
        if (fc == RCC_C_ENUM && f->fixed) { /* the type it is based on is better than what that is promoted to */
            if (f->under->uq == t) return c->rank = RCC_CV_PROMO;
            if (RCC_xpromoted(S, f->under) == t) { c->rank2 = 1; return c->rank = RCC_CV_PROMO; }
            return c->rank = RCC_CV_CONV;
        }
        if (RCC_xpromoted(S, f) == t || (f->kind == RCC_FLOAT && t->kind == RCC_DOUBLE)) return c->rank = RCC_CV_PROMO;
        return c->rank = RCC_CV_CONV;
    case RCC_C_PTR:
        if (fc == RCC_C_NULL || RCC_xisnull0(n)) return c->rank = RCC_CV_CONV;
        if (fc != RCC_C_PTR) break;
        k = RCC_xqualconv(S, f->base, t->base);
        if (k) { c->qualadj = k > 1; c->fnq = k == 3; return c->rank = RCC_CV_EXACT; }
        if (n && n->op == RCC_N_VAR && !n->u.d->name && n->ty->kind == RCC_ARRAY && f->base->uq == t->base) { c->fnq = 1; return c->rank = RCC_CV_EXACT; } /* "abc" as a char *: common in old code */
        if (RCC_xcv(f->base) & ~RCC_xcv(t->base)) break;
        if (t->base->kind == RCC_VOID && f->base->kind != RCC_FUNC) { c->derived = 2; return c->rank = RCC_CV_CONV; }
        if (RCC_xisclass(f->base) && RCC_xisclass(t->base) && RCC_xbase(S, f->base, t->base, &w)) { c->derived = 1; c->dist = w.dist; return c->rank = RCC_CV_CONV; }
        break;
    case RCC_C_NULL:
        if (RCC_xisnull0(n)) return c->rank = RCC_CV_CONV;
        break;
    case RCC_C_MEMPTR:
        if (fc == RCC_C_NULL || RCC_xisnull0(n)) return c->rank = RCC_CV_CONV;
        if (fc != RCC_C_MEMPTR) break;
        k = RCC_xqualconv(S, f->base, t->base);
        if (!k) break;
        if (f->cls == t->cls) { c->qualadj = k > 1; return c->rank = RCC_CV_EXACT; }
        if (RCC_xbase(S, t->cls, f->cls, &w)) { c->derived = 1; c->dist = w.dist; return c->rank = RCC_CV_CONV; }
        break;
    case RCC_C_CLASS:
        if (fc == RCC_C_CLASS && RCC_xbase(S, f, t, &w)) { c->derived = 1; c->dist = w.dist; return c->rank = RCC_CV_CONV; }
        break;
    }
    return c->rank = RCC_CV_NO;
}


/* Is t1 the same class as t2 or derived from it (or the same type)? */
static int RCC_xrelated(RCC_State *S, RCC_Type *t1, RCC_Type *t2, int *dist) {
    RCC_Path w;
    *dist = 0;
    t1 = RCC_xuq(S, t1);
    t2 = RCC_xuq(S, t2);
    if (t1 == t2) return 1;
    if (t1->kind == RCC_ARRAY && t2->kind == RCC_ARRAY && t1->base == t2->base && t2->len < 0) return 1;
    if (t1->kind == RCC_FUNC && t2->kind == RCC_FUNC) return RCC_xqualconv(S, t1, t2) != 0;
    if (RCC_xbase(S, t1, t2, &w)) { *dist = w.dist; return 1; }
    return 0;
}


static RCC_Node *RCC_xfakenode(RCC_State *S, RCC_Type *t) { /* a value of a type, for questions about conversions */
    RCC_Node *n = RCC_node(S, RCC_N_SLOT, RCC_xnoref(t), NULL, NULL);
    n->sub2 = t->ref == 1 || (t->ref && t->base->kind == RCC_FUNC) ? 1 : 2;
    return n;
}

/* The constructors of a class, declared if necessary. */
static RCC_Fl *RCC_xctors(RCC_State *S, RCC_Type *t) {
    RCC_Name *n;
    RCC_Cls *c = RCC_xclsof(t);
    RCC_xcomplete(S, t);
    RCC_xdeclimplicit(S, c);
    n = RCC_xentry(S, c->sc, S->x->y_ctor, 0);
    return n ? n->fn : NULL;
}

/* All conversion functions of a class and its bases. */
static int RCC_xconvfns(RCC_State *S, RCC_Cls *c, RCC_Decl **v, int n, int cap) {
    RCC_Name *e = RCC_xentry(S, c->sc, S->x->y_conv, 0);
    RCC_Fl *f;
    int i, j;
    for (f = e ? e->fn : NULL; f; f = f->next) {
        for (j = 0; j < n; j++) if (v[j] == f->d || (v[j]->ty && f->d->ty && !v[j]->tm && v[j]->ty == f->d->ty)) break;
        if (j == n && n < cap) { v[n++] = f->d; if (f->d->autoret && !f->d->tm) RCC_xneedret(S, f->d); }
    }
    for (i = 0; i < c->nbase; i++) if (RCC_xclsof(c->base[i].ty)) n = RCC_xconvfns(S, RCC_xclsof(c->base[i].ty), v, n, cap);
    return n;
}

/* User-defined conversion of n to t: finds the function. For a reference t,
   conversion functions that yield something it can bind to directly. */
static void RCC_xusercv(RCC_State *S, RCC_Node *n, RCC_Type *t, int fl, RCC_Ics *c) {
    RCC_Type *f = n->ty, *tn = RCC_xnoref(t);
    RCC_Ics best, cur;
    int amb = 0, any = 0, i, m;
    memset(&best, 0, sizeof best);
    c->rank = RCC_CV_NO;
    if (S->x->depth > 60) return;
    S->x->depth++;
    if (RCC_xisclass(tn) && !(fl & RCC_I_NOUSER)) {
        RCC_Fl *k = RCC_xctors(S, tn);
        RCC_CandIn in[128];
        int why, cnt = 0;
        RCC_Decl *d;
        for (; k; k = k->next) if (cnt < 128 && !(k->d->expl && !(fl & RCC_I_DIRECT))) { in[cnt].d = k->d; in[cnt++].obj = NULL; }
        { RCC_Node arg = *n; arg.next = NULL; d = cnt ? RCC_xbest(S, in, cnt, NULL, 0, &arg, 1, RCC_I_NOUSER | (fl & RCC_I_DIRECT ? RCC_I_DIRECT : RCC_I_NOEXPL), 0, &why) : NULL; }
        if (d) { best.fn = d; any = 1; best.rank2 = RCC_CV_EXACT; best.to = tn; }
        else if (cnt && why == 2) { amb = 1; any = 1; }
    }
    if (RCC_xisclass(f) && RCC_xcomplete(S, f)) {
        RCC_Decl *v[64];
        RCC_Ics ob, oc; /* how the object becomes an explicit object parameter */
        memset(&ob, 0, sizeof ob);
        if (RCC_xclsof(f)->lambda) RCC_xlamconv(S, RCC_xclsof(f), tn);
        m = RCC_xconvfns(S, RCC_xclsof(f), v, 0, 64);
        for (i = 0; i < m; i++) {
            RCC_Decl *d = v[i];
            RCC_Type *r;
            RCC_Ics sc;
            if (d->expl && !(fl & RCC_I_DIRECT)) continue;
            if (d->tm) { RCC_Node arg = *n; arg.next = NULL; d = d->xobj ? RCC_xdeduce(S, d, NULL, 0, &arg, 1, n, t, 2) : RCC_xdeduce(S, d, NULL, 0, NULL, 0, n, t, 1); if (!d) continue; }
            if (d->expl && !(fl & RCC_I_DIRECT)) continue;
            memset(&oc, 0, sizeof oc);
            if (d->xobj) { RCC_xics(S, n, d->ty->params->ty, RCC_I_NOUSER, &oc); if (oc.rank >= RCC_CV_USER) continue; }
            else {
                if ((RCC_xcv(f) & ~d->ty->fq) & 3) continue;
                if (d->ty->fq & 4 && RCC_xvc(n) != 1 && !(d->ty->fq & RCC_CONST)) continue;
                if (d->ty->fq & 8 && RCC_xvc(n) == 1) continue;
            }
            RCC_xneedret(S, d);
            r = d->ty->base;
            memset(&sc, 0, sizeof sc);
            {
                RCC_Node *fk = RCC_xfakenode(S, r);
                if (!r->ref) fk->op = RCC_N_CAST, fk->sub2 = 0;
                RCC_xics(S, fk, t, RCC_I_NOUSER | fl, &sc);
            }
            if (sc.rank >= RCC_CV_USER) continue;
            cur = sc;
            cur.fn = d;
            cur.rank2 = sc.rank;
            if (!any) { best = cur; ob = oc; any = 1; continue; }
            if (best.fn && best.fn->sp == RCC_SP_CONV) {
                int p = best.fn->ty->fq, q = d->ty->fq, k = (p ^ q) & 3 ? (p & q & 3) == (q & 3) ? 1 : (p & q & 3) == (p & 3) ? -1 : 0 : 0; /* first the object, then the result */
                if (d->xobj && best.fn->xobj) k = -RCC_xicscmp(S, &oc, &ob);
                if (!k) { RCC_Ics x = best, y = cur; x.rank = best.rank2; y.rank = cur.rank2; k = -RCC_xicscmp(S, &y, &x); k = -k < 0 ? 1 : -k > 0 ? -1 : 0; }
                if (!k && best.fn->from && cur.fn->from) k = RCC_xmorespecial(S, cur.fn->from->d, best.fn->from->d, -1);
                if (!k && best.fn->from && !cur.fn->from) k = 1;
                if (!k && !best.fn->from && cur.fn->from) k = -1;
                if (k > 0) { best = cur; ob = oc; amb = 0; } else if (!k && best.fn != cur.fn) amb = 1;
            } else if (best.fn) {
                /* constructor against conversion function: compare how they take the argument */
                RCC_Type *pt = best.fn->ty->params ? best.fn->ty->params->ty : NULL;
                if (pt && pt->ref && RCC_xnoref(pt)->uq == f->uq && RCC_xcv(pt->base) > (d->ty->fq & 3)) best = cur;
                else if (!(pt && pt->ref && RCC_xnoref(pt)->uq == f->uq && RCC_xcv(pt->base) < (d->ty->fq & 3))) amb = 1;
            }
        }
    }
    S->x->depth--;
    if (!any) return;
    { uint8_t ref = c->refk, lv = c->lval; RCC_Type *rt = c->rt; *c = best; c->refk = ref; c->lval = lv; c->rt = rt; }
    c->rank = RCC_CV_USER;
    c->amb = (uint8_t)amb;
    if (amb) c->fn = NULL;
}

static int RCC_xelemcount(const RCC_Node *b) { int n = 0; for (b = b->b; b; b = b->next) n++; return n; }

/* Can the aggregate t be initialized from a list? Only checks what overload resolution needs. */
static int RCC_xaggok(RCC_State *S, RCC_Type *t, RCC_Node *b) {
    RCC_Node *e = b->b;
    RCC_Field *f;
    if (t->kind == RCC_ARRAY) {
        RCC_Ics c;
        if (e && e->op == RCC_N_XDESIG) return 0;
        if (e && !e->next && e->ty->kind == RCC_ARRAY && RCC_xisint(e->ty->base) && RCC_xisint(t->base)) return RCC_sizeof(S, e->ty->base) == RCC_sizeof(S, t->base); /* a string */
        if (t->len >= 0 && RCC_xelemcount(b) > t->len) return 0;
        for (; e; e = e->next) { memset(&c, 0, sizeof c); RCC_xics(S, e, t->base, 0, &c); if (c.rank == RCC_CV_NO) return 0; }
        return 1;
    }
    for (f = t->rec->fields; f && e; f = f->next) {
        RCC_Ics c;
        if (e->op == RCC_N_XDESIG) return 1;
        if (!f->name && !f->isbase && !RCC_isrec(f->ty)) continue;
        memset(&c, 0, sizeof c);
        if (f->ty->kind == RCC_ARRAY && e->ty->kind == RCC_ARRAY && RCC_xisint(e->ty->base) && RCC_xisint(f->ty->base) && RCC_sizeof(S, e->ty->base) != RCC_sizeof(S, f->ty->base)) return 0; /* a string for characters of another size */
        RCC_xics(S, e, f->ty, 0, &c);
        if (c.rank == RCC_CV_NO && !(f->ty->kind == RCC_ARRAY || (RCC_xisclass(f->ty) && RCC_xclsof(f->ty)->isagg))) return 0;
        if (c.rank == RCC_CV_NO) return 1; /* brace elision: too hard to say here */
        e = e->next;
        if (t->kind == RCC_UNION) break;
    }
    return !e;
}

/* The conversion sequence for a braced list. */
static void RCC_xicsbrace(RCC_State *S, RCC_Node *n, RCC_Type *t, int fl, RCC_Ics *c) {
    RCC_Type *u = RCC_xnoref(t), *el;
    int k = RCC_xelemcount(n);
    c->rank = RCC_CV_NO;
    if (t->ref == 1 && !(RCC_xcv(u) & RCC_CONST)) return;
    u = RCC_xuq(S, u);
    if (RCC_xisclass(u) && !RCC_xcomplete(S, u)) return;
    if (n->b && n->b->op == RCC_N_XDESIG && !RCC_xisagg(S, u)) return; /* {.x = 1} */
    el = RCC_xilist(S, u);
    if (el || u->kind == RCC_ARRAY) {
        RCC_Node *e;
        RCC_Ics w, x;
        if (!el) { el = u->base; if (u->len >= 0 && k > u->len) return; }
        memset(&w, 0, sizeof w);
        w.rank = RCC_CV_EXACT;
        for (e = n->b; e; e = e->next) {
            memset(&x, 0, sizeof x);
            RCC_xics(S, e, el, fl & ~RCC_I_NOUSER, &x);
            if (x.rank == RCC_CV_NO) return;
            if (x.rank > w.rank) w = x;
        }
        *c = w;
        c->listinit = 1;
        if (u->kind == RCC_ARRAY) { c->listinit = 2; c->refk = t->ref; c->rt = t->ref ? t->base : u; c->dist = u->len < 0 ? k : (int)u->len; c->derived = 0; }
        return;
    }
    if (RCC_xisclass(u)) {
        RCC_Cls *cl = RCC_xclsof(u);
        if (k == 1 && n->b->op != RCC_N_XBRACE && RCC_xisclass(n->b->ty)) { /* {x} with x of that class */
            RCC_Path w;
            if (n->b->ty->uq == u || RCC_xbase(S, n->b->ty, u, &w)) { c->rank = n->b->ty->uq == u ? RCC_CV_EXACT : RCC_CV_CONV; return; }
        }
        if (fl & RCC_I_NOUSER) return;
        c->refk = t->ref;
        c->rt = u;
        if (cl->isagg) { if (RCC_xaggok(S, u, n)) { c->rank = RCC_CV_USER; c->brace = 1; } return; }
        {
            RCC_Fl *f = RCC_xctors(S, u);
            RCC_CandIn in[128];
            RCC_Decl *d;
            int cnt = 0, why = 0, pass;
            for (pass = 0; pass < 2; pass++) { /* initializer_list constructors go first */
                RCC_Fl *g;
                RCC_Node one = *n;
                one.next = NULL;
                cnt = 0;
                for (g = f; g; g = g->next) {
                    RCC_Type *ty = g->d->tm ? g->d->ty : g->d->ty;
                    int il = ty && ty->params && RCC_xilist(S, RCC_xnoref(ty->params->ty)) != NULL && (!ty->params->next || g->d->parms->next->next->def);
                    if (pass == 0 && (!il || !k)) continue;
                    if (cnt < 128) { in[cnt].d = g->d; in[cnt++].obj = NULL; }
                }
                if (!cnt) continue;
                d = RCC_xbest(S, in, cnt, NULL, 0, pass ? n->b : &one, pass ? k : 1, RCC_I_LIST | (k == 1 && pass ? RCC_I_NOUSER : 0), 0, &why);
                if (d || why == 2) { c->rank = RCC_CV_USER; c->fn = d; c->amb = !d; c->brace = 1; return; }
            }
        }
        return;
    }
    if (k > 1) return;
    if (!k) { c->rank = RCC_CV_EXACT; return; }
    RCC_xics(S, n->b, u, fl, c);
}

/* How well does n convert to a parameter of type t? */
static void RCC_xics(RCC_State *S, RCC_Node *n, RCC_Type *t, int fl, RCC_Ics *c) {
    RCC_Type *f = n->ty, *u;
    int vc, dist;
    c->to = t;
    if (n->op == RCC_N_XBRACE) { RCC_xicsbrace(S, n, t, fl, c); return; }
    if (n->op == RCC_N_XOVL) {
        RCC_Type *w = RCC_xnoref(t);
        RCC_Decl *d;
        if (RCC_xisclass(w) || w->kind <= RCC_BOOL) { /* made from the function */
            c->rank = RCC_CV_NO;
            if ((n = RCC_xonefn(S, n)) != NULL) RCC_xics(S, n, t, fl, c);
            return;
        }
        d = RCC_xaddrofovl(S, n, w);
        c->rank = d ? RCC_CV_EXACT : RCC_CV_NO;
        if (t->ref) { c->refk = t->ref; c->lval = w->kind == RCC_FUNC; c->rt = w; }
        return;
    }
    if (f->dep || t->dep) { c->rank = RCC_CV_EXACT; return; }
    if (!t->ref) {
        if (RCC_xisclass(t)) {
            if (f->uq == t->uq) { c->rank = RCC_CV_EXACT; return; }
            RCC_xcomplete(S, t);
            if (RCC_xisclass(f) && RCC_xbase(S, f, t, NULL)) { RCC_xstdconv(S, f, t, n, c); return; }
            if (fl & RCC_I_NOUSER) { c->rank = RCC_CV_NO; return; }
            RCC_xusercv(S, n, t, fl, c);
            return;
        }
        if (!RCC_xisclass(f)) {
            if (t->kind == RCC_VOID) { c->rank = f->kind == RCC_VOID ? RCC_CV_EXACT : RCC_CV_NO; return; }
            RCC_xstdconv(S, f, t, n, c);
            return;
        }
        if (fl & RCC_I_NOUSER) { c->rank = RCC_CV_NO; return; }
        RCC_xusercv(S, n, t, fl, c);
        return;
    }
    u = t->base;
    vc = RCC_xvc(n);
    c->refk = t->ref;
    c->rt = u;
    c->lval = vc == 1;
    if (f->kind == RCC_FUNC) vc = 1;
    if (RCC_xrelated(S, f, u, &dist)) {
        int cvok = !(RCC_xcv(f) & ~RCC_xcv(u));
        int bf = n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0;
        if (cvok && (t->ref == 1 ? vc == 1 : vc != 1 || f->kind == RCC_FUNC) && !(bf && t->ref == 1 && !(RCC_xcv(u) & RCC_CONST))) {
            c->rank = dist ? RCC_CV_CONV : RCC_CV_EXACT;
            c->derived = dist > 0;
            c->dist = dist;
            c->from = f;
            return;
        }
        if (cvok && t->ref == 1 && (RCC_xcv(u) & 3) == RCC_CONST) {
            c->rank = dist ? RCC_CV_CONV : RCC_CV_EXACT;
            c->derived = dist > 0;
            c->dist = dist;
            c->from = f;
            return;
        }
        c->rank = RCC_CV_NO;
        /* a class may still have a conversion function, but not to itself */
        return;
    }
    if (RCC_xisclass(f) && !(fl & RCC_I_NOUSER) && RCC_xcomplete(S, f)) { /* conversion functions that yield a reference */
        RCC_Decl *v[64];
        int i, m = RCC_xconvfns(S, RCC_xclsof(f), v, 0, 64), found = 0;
        RCC_Decl *b = NULL;
        for (i = 0; i < m; i++) {
            RCC_Decl *d = v[i];
            RCC_Type *r;
            if (d->expl && !(fl & RCC_I_DIRECT)) continue;
            if (d->tm) { d = RCC_xdeduce(S, d, NULL, 0, NULL, 0, n, t, 1); if (!d) continue; }
            r = d->ty->base;
            if ((RCC_xcv(f) & ~d->ty->fq) & 3 || (d->ty->fq & 8 && vc == 1)) continue;
            if (t->ref == 1 && !(r->ref == 1) && !(RCC_xcv(u) & RCC_CONST)) continue;
            if (t->ref == 2 && r->ref == 1 && r->base->kind != RCC_FUNC) continue;
            if (!RCC_xrelated(S, RCC_xnoref(r), u, &dist) || RCC_xcv(RCC_xnoref(r)) & ~RCC_xcv(u)) continue;
            if (!b || (d->ty->fq & 3) < (b->ty->fq & 3) || (t->ref == 1 && r->ref == 1 && b->ty->base->ref != 1)) { b = d; found = 1; }
        }
        if (found) { c->rank = RCC_CV_USER; c->fn = b; c->rank2 = RCC_CV_EXACT; return; }
    }
    if (t->ref == 1 && (RCC_xcv(u) & 3) != RCC_CONST) { c->rank = RCC_CV_NO; return; }
    if (u->kind == RCC_FUNC || u->kind == RCC_ARRAY) { c->rank = RCC_CV_NO; return; }
    { /* through a temporary */
        RCC_Ics x;
        memset(&x, 0, sizeof x);
        RCC_xics(S, n, u->uq, fl, &x);
        if (t->ref == 2 && x.rank == RCC_CV_USER && x.fn && x.fn->sp == RCC_SP_CONV && x.fn->ty->base->ref == 1 && RCC_xrelated(S, x.fn->ty->base->base, u, &dist)) x.rank = RCC_CV_NO; /* it yields an lvalue */
        x.refk = t->ref;
        x.rt = u;
        x.lval = 0;
        x.tolref = 1;
        *c = x;
    }
}

/* -1: a is better, 1: b is better, 0: neither */
static int RCC_xicscmp(RCC_State *S, const RCC_Ics *a, const RCC_Ics *b) {
    RCC_Path w;
    if ((a->listinit == 1) != (b->listinit == 1) && a->rank < RCC_CV_USER && b->rank < RCC_CV_USER) return a->listinit == 1 ? -1 : 1;
    if (a->rank != b->rank) return a->rank < b->rank ? -1 : 1;
    if (a->rank == RCC_CV_NO || a->rank == RCC_CV_DOTS) return 0;
    if (a->listinit == 2 && b->listinit == 2 && a->rt && b->rt && a->rt->base->uq == b->rt->base->uq) { /* arrays: the one with fewer elements, then the one that says how many */
        if (a->dist != b->dist) return a->dist < b->dist ? -1 : 1;
        if ((a->rt->len < 0) != (b->rt->len < 0)) return b->rt->len < 0 ? -1 : 1;
    }
    if ((a->listinit == 1) != (b->listinit == 1)) return a->listinit == 1 ? -1 : 1;
    if (a->rank == RCC_CV_USER) {
        if (a->amb || b->amb || a->fn != b->fn || !a->fn) goto refs;
        if (a->rank2 != b->rank2) return a->rank2 < b->rank2 ? -1 : 1;
        goto refs;
    }
    if (a->tobool != b->tobool) return a->tobool ? 1 : -1;
    if (a->rank == RCC_CV_PROMO && a->rank2 != b->rank2) return a->rank2 ? 1 : -1;
    if (a->derived && b->derived) {
        if (a->derived != b->derived) return a->derived < b->derived ? -1 : 1; /* a base beats void */
        if (a->dist != b->dist && a->derived == 1) {
            RCC_Type *x = a->refk ? a->rt : a->to, *y = b->refk ? b->rt : b->to;
            if (RCC_xisptr(x) && RCC_xisptr(y)) { x = x->base; y = y->base; }
            if (x->xk == RCC_XK_MEMPTR && y->xk == RCC_XK_MEMPTR) { if (RCC_xbase(S, y->cls, x->cls, &w)) return -1; if (RCC_xbase(S, x->cls, y->cls, &w)) return 1; return 0; }
            if (RCC_xisclass(x) && RCC_xisclass(y)) { if (RCC_xbase(S, x, y, &w)) return -1; if (RCC_xbase(S, y, x, &w)) return 1; }
        }
    }
    if (a->fnq != b->fnq) return a->fnq ? 1 : -1;
refs:
    if (a->refk && b->refk && !a->tolref == !b->tolref) {
        if (a->refk != b->refk && !a->lval && !b->lval) return a->refk == 2 ? -1 : 1;
        if (a->refk != b->refk && a->lval && b->lval && a->rt->kind == RCC_FUNC) return a->refk == 1 ? -1 : 1;
        if (RCC_xuq(S, a->rt) == RCC_xuq(S, b->rt)) {
            int x = RCC_xcv(a->rt), y = RCC_xcv(b->rt);
            if (x != y) { if ((x & y) == x) return -1; if ((x & y) == y) return 1; }
        }
        if (a->rt->kind == RCC_ARRAY && b->rt->kind == RCC_ARRAY && a->rt->base->uq == b->rt->base->uq && (a->rt->len < 0) != (b->rt->len < 0)) return b->rt->len < 0 ? -1 : 1;
    }
    if (a->rank == RCC_CV_EXACT || a->rank == RCC_CV_CONV) {
        RCC_Type *x = a->refk ? a->rt : a->to, *y = b->refk ? b->rt : b->to;
        if (x && y && x->uq != y->uq && RCC_xisptr(x) && RCC_xisptr(y)) { /* fewer added qualifiers */
            int p = RCC_xqualconv(S, x->base, y->base), q = RCC_xqualconv(S, y->base, x->base);
            if (p && !q) return -1;
            if (q && !p) return 1;
        }
        if (x && y && x->uq != y->uq && x->xk == RCC_XK_MEMPTR && y->xk == RCC_XK_MEMPTR && x->cls == y->cls) {
            int p = RCC_xqualconv(S, x->base, y->base), q = RCC_xqualconv(S, y->base, x->base);
            if (p && !q) return -1;
            if (q && !p) return 1;
        }
    }
    return 0;
}

/* ---- overload resolution ---- */

typedef struct { RCC_Decl *d, *tm; RCC_Ics *c; int hasobj, how, from; } RCC_XCand;

static RCC_Field *RCC_xparms(const RCC_Decl *d) { return d->meth && d->parms ? d->parms->next : d->parms; }

/* ... also without an explicit object parameter. */
static RCC_Field *RCC_xownparms(const RCC_Decl *d) { RCC_Field *p = RCC_xparms(d); return p && d->xobj ? p->next : p; }

static int RCC_xsamelist(const RCC_Decl *a, const RCC_Decl *b) {
    const RCC_Field *p = RCC_xownparms(a), *q = RCC_xownparms(b);
    for (; p && q; p = p->next, q = q->next) if (p->ty != q->ty || p->pack != q->pack) return 0;
    return !p && !q && a->ty->variadic == b->ty->variadic;
}

/* Number of parameters, and of those without a default. */
static void RCC_xarity(const RCC_Decl *d, int *min, int *max) {
    const RCC_Field *p = d->meth && d->parms ? d->parms->next : d->parms ? d->parms : d->ty->params;
    *min = *max = 0;
    for (; p; p = p->next) {
        if (p->pack && p->ty->dep) { *max = 1 << 20; continue; }
        if (*max < 1 << 20) ++*max;
        if (!p->def) *min = *max > 1 << 19 ? *min + 1 : *max;
    }
    if (d->ty->variadic) *max = 1 << 20;
}

/* The implicit object parameter. */
static void RCC_xobjics(RCC_State *S, RCC_Decl *d, const RCC_Cls *in, RCC_Node *obj, RCC_Ics *c) {
    RCC_Type *cls = in ? in->ty : d->sc->cls ? d->sc->cls->ty : NULL, *t;
    int dist, vc = RCC_xvc(obj);
    c->rank = RCC_CV_EXACT;
    if (d->stat || !cls || obj->ty->dep) { c->rank = RCC_CV_EXACT; return; }
    t = RCC_xqualto(S, obj->ty->uq, d->ty->fq & 3);
    if (!RCC_xrelated(S, obj->ty, cls, &dist) || RCC_xcv(obj->ty) & ~d->ty->fq & 3) { c->rank = RCC_CV_NO; return; }
    if (d->ty->fq & 4 && vc != 1 && (d->ty->fq & 3) != RCC_CONST) { c->rank = RCC_CV_NO; return; }
    if (d->ty->fq & 8 && vc == 1) { c->rank = RCC_CV_NO; return; }
    c->rank = dist ? RCC_CV_CONV : RCC_CV_EXACT; /* a member that a using-declaration brings in counts as one of the class itself */
    c->derived = dist > 0;
    c->dist = dist;
    c->from = obj->ty;
    c->to = t;
    c->rt = RCC_xqualto(S, cls, d->ty->fq & 3);
    c->refk = d->ty->fq & 8 ? 2 : 1;
    c->lval = vc == 1 || !(d->ty->fq & 12);
}

/* Is candidate a better than b? */
static int RCC_xbetter(RCC_State *S, RCC_XCand *a, RCC_XCand *b, int nargs, int fl) {
    int i, better = 0, k;
    for (i = 0; i <= nargs; i++) {
        if (!i && (!a->hasobj || !b->hasobj || (a->d->stat && !a->d->xobj) || (b->d->stat && !b->d->xobj))) continue;
        k = RCC_xicscmp(S, &a->c[i], &b->c[i]);
        if (k > 0) return 0;
        if (k < 0) better = 1;
    }
    if (better) return 1;
    (void)fl;
    if (!a->tm && b->tm) return 1;
    if (a->tm && !b->tm) return 0;
    if (a->tm && b->tm) {
        k = RCC_xmorespecial(S, a->tm, b->tm, nargs);
        if (k) return k > 0;
        int ga = RCC_xguessrank(a->tm->tm), gb = RCC_xguessrank(b->tm->tm);
        if (ga != gb) return ga < gb;
    }
    if (!a->tm && !b->tm && (a->d->reqtok || b->d->reqtok) && RCC_xsamelist(a->d, b->d) && (k = RCC_xconcmp(S, NULL, a->d, NULL, b->d)) != 0) return k > 0;
    if (a->d->inherit && !b->d->inherit) return 0;
    if (!a->d->inherit && b->d->inherit) return 1;
    if (a->tm && b->tm && a->tm->sc != b->tm->sc && a->d->sc->cls && b->d->sc->cls && a->d->sc->cls != b->d->sc->cls) return RCC_xbase(S, a->d->sc->cls->ty, b->d->sc->cls->ty, NULL) != 0; /* hides what 'using' names in a base */
    return a->how < b->how;
}

/* f, if it names one function only. */
static RCC_Node *RCC_xonefn(RCC_State *S, RCC_Node *n) {
    RCC_Decl *d = RCC_xaddrofovl(S, n, NULL);
    RCC_Node *r;
    if (!d || (d->meth && !d->stat && !n->sub)) return NULL;
    if (d->meth && !d->stat) r = RCC_xmfnode(S, d);
    else { r = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL); r->u.d = d; if (n->sub || n->paren == 2) r = RCC_xaddr(S, r, NULL); }
    r->loc = n->loc;
    return r;
}

static RCC_CandIn *RCC_xmorecands(RCC_State *S, RCC_CandIn *in, int *cap) {
    RCC_CandIn *v = RCC_alloc(S, &S->tmp, (size_t)*cap * 2 * sizeof *v);
    memcpy(v, in, (size_t)*cap * sizeof *v);
    *cap *= 2;
    return v;
}

/* Chooses among the candidates. why: 1 none fits, 2 ambiguous. With RCC_I_OPER
   args are the one or two operands of an operator, even for members, and the
   chosen candidate is moved to in[0]. */
static RCC_Decl *RCC_xbest(RCC_State *S, RCC_CandIn *in, int nin, RCC_Targ *ex, int nex, RCC_Node *args, int nargs, int fl, uint32_t loc, int *why) {
    RCC_XCand small[32], *v = small, *best;
    RCC_Node *args0 = args, *rargs = NULL;
    int n = 0, i, j, k, nargs0 = nargs, oper = fl & RCC_I_OPER;
    (void)loc;
    if (nin > 32) v = RCC_alloc(S, &S->tmp, (size_t)nin * sizeof *v);
    for (i = 0; i < nin; i++) {
        RCC_Decl *d = in[i].d, *tm = NULL;
        RCC_Field *p;
        RCC_Node *a;
        RCC_Ics *c;
        int min, max, bad = 0, how = oper ? in[i].how : 0;
        for (j = 0; j < i && (in[j].d != d || (oper && in[j].how != how)); j++) {}
        if (j < i || !d->ty) continue;
        if (d->autoret == 3) continue; /* its type is being worked out right now */
        if (d->reqtok && !d->tm && !RCC_xreqok(S, d)) continue;
        args = args0;
        nargs = nargs0;
        if (oper) {
            if (how == 2) {
                if (!rargs) { RCC_Node *q = RCC_alloc(S, &S->tmp, sizeof *q); rargs = RCC_alloc(S, &S->tmp, sizeof *q); *rargs = *args0->next; *q = *args0; rargs->next = q; q->next = NULL; }
                args = rargs;
            }
            if (in[i].obj && !d->xobj) { in[i].obj = args; args = args->next; nargs--; }
        } else if (d->xobj && in[i].obj) { RCC_Node *q = RCC_alloc(S, &S->tmp, sizeof *q); *q = *in[i].obj; q->next = args; args = q; nargs++; }
        RCC_xarity(d, &min, &max);
        if (nargs < min || nargs > max) continue;
        if (d->tm) {
            tm = d;
            if (fl & RCC_I_GUIDE) { ex = in[i].ex; nex = in[i].nex; }
            d = RCC_xdeduce(S, d, ex, nex, args, nargs, in[i].obj, NULL, 0);
            if (d && fl & RCC_I_GUIDE && in[i].pat && !RCC_xsamepat(S, in[i].al, in[i].pat, d->ty->base->uq)) continue;
            if (!d || (d->expl && fl & RCC_I_NOEXPL)) continue;
            RCC_xarity(d, &min, &max);
            if (nargs < min || nargs > max) continue;
        } else if (nex && !(fl & RCC_I_GUIDE)) continue;
        if (fl & RCC_I_ENUMOP) { /* an operator on enums needs a parameter of the enum type */
            for (p = RCC_xparms(d), a = args; p && a && !(a->ty->isenum && RCC_xnoref(p->ty)->uq == a->ty->uq); p = p->next) a = a->next;
            if (!p || !a) continue;
        }
        c = RCC_alloc(S, &S->tmp, (size_t)(nargs + 2) * sizeof *c);
        v[n].hasobj = 0;
        k = 1;
        if (d->xobj) { if (!oper && in[i].obj) k = 0, v[n].hasobj = 1; }
        else if (in[i].obj && (oper || (d->meth && d->sp != RCC_SP_CTOR))) {
            v[n].hasobj = !oper;
            RCC_xobjics(S, d, in[i].in, in[i].obj, &c[oper ? k++ : 0]);
            if (c[k - 1].rank == RCC_CV_NO) continue;
        }
        for (p = RCC_xparms(d), a = args; a; a = a->next, k++) {
            if (!p) { c[k].rank = RCC_CV_DOTS; if (a->op == RCC_N_XBRACE) bad = 1; continue; }
            /* from {x}, only copying may not convert x to the class first */
            RCC_xics(S, a, p->ty, fl & RCC_I_LIST ? d->sp == RCC_SP_CTOR && d->ck >= 10 && (a->op == RCC_N_XBRACE || fl & RCC_I_NOUSER) ? RCC_I_NOUSER : 0 : fl & RCC_I_NOUSER, &c[k]);
            if (c[k].rank == RCC_CV_NO) { bad = 1; break; }
            if (d->sp == RCC_SP_CTOR && d->ck >= 10 && a->op == RCC_N_XBRACE && c[k].fn && c[k].fn->expl) { bad = 1; break; } /* T({x}) does not copy what only an explicit constructor makes of {x} */
            p = p->next;
        }
        if (bad) continue;
        if (how == 2) { RCC_Ics x = c[1]; c[1] = c[2]; c[2] = x; } /* in the order of the operands */
        for (j = 0; j < n; j++) if (v[j].d == d && v[j].how == how) break;
        if (j < n) continue;
        v[n].d = d;
        v[n].tm = tm;
        v[n].how = how;
        v[n].from = i;
        v[n++].c = c;
    }
    *why = 1;
    if (!n) return NULL;
    nargs = nargs0;
    best = &v[0];
    for (i = 1; i < n; i++) if (!RCC_xbetter(S, best, &v[i], nargs, fl)) best = &v[i];
    for (i = 0; i < n; i++)
        if (&v[i] != best && !RCC_xbetter(S, best, &v[i], nargs, fl)) {
            if (v[i].d == best->d) { if (v[i].how < best->how) best = &v[i]; continue; } /* == against itself, exchanged: as other compilers do */
            /* the same function, declared as a friend and again in its namespace */
            if (v[i].d->linkc && best->d->linkc && v[i].d->name == best->d->name && v[i].d->ty == best->d->ty) continue; /* extern "C" in two namespaces */
            if (v[i].d->ty == best->d->ty && v[i].d->sp == best->d->sp && RCC_xnsof(v[i].d->sc) == RCC_xnsof(best->d->sc) && !v[i].d->meth && !best->d->meth) { if (!best->d->btok) best = &v[i]; continue; }
            if (RCC_xbetter(S, &v[i], best, nargs, fl)) { best = &v[i]; i = -1; if (++S->x->notes > 1000) break; continue; }
            *why = 2;
            in[0].d = best->d;
            if (nin > 1) in[1].d = v[i].d;
            return NULL;
        }
    *why = 0;
    if (oper) in[0] = in[best->from];
    return best->d;
}

static void RCC_xargtypes(RCC_State *S, RCC_Buf *b, const RCC_Node *a) {
    RCC_puts(S, b, "(");
    for (; a; a = a->next) { RCC_xtyname(S, b, a->ty); if (a->next) RCC_puts(S, b, ", "); }
    RCC_puts(S, b, ")");
}

static void RCC_xnomatch(RCC_State *S, int why, const char *name, RCC_CandIn *in, int nin, RCC_Node *args, uint32_t loc) {
    RCC_Buf b = {0};
    char *s;
    int i;
    if (S->x->soft) RCC_error(S, loc, "no match");
    RCC_xargtypes(S, &b, args);
    if (why == 2 && nin > 1) for (i = 0; i < 2; i++) { RCC_puts(S, &b, "\n  candidate: "); RCC_puts(S, &b, RCC_xdeclstr(S, in[i].d)); }
    else for (i = 0; i < nin && i < 8; i++) { RCC_puts(S, &b, "\n  candidate: "); RCC_puts(S, &b, RCC_xdeclstr(S, in[i].d)); }
    RCC_putz(S, &b, "");
    s = RCC_strn(S, b.p, b.n > 1200 ? 1200 : b.n);
    free(b.p);
    RCC_error(S, loc, why == 2 ? "call of '%s' is ambiguous: %s" : "no matching function for call to '%s%s'", name, s);
}

/* ---- building conversions ---- */

static int RCC_xhasdtor(RCC_State *S, RCC_Type *t) {
    RCC_Cls *c;
    while (t->kind == RCC_ARRAY) t = t->base;
    c = RCC_xclsof(t);
    if (!c) return 0;
    RCC_xcomplete(S, t);
    return c->ntdtor;
}

/* The value of &C::f: two words, as the ABI has them. */
static RCC_Node *RCC_xmfnode(RCC_State *S, RCC_Decl *d) {
    RCC_Type *t = RCC_xmemptr(S, d->sc->cls->ty, d->ty);
    RCC_Node *n = RCC_node(S, RCC_N_XAGG, t, NULL, NULL), *a, *b;
    int arm = S->arch == RCC_ARM64;
    RCC_xneedret(S, d);
    if (d->virt) {
        RCC_xcomplete(S, d->sc->cls->ty);
        a = RCC_num(S, S->t_ptrdiff, 8 * (int64_t)RCC_xvslot(S, d->sc->cls, d) + !arm);
    } else {
        a = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
        a->u.d = d;
        a = RCC_node(S, RCC_N_CAST, S->t_ptrdiff, RCC_xaddr(S, a, NULL), NULL);
    }
    b = RCC_num(S, S->t_ptrdiff, d->virt && arm);
    n->b = RCC_node(S, RCC_N_XELT, S->t_ptrdiff, a, NULL);
    n->b->next = RCC_node(S, RCC_N_XELT, S->t_ptrdiff, b, NULL);
    n->b->next->u.i = 8;
    return n;
}

static RCC_Node *RCC_xrval(RCC_State *S, RCC_Node *n) {
    if (n->op == RCC_N_XOVL) {
        RCC_Decl *d = RCC_xaddrofovl(S, n, NULL);
        if (!d) RCC_error(S, n->loc, "cannot tell which overload of '%s' is meant", ((RCC_Ovl *)(void *)n->a)->y->name);
        if (d->meth && !d->stat) { if (!n->sub) RCC_error(S, n->loc, "a member function can only be called"); return RCC_xmfnode(S, d); }
        n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
        n->u.d = d;
    }
    if (n->ty->kind == RCC_ARRAY) {
        if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
        return RCC_xaddr(S, n, RCC_xptr(S, n->ty->base));
    }
    if (n->ty->kind == RCC_FUNC) return RCC_xaddr(S, n, NULL);
    if (n->op == RCC_N_VAR && n->ty->xk == RCC_XK_NULLPTR) return RCC_num(S, n->ty->uq, 0); /* always null */
    return n;
}



/* Could the value of n be changed by the conversion to t (which list initialization forbids)? */
static int RCC_xnarrows(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Type *f = n->ty->uq;
    int64_t v;
    int fi, ti;
    if (S->narrow && !S->x->soft) return 0;
    t = t->uq;
    if (f == t || n->ty->dep || t->dep) return 0;
    if (t->kind == RCC_BOOL && (RCC_xisptr(f) || f->xk == RCC_XK_MEMPTR)) return 1;
    fi = RCC_xcat(f) == RCC_C_INT || RCC_xcat(f) == RCC_C_ENUM;
    ti = RCC_xcat(t) == RCC_C_INT;
    if (RCC_isflo(f) && ti) return 1;
    if (RCC_isflo(f) && RCC_isflo(t)) return t->kind < f->kind && n->op != RCC_N_FCONST;
    if (fi && RCC_isflo(t)) return !RCC_xconstval(S, n, &v);
    if (!fi || !ti) return 0;
    if (f->isenum && !f->fixed && f->idx && t->kind != RCC_BOOL) { /* its values, and not all of the type it is stored as, must fit */
        const RCC_Type *p = &S->types[f->idx];
        if (RCC_sizeof(S, t) > RCC_sizeof(S, p) ? RCC_isunsigned(S, p) || !RCC_isunsigned(S, t) : RCC_sizeof(S, t) == RCC_sizeof(S, p) && RCC_isunsigned(S, p) == RCC_isunsigned(S, t)) return 0;
    }
    if (n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0 && n->u.fld->bitw + (RCC_isunsigned(S, f) && !RCC_isunsigned(S, t)) <= 8 * RCC_sizeof(S, t) && (RCC_isunsigned(S, f) || !RCC_isunsigned(S, t)) && t->kind != RCC_BOOL) return 0; /* all values of the bit-field fit */
    if (RCC_sizeof(S, t) > RCC_sizeof(S, f) && (RCC_isunsigned(S, f) || !RCC_isunsigned(S, t))) return 0;
    if (RCC_sizeof(S, t) == RCC_sizeof(S, f) && RCC_isunsigned(S, f) == RCC_isunsigned(S, t) && t->kind != RCC_BOOL) return 0;
    if (!RCC_xconstval(S, n, &v)) return 1;
    if (RCC_wrap(S, t, v) != v) return 1;
    return RCC_isunsigned(S, t) != RCC_isunsigned(S, f) && v < 0 && RCC_sizeof(S, t) == 8;
}

/* Applies a standard conversion between scalars. */
static RCC_Node *RCC_xscalar(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Type *f;
    n = RCC_xrval(S, n);
    f = n->ty->uq;
    t = t->uq;
    if (f == t) return RCC_xvc(n) ? RCC_node(S, RCC_N_CAST, t, n, NULL) : n;
    if (RCC_xopaque(S, n, t)) return RCC_xvecbits(S, n, t);
    if (t->xk == RCC_XK_MEMPTR) {
        if (RCC_xisnull0(n) || f->xk == RCC_XK_NULLPTR) {
            RCC_Node *r = t->kind == RCC_STRUCT ? RCC_node(S, RCC_N_XZERO, t, NULL, NULL) : RCC_num(S, t, -1);
            return n->op == RCC_N_CONST ? r : RCC_node(S, RCC_N_COMMA, t, n, r);
        }
        if (f->cls != t->cls) {
            RCC_Path w;
            int down = RCC_xbase(S, f->cls, t->cls, &w); /* only in a static_cast */
            if (!down) RCC_xbase(S, t->cls, f->cls, &w);
            if (w.n && w.off && !w.virt) {
                int64_t o = down ? -w.off : w.off;
                int s = S->f ? RCC_newslot(S, 16, 8) : 0;
                RCC_Node *q = RCC_slotnode(S, f, s), *r;
                if (n->op == RCC_N_CONST) return n->u.i == -1 ? RCC_num(S, t, -1) : RCC_num(S, t, n->u.i + o);
                if (t->kind != RCC_STRUCT) {
                    r = RCC_node(S, RCC_N_COND, t, RCC_node(S, RCC_EQ, S->x->t_bool, q, RCC_num(S, f, -1)), RCC_num(S, t, -1));
                    r->c = RCC_node(S, RCC_ADD, t, q, RCC_num(S, f, o));
                } else {
                    RCC_Node *a = RCC_node(S, RCC_ADD, RCC_xptr(S, S->t_ptrdiff), RCC_node(S, RCC_N_ADDR, RCC_xptr(S, S->t_ptrdiff), q, NULL), RCC_num(S, S->t_ptrdiff, 8));
                    RCC_Node *lv = RCC_node(S, RCC_N_DEREF, S->t_ptrdiff, a, NULL);
                    r = RCC_node(S, RCC_N_ASSIGN, S->t_ptrdiff, lv, RCC_node(S, RCC_ADD, S->t_ptrdiff, lv, RCC_num(S, S->t_ptrdiff, S->arch == RCC_ARM64 ? o * 2 : o)));
                    r = RCC_node(S, RCC_N_COMMA, t, r, RCC_slotnode(S, t, s));
                }
                r = RCC_node(S, RCC_N_XLET, t, n, r);
                r->u.i = s;
                return r;
            }
        }
        return RCC_node(S, RCC_N_CAST, t, n, NULL);
    }
    if (f->xk == RCC_XK_MEMPTR && t->kind == RCC_BOOL) {
        if (f->kind == RCC_STRUCT) {
            RCC_Node *p = RCC_xvc(n) ? n : RCC_xtemp(S, n), *lo;
            RCC_Type *w = S->t_ptrdiff, *pw = RCC_xptr(S, w);
            lo = RCC_node(S, RCC_N_DEREF, w, RCC_xaddr(S, p, pw), NULL);
            if (S->arch == RCC_ARM64) /* the first virtual function is at offset 0: the other word tells it from a null pointer */
                lo = RCC_node(S, RCC_OR, w, lo, RCC_node(S, RCC_AND, w, RCC_node(S, RCC_N_DEREF, w, RCC_xoffset(S, RCC_xaddr(S, p, pw), 8, pw), NULL), RCC_num(S, w, 1)));
            return RCC_node(S, RCC_NE, t, lo, RCC_num(S, w, 0));
        }
        return RCC_node(S, RCC_NE, t, n, RCC_num(S, f, -1));
    }
    if (f->xk == RCC_XK_MEMPTR) return RCC_node(S, RCC_N_CAST, t, n, NULL);
    if (f->xk == RCC_XK_NULLPTR) {
        if (n->op == RCC_N_CONST) return RCC_num(S, t, 0);
        return RCC_node(S, RCC_N_COMMA, t, n, RCC_num(S, t, 0));
    }
    if (RCC_xisptr(f) && RCC_xisptr(t) && RCC_xisclass(f->base) && RCC_xisclass(t->base) && f->base->uq != t->base->uq && RCC_xbase(S, f->base, t->base, NULL)) {
        RCC_xaccbase(S, f->base, t->base, n->loc);
        return RCC_xupcast(S, n, f->base, t->base, n->op == RCC_N_ADDR || (n->op == RCC_N_VAR && n->u.d->sp == 100), n->loc);
    }
    if (n->op == RCC_N_CONST && t->kind == RCC_PTR) return RCC_num(S, t, n->u.i);
    if (n->op == RCC_N_CONST && n->ty->kind == t->kind) { int64_t v = n->u.i; n = RCC_num(S, t, v); return n; }
    { RCC_Node *r = RCC_cast(S, n, t); if (r->op == RCC_N_CONST) r->sub = 0; return r; }
}

/* Applies the conversion function or constructor d to n. */
static RCC_Node *RCC_xapplyconv(RCC_State *S, RCC_Decl *d, RCC_Node *n, RCC_Type *t, uint32_t loc) {
    if (d->sp == RCC_SP_CONV) { if (RCC_xisclass(n->ty)) RCC_xaccess(S, RCC_xclsof(n->ty), d, n->ty, loc); return RCC_xcallfn(S, d, n, NULL, loc, 1); }
    {
        RCC_Node *a = RCC_alloc(S, &S->tmp, sizeof *a);
        *a = *n;
        a->next = NULL;
        return RCC_xmkctor(S, RCC_xnoref(t)->uq, d, a, loc);
    }
}

static void RCC_xbadconv(RCC_State *S, RCC_Node *n, RCC_Type *t, const char *what) {
    if (n->op == RCC_N_XOVL) RCC_error(S, n->loc, "no overload of '%s' matches type '%s'", ((RCC_Ovl *)(void *)n->a)->y->name, RCC_xtystr(S, t));
    RCC_error(S, n->loc, "cannot convert '%s' %s to '%s' in %s", RCC_xtystr(S, n->ty), RCC_xvc(n) == 1 ? "lvalue" : "rvalue", RCC_xtystr(S, t), what);
}

/* Implicit conversion of n to type t (or explicit with RCC_I_DIRECT). For a
   reference, the result is the glvalue it is bound to. */
static RCC_Node *RCC_xconvert(RCC_State *S, RCC_Node *n, RCC_Type *t, int fl, const char *what) {
    RCC_Type *f, *u;
    RCC_Ics c;
    int vc, dist;
    uint32_t loc = n->loc;
    if (n->ty->dep || t->dep || n->op == RCC_N_XDEP) {
        if (n->ty->xk == RCC_XK_OVL || n->ty->xk == RCC_XK_BRACE) { if (t->dep) { RCC_Node *r = RCC_xdepnode(S); r->ty = t; return r; } }
        else { RCC_Node *r = RCC_xdepnode(S); r->ty = t->dep ? t : S->x->t_dep; return r; }
    }
    if (n->op == RCC_N_XBRACE) return RCC_xbraceinit(S, t, n, fl, loc);
    if (n->op == RCC_N_XOVL) {
        RCC_Decl *d;
        u = RCC_xnoref(t);
        if (RCC_xisclass(u) || u->kind <= RCC_BOOL) {
            RCC_Node *r = RCC_xonefn(S, n);
            if (!r) RCC_xbadconv(S, n, t, what);
            return RCC_xconvert(S, r, t, fl, what);
        }
        d = RCC_xaddrofovl(S, n, u);
        if (!d) RCC_xbadconv(S, n, t, what);
        if (d->meth && !d->stat) { if (!n->sub) RCC_error(S, loc, "a member function can only be called"); n = RCC_xmfnode(S, d); }
        else { n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL); n->u.d = d; }
        n->loc = loc;
    }
    f = n->ty;
    if (!t->ref) {
        if (RCC_xisclass(t)) {
            RCC_Node *a;
            if (f->uq == t->uq && !RCC_xvc(n)) return n; /* already the value: no copy */
            a = RCC_alloc(S, &S->tmp, sizeof *a);
            *a = *n;
            a->next = NULL;
            if (f->uq == t->uq || (RCC_xisclass(f) && RCC_xbase(S, f, t, NULL)) || fl & RCC_I_DIRECT) return RCC_xconstruct(S, t, a, fl, loc);
            memset(&c, 0, sizeof c);
            RCC_xusercv(S, n, t, fl, &c);
            if (c.rank != RCC_CV_USER) RCC_xbadconv(S, n, t, what);
            if (c.amb) RCC_error(S, loc, "conversion of '%s' to '%s' is ambiguous", RCC_xtystr(S, f), RCC_xtystr(S, t));
            n = RCC_xapplyconv(S, c.fn, n, t, loc);
            return RCC_xconvert(S, n, t, fl | RCC_I_NOUSER, what);
        }
        if (RCC_xisclass(f)) {
            memset(&c, 0, sizeof c);
            if (!(fl & RCC_I_NOUSER)) RCC_xusercv(S, n, t, fl, &c); else c.rank = RCC_CV_NO;
            if (c.rank != RCC_CV_USER) RCC_xbadconv(S, n, t, what);
            if (c.amb) RCC_error(S, loc, "conversion of '%s' to '%s' is ambiguous", RCC_xtystr(S, f), RCC_xtystr(S, t));
            n = RCC_xapplyconv(S, c.fn, n, t, loc);
            return RCC_xconvert(S, n, t, fl | RCC_I_NOUSER, what);
        }
        if (t->kind == RCC_VOID) {
            if (f->kind != RCC_VOID && !(fl & RCC_I_CAST)) RCC_xbadconv(S, n, t, what);
            return n;
        }
        if (t->kind == RCC_ARRAY || t->kind == RCC_FUNC || f->kind == RCC_VOID) RCC_xbadconv(S, n, t, what);
        memset(&c, 0, sizeof c);
        RCC_xstdconv(S, f, t, n, &c);
        if (c.rank == RCC_CV_NO && !(fl & RCC_I_DIRECT && t->kind == RCC_BOOL && !t->isenum && f->xk == RCC_XK_NULLPTR)) RCC_xbadconv(S, n, t, what);
        return RCC_xscalar(S, n, t);
    }
    u = t->base;
    vc = RCC_xvc(n);
    if (f->kind == RCC_FUNC) vc = 1;
    if (RCC_xrelated(S, f, u, &dist)) {
        int ok = !(RCC_xcv(f) & ~RCC_xcv(u)), cr = t->ref == 1 && (RCC_xcv(u) & 3) == RCC_CONST;
        if (!ok || (t->ref == 1 && vc != 1 && !cr) || (t->ref == 2 && vc == 1 && f->kind != RCC_FUNC))
            RCC_error(S, loc, "cannot bind '%s' %s to '%s' in %s", RCC_xtystr(S, f), vc == 1 ? "lvalue" : "rvalue", RCC_xtystr(S, t), what);
        if (!vc || (n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0)) {
            if (vc && t->ref == 1 && !cr) RCC_error(S, loc, "cannot bind a bit-field to '%s'", RCC_xtystr(S, t));
            if (vc) n = RCC_node(S, RCC_N_CAST, f->uq, n, NULL);
            n = RCC_xtemp(S, n);
        }
        if (dist) { RCC_xaccbase(S, n->ty, u, loc); n = RCC_xbaselv(S, n, u, loc); }
        if (n->ty != u || RCC_xvc(n) != (t->ref == 2 && u->kind != RCC_FUNC ? 2 : 1)) n = RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, u)), u, t->ref == 2 && u->kind != RCC_FUNC ? 2 : 1);
        return n;
    }
    memset(&c, 0, sizeof c);
    RCC_xics(S, n, t, fl, &c);
    if (c.rank == RCC_CV_NO) RCC_xbadconv(S, n, t, what);
    if (c.rank == RCC_CV_USER && c.amb) RCC_error(S, loc, "conversion of '%s' to '%s' is ambiguous", RCC_xtystr(S, f), RCC_xtystr(S, t));
    if (c.rank == RCC_CV_USER && c.fn && c.fn->sp == RCC_SP_CONV && !c.tolref) {
        n = RCC_xapplyconv(S, c.fn, n, t, loc);
        return RCC_xconvert(S, n, t, fl | RCC_I_NOUSER, what);
    }
    n = RCC_xtemp(S, RCC_xconvert(S, n, u->uq, fl, what));
    if (n->ty != u || t->ref == 1) { RCC_Node *r = RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, u)), u, t->ref); n = r; }
    return n;
}

/* A condition: contextual conversion to bool. */
static RCC_Node *RCC_xbool(RCC_State *S, RCC_Node *n) {
    if (RCC_xisdep(n)) return n;
    if (n->ty->uq == S->x->t_bool) return n;
    return RCC_xconvert(S, n, S->x->t_bool, RCC_I_DIRECT, "condition");
}

/* ---- calls ---- */

/* Converts one argument to the parameter type t, in the form that calls want:
   references as pointers. */
static RCC_Node *RCC_xarg(RCC_State *S, RCC_Node *a, RCC_Type *t) {
    a = RCC_xconvert(S, a, t, 0, "argument");
    if (t->ref) return RCC_xaddr(S, a, t);
    if (RCC_xisclass(t)) return t->rec->byref ? RCC_xtemp(S, a) : a;
    return a;
}

/* An argument that matches "...". */
static RCC_Node *RCC_xdotsarg(RCC_State *S, RCC_Node *a) {
    if (RCC_xisdep(a)) return a;
    a = RCC_xrval(S, a);
    if (RCC_xisclass(a->ty) && S->x->c.uneval) return a; /* it may not be possible to copy it */
    if (RCC_xisclass(a->ty)) return RCC_xarg(S, a, a->ty->uq);
    if (a->ty->isenum) a = RCC_xscalar(S, a, a->ty->scoped ? (a->ty->under ? a->ty->under : RCC_INT_T(S)) : RCC_xpromoted(S, a->ty));
    if (a->ty->xk == RCC_XK_NULLPTR) return RCC_xscalar(S, a, S->t_voidp);
    if (a->ty->kind == RCC_FLOAT) return RCC_cast(S, a, &S->types[RCC_DOUBLE]);
    if (RCC_xpromoted(S, a->ty)) return RCC_xscalar(S, a, RCC_xpromoted(S, a->ty));
    return a;
}

/* Wraps a call node: references become glvalues. */
static RCC_Node *RCC_xresult(RCC_State *S, RCC_Node *n, RCC_Type *ret, uint32_t loc) {
    n->loc = loc;
    if (ret->ref) {
        n->ty = RCC_xptr(S, ret->base);
        n = RCC_node(S, RCC_N_DEREF, ret->base, n, NULL);
        n->sub2 = ret->ref == 2 && ret->base->kind != RCC_FUNC ? 2 : 1;
        n->loc = loc;
    } else n->ty = RCC_xisclass(ret) ? ret : ret->uq;
    return n;
}

/* The function type with 'this' as the first parameter. */
static RCC_Type *RCC_xabitype(RCC_State *S, const RCC_Decl *d) {
    RCC_Field f, v;
    RCC_Type *t = d->ty, *r;
    if (!d->meth || d->stat) return t;
    memset(&f, 0, sizeof f);
    f.ty = RCC_xptr(S, d->sc->cls->ty);
    f.next = t->params;
    if (d->variant == 2 && d->prim) { /* also takes the table of vtables */
        memset(&v, 0, sizeof v);
        v.ty = S->t_voidp;
        v.next = f.next;
        f.next = &v;
    }
    r = RCC_xfunc(S, t->base, &f, t->variadic, 0, 0);
    return r;
}

/* Calls d. args are the arguments as written; obj is the object expression. */
/* Has evaluating n no effect? */
static int RCC_xpure(const RCC_Node *n) {
    for (;; n = n->a) {
        if (n->op == RCC_N_VAR || n->op == RCC_N_CONST || n->op == RCC_N_FCONST || n->op == RCC_N_SLOT) return 1;
        if (n->op == RCC_ADD || n->op == RCC_SUB || n->op == RCC_MUL) { if (!RCC_xpure(n->b)) return 0; }
        else if (n->op != RCC_N_MEMBER && n->op != RCC_N_ADDR && n->op != RCC_N_CAST && n->op != RCC_N_DEREF) return 0;
    }
}

static RCC_Node *RCC_xcallfn(RCC_State *S, RCC_Decl *d, RCC_Node *obj, RCC_Node *args, uint32_t loc, int virt) {
    RCC_Node *n, *a, *next, **pa, *f;
    RCC_Field *p;
    RCC_Type *ft;
    int rhs1 = S->x->rhs1;
    S->x->rhs1 = 0;
    RCC_xneedret(S, d);
    if (d->del) RCC_xdeleted(S, d, loc);
    if (d->xobj) { /* the object is the first argument */
        if (!obj) RCC_error(S, loc, "'%s' needs an object", RCC_xdeclstr(S, d));
        a = RCC_alloc(S, &S->tmp, sizeof *a);
        *a = *obj;
        a->next = args;
        args = a;
        obj = NULL;
    }
    ft = d->ty;
    if (!RCC_xnothrowfn(S, d)) S->x->c.throws = 1;
    f = RCC_node(S, RCC_N_VAR, ft, NULL, NULL);
    f->u.d = d;
    f->loc = loc;
    n = RCC_node(S, RCC_N_CALL, ft->base, f, NULL);
    pa = &n->b;
    if (d->meth && !d->stat) {
        RCC_Node *o;
        if (!obj) RCC_error(S, loc, "'%s' needs an object", RCC_xdeclstr(S, d));
        if (!RCC_xvc(obj)) obj = RCC_xtemp(S, obj);
        o = RCC_xaddr(S, obj, NULL);
        if (obj->ty->uq != d->sc->cls->ty->uq) o = RCC_xupcast(S, o, obj->ty, d->sc->cls->ty, 1, loc);
        if (d->virt && virt && !(S->x->c.uneval)) {
            RCC_Node *v = RCC_node(S, RCC_N_XVCALL, RCC_xptr(S, RCC_xabitype(S, d)), NULL, NULL);
            if (!RCC_xsimple(o)) {
                int s = S->f ? RCC_newslot(S, 8, 8) : 0;
                RCC_Node *q = RCC_slotnode(S, o->ty, s);
                f = RCC_node(S, RCC_N_XLET, v->ty, o, v);
                f->u.i = s;
                o = q;
            } else f = v;
            v->a = o;
            v->u.d = d;
            n->a = f;
        } else f->ty = RCC_xabitype(S, d);
        *pa = o->next ? RCC_node(S, RCC_N_CAST, o->ty, o, NULL) : o;
        (*pa)->next = NULL;
        pa = &(*pa)->next;
    } else if (obj && !RCC_xsimple(obj)) { /* a static member through an object: still evaluated */
        n->c = obj;
    }
    p = RCC_xparms(d);
    if (!d->parms) p = ft->params;
    for (a = args; a; a = next) {
        next = a->next;
        a->next = NULL;
        if (p) { a = RCC_xarg(S, a, p->ty); p = p->next; }
        else if (ft->variadic) a = RCC_xdotsarg(S, a);
        else RCC_error(S, loc, "too many arguments for '%s'", RCC_xdeclstr(S, d));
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
    if (RCC_xisclass(ft->base) && !S->x->c.noinst && RCC_POS(S) != S->x->dend) RCC_xcomplete(S, ft->base);
    a = n->c;
    n->c = NULL;
    if (rhs1 && n->b && n->b->next && !n->b->next->next && !(RCC_xpure(n->b) && (RCC_xpure(n->b->next) || n->b->op == RCC_N_ADDR))) {
        RCC_Node *q = RCC_alloc(S, &S->tmp, sizeof *q), *v = RCC_node(S, RCC_N_XLET, n->ty, q, NULL);
        *q = *n->b->next;
        q->next = NULL;
        if (q->op == RCC_N_XTEMP) { /* the parameter is that very object */
            n->b->next = q;
            n = RCC_xresult(S, n, ft->base, loc);
            n = RCC_node(S, RCC_N_COMMA, n->ty, q, n);
            goto done;
        }
        v->u.i = S->f ? RCC_newslot(S, RCC_sizeof(S, q->ty), RCC_alignof(S, q->ty)) : 0;
        n->b->next = RCC_slotnode(S, q->ty, (int)v->u.i);
        v->b = RCC_xresult(S, n, ft->base, loc);
        v->ty = v->b->ty;
        n = v;
    } else n = RCC_xresult(S, n, ft->base, loc);
done:
    if (d->imm) n = RCC_ximmediate(S, n, loc);
    else if (S->x->nrefl && !S->x->fn.immloc && RCC_xatrun(S) && RCC_xconly(d->ty)) { S->x->fn.immloc = loc; S->x->fn.immwhy = "it needs reflections, which only exist in the compiler"; }
    if (a) n = RCC_node(S, RCC_N_COMMA, n->ty, a, n);
    return n;
}

/* The type a class template std::initializer_list<T> holds, or NULL. */
static RCC_Type *RCC_xilist(RCC_State *S, RCC_Type *t) {
    RCC_Decl *d = t->td;
    if (t->xk == RCC_XK_TID) { if (d->sc == S->x->std && !strcmp(d->name->name, "initializer_list")) return t->args[0].ty; return NULL; }
    if (!d || !d->from || !d->name || d->from->d->sc != S->x->std || strcmp(d->name->name, "initializer_list")) return NULL;
    return d->targs[0].ty;
}
