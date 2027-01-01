/* Templates. A template is kept as a position in the token array. To use it
   with some arguments, the parser goes back there with the names of the
   parameters bound to them. Only the types in the declaration of a function
   template, and the arguments of a partial specialization, are also parsed once
   with the parameters unknown: deduction matches against that pattern. */


static int RCC_xdeparg(const RCC_Targ *a) {
    int i;
    if (a->exp || a->k == RCC_A_EXPR) return 1;
    if (a->k == RCC_A_TYPE) return a->ty->dep;
    if (a->k == RCC_A_TMPL) return !a->d;
    if (a->k == RCC_A_PACK) for (i = 0; i < a->n; i++) if (RCC_xdeparg(&a->pack[i])) return 1;
    return 0;
}

static int RCC_xdepargs(const RCC_Targ *a, int n) { for (; n--; a++) if (RCC_xdeparg(a)) return 1; return 0; }

/* A permanent copy of an argument list. */
static RCC_Targ *RCC_xdupargs(RCC_State *S, const RCC_Targ *a, int n) {
    RCC_Targ *r = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *r);
    int i;
    if (n) memcpy(r, a, (size_t)n * sizeof *r);
    for (i = 0; i < n; i++) if (r[i].k == RCC_A_PACK) r[i].pack = RCC_xdupargs(S, a[i].pack, a[i].n);
    return r;
}

/* An expression that depends on parameters, as a template argument. */
/* The text of an expression that depends on template parameters. It tells such
   expressions apart, so parameters are written by number, and names that
   stand for the argument of an alias as that argument. */
static RCC_Sym *RCC_xspellkey(RCC_State *S, RCC_Tok *st, RCC_Tok *end) {
    RCC_Buf b = {0};
    RCC_Look l;
    RCC_Sym *y;
    const char *s;
    for (; st < end; st++) {
        const RCC_Decl *d = NULL;
        if (st->k == RCC_T_ID && st[-1].k != RCC_T_SCOPE && st[-1].k != '.' && st[-1].k != RCC_T_ARROW && RCC_xlookup(S, st->u.id, &l)) d = l.d;
        if (d && d->kind == RCC_D_PACK) { /* its elements */
            int i;
            for (i = 0; i < d->nelem; i++) {
                const RCC_Decl *e = d->elems[i];
                if (i) RCC_puts(S, &b, ", ");
                if (e->kind == RCC_D_TYPEDEF) RCC_xtyname(S, &b, e->ty);
                else RCC_puts(S, &b, e->kind == RCC_D_VAL ? e->val < 0 && e->asmname ? e->asmname : RCC_fmt(S, "0lld", (long long)e->val) : "?");
                if (e->isref) RCC_puts(S, &b, "...");
            }
        } else if (d && d->kind == RCC_D_VAL && d->building && (d->val >= 0 || d->asmname)) RCC_puts(S, &b, d->val >= 0 ? RCC_fmt(S, "0d", (int)d->val) : RCC_fmt(S, "(%s)", d->asmname));
        else if (d && d->kind == RCC_D_TYPEDEF && d->ty && d->ty->dep && !d->implicit) RCC_xtyname(S, &b, d->ty);
        else { int n = RCC_spell(st, &s); RCC_put(S, &b, s, (size_t)n); }
        RCC_put(S, &b, " ", 1);
    }
    RCC_putz(S, &b, "");
    y = RCC_intern(S, b.p);
    free(b.p);
    return y;
}

static RCC_Targ RCC_xdepexpr(RCC_State *S, RCC_Node *n, RCC_Tok *st, RCC_Tok *end) {
    RCC_Targ g;
    memset(&g, 0, sizeof g);
    g.k = RCC_A_EXPR;
    g.v = -1;
    if (n->op == RCC_N_XDEP && n->u.i && !n->a) { g.v = n->u.i - 1; return g; }
    g.key = RCC_xspellkey(S, st, end);
    return g;
}

static RCC_Type *RCC_xgroupfn(RCC_State *S, RCC_Type *f, RCC_Targ *nx) {
    RCC_Type k = *f;
    k.args = nx;
    k.nargs = 1;
    k.dep = 1;
    return RCC_xintern(S, &k);
}

/* ---- binding parameters to arguments ---- */

/* Are template arguments of type t kept as constant objects? */
static int RCC_xobjarg(const RCC_Type *t) { return RCC_xisclass(t) || t->kind == RCC_LDOUBLE; }

/* A template argument as a constant: v holds the bits of a floating one. */
static RCC_Node *RCC_xvalnode(RCC_State *S, RCC_Type *t, int64_t v) {
    double d;
    float f;
    uint32_t w = (uint32_t)v;
    if (t->kind == RCC_FLOAT) { memcpy(&f, &w, 4); return RCC_flt(S, t, f); }
    if (t->kind == RCC_DOUBLE) { memcpy(&d, &v, 8); return RCC_flt(S, t, d); }
    return RCC_num(S, t, v);
}

static RCC_Decl *RCC_xbindarg(RCC_State *S, RCC_Scp *s, RCC_Sym *name, const RCC_Targ *g) {
    RCC_Decl *d = RCC_newdecl(S, RCC_D_TYPEDEF, name, g->ty);
    int i;
    d->sc = s;
    d->tmplt = 1;
    switch (g->k) {
    case RCC_A_VAL: d->kind = RCC_D_VAL; d->val = g->v; break;
    case RCC_A_ADDR: {
        RCC_Arena old = S->tmp;
        RCC_Node *n;
        d->kind = RCC_D_VAL;
        S->tmp = S->perm; /* this node must stay */
        if (g->d) {
            n = RCC_node(S, RCC_N_VAR, g->d->ty, NULL, NULL);
            n->u.d = g->d;
            if (RCC_xobjarg(g->ty)) {}
            else if (g->d->ty->ref) n = RCC_xderef(S, RCC_node(S, RCC_N_CAST, RCC_xptr(S, g->d->ty->base), n, NULL), g->d->ty->base, 1);
            if (RCC_xobjarg(g->ty)) {}
            else if (g->ty->xk == RCC_XK_MEMPTR) n = RCC_xmfnode(S, g->d);
            else if (g->ty->ref) { if (g->v || n->ty != g->ty->base) n = RCC_xderef(S, RCC_xoffset(S, RCC_xaddr(S, n, NULL), g->v, RCC_xptr(S, g->ty->base)), g->ty->base, 1); }
            else n = RCC_xoffset(S, n->ty->kind == RCC_ARRAY ? RCC_xaddr(S, n, RCC_xptr(S, n->ty->base)) : RCC_xaddr(S, n, NULL), g->v, g->ty);
        } else n = RCC_xispmf(g->ty) ? RCC_node(S, RCC_N_XZERO, g->ty->uq, NULL, NULL) : RCC_xvalnode(S, g->ty, g->v);
        S->perm = S->tmp;
        S->tmp = old;
        d->init = n;
        break;
    }
    case RCC_A_TMPL: if (g->d) { d->kind = RCC_D_TMPL; d->tm = g->d->tm; } break;
    case RCC_A_EXPR: d->kind = RCC_D_VAL; d->ty = g->ty ? g->ty : S->x->t_dep; d->building = 1; d->val = g->v; if (g->v < 0) { d->val = -1; d->asmname = g->key ? g->key->name : NULL; } break;
    case RCC_A_PACK:
        d->kind = RCC_D_PACK;
        d->nelem = g->n;
        d->elems = RCC_alloc(S, &S->perm, (size_t)(g->n + 1) * sizeof *d->elems);
        for (i = 0; i < g->n; i++) { d->elems[i] = RCC_xbindarg(S, s, name, &g->pack[i]); d->elems[i]->isref = g->pack[i].exp; }
        break;
    }
    return d;
}

/* A scope in which the parameters of tm mean the arguments v. */
/* Another declaration of the template tm has default arguments, which may use
   the names that its parameters have there. */
static void RCC_xmergedefs(RCC_Tmpl *tm, const RCC_Tmpl *from) {
    int i, any = 0;
    for (i = 0; i < tm->np && i < from->np; i++) if (!tm->p[i].def && from->p[i].def) { tm->p[i].def = from->p[i].def; tm->p[i].defsc = from->p[i].defsc ? from->p[i].defsc : from->sc; any = 1; }
    for (i = 0; any && i < tm->np && i < from->np; i++) if (from->p[i].name && from->p[i].name != tm->p[i].name) tm->p[i].name2 = from->p[i].name;
}

static RCC_Scp *RCC_xtscope(RCC_State *S, RCC_Tmpl *tm, const RCC_Targ *v, RCC_Scp *up) {
    RCC_Scp *s = RCC_xnewscope(S, RCC_S_TPARM, up, NULL);
    int i;
    s->bind = RCC_alloc(S, &S->perm, (size_t)(tm->np * 2 + 1) * sizeof *s->bind);
    for (i = 0; i < tm->np; i++) {
        if (tm->p[i].name && v[i].k) {
            RCC_Decl *d = s->bind[s->nbind++] = RCC_xbindarg(S, s, tm->p[i].name, &v[i]);
            if (d->kind == RCC_D_PACK) d->val = tm->p[i].k == RCC_A_VAL;
            if (d->kind == RCC_D_TMPL && tm->p[i].tt && tm->p[i].tt->np && tm->p[i].tt->p[tm->p[i].tt->np - 1].def) d->from = tm->p[i].tt;
        }
        if (tm->p[i].name2 && v[i].k) s->bind[s->nbind++] = RCC_xbindarg(S, s, tm->p[i].name2, &v[i]);
    }
    if (tm->lc) { s->lc = tm->lc; s->snap = tm->snap; s->nsnap = tm->nsnap; s->pidx = tm->depth; s->infn = tm->memberof; }
    return s;
}

/* The type of the value parameter i, given the arguments v before it; for element k of a pack. */
static RCC_Type *RCC_xparmty(RCC_State *S, RCC_Tmpl *tm, int i, const RCC_Targ *v, int k) {
    RCC_Cx c;
    RCC_Decl a;
    RCC_Dcl dc;
    memset(&a, 0, sizeof a);
    RCC_xenter(S, &c, RCC_xtscope(S, tm, v, tm->sc), tm->p[i].tytok);
    if (tm->p[i].pack) S->x->c.pidx = k;
    RCC_xdeclarator(S, RCC_xdeclspec(S, &a), &dc, &a);
    RCC_xrestorecx(S, &c);
    return dc.ty->ref ? dc.ty : RCC_xdecayty(S, dc.ty);
}

/* The scalar or class that the type t of a value parameter, if it is just T, means with the i arguments v. */
static RCC_Type *RCC_xgiven(const RCC_Type *t, const RCC_Targ *v, int i) {
    if (t->xk != RCC_XK_PARAM || t->idx >= i || v[t->idx].k != RCC_A_TYPE || v[t->idx].exp) return NULL;
    t = v[t->idx].ty;
    return t->dep || t->ref || t->kind == RCC_ARRAY || t->kind == RCC_FUNC || RCC_xhasauto(t) ? NULL : t->uq;
}

/* Turns *g into an argument for parameter i, given the arguments before it. */
static int RCC_xfixarg(RCC_State *S, RCC_Tmpl *tm, int i, const RCC_Targ *v, RCC_Targ *g) {
    RCC_Tparm *p = &tm->p[i];
    RCC_Type *t = p->ty;
    if (p->k == RCC_A_TYPE) return g->k == RCC_A_TYPE;
    if (p->k == RCC_A_TMPL) return g->k == RCC_A_TMPL && (!g->d || p->tt->form == (g->d->tm->kind == RCC_TM_CONCEPT || g->d->tm->kind == RCC_TM_VAR ? g->d->tm->kind : g->d->tm->form));
    if (g->k == RCC_A_EXPR) return 1;
    if (g->k != RCC_A_VAL && g->k != RCC_A_ADDR) return 0;
    if (RCC_xgiven(t, v, i)) t = RCC_xgiven(t, v, i);
    else if (t->dep && !RCC_xhasauto(t)) {
        if (RCC_xdepargs(v, i)) return 1;
        t = RCC_xparmty(S, tm, i, v, p->pack ? (int)(g - v[i].pack) : 0);
    }
    if (g->ty == t || t->xk == RCC_XK_CTAD) return 1;
    if (g->ty && g->ty->ref && !t->ref && !RCC_xhasauto(t)) { /* the value of the object that was named */
        RCC_Node *n = RCC_xbindarg(S, tm->sc, S->x->y_this, g)->init;
        int ok;
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        ok = n && RCC_xconstant(S, RCC_xconvert(S, n, t, 0, "template argument"), t, g);
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        return ok;
    }
    if (t->ref && g->ty && !g->ty->ref && !t->dep) { /* written as the address of the object */
        if (g->k != RCC_A_ADDR || !g->d || g->v || !g->d->ty || (RCC_xuq(S, g->d->ty) != RCC_xuq(S, t->base) && (t->base->kind != RCC_FUNC || g->d->ty->kind != RCC_FUNC))) return 0;
        g->ty = t;
        return 1;
    }
    if (RCC_xhasauto(t)) { RCC_Targ q[1]; memset(q, 0, sizeof q); return t->dep || t->ref || !g->ty || t->uq->xk == RCC_XK_AUTO || t->xk == RCC_XK_DECLAUTO || RCC_xunify(S, t->uq, g->ty->uq, q, 1); }
    if (RCC_xisclass(g->ty) && !RCC_xisclass(t) && !g->ty->dep && !t->dep) { /* such as get<i>, where i is an integral_constant */
        RCC_Node *n = RCC_xbindarg(S, tm->sc, S->x->y_this, g)->init;
        RCC_Ics c;
        int ok = 0;
        if (!n) return 0;
        memset(&c, 0, sizeof c);
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        RCC_xics(S, n, t, 0, &c);
        if (c.rank != RCC_CV_NO) ok = RCC_xconstant(S, RCC_xconvert(S, n, t, 0, "template argument"), t, g);
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        return ok;
    }
    if (RCC_xisclass(g->ty) || RCC_xisclass(t)) return g->ty->uq == t->uq;
    if (g->ty->xk == RCC_XK_MEMPTR && t->xk == RCC_XK_MEMPTR && !g->ty->dep && !t->dep && g->ty->cls->uq != t->cls->uq) return 0; /* no conversion to a derived class */
    if (g->k == RCC_A_VAL && t->uq == g->ty->uq) { g->ty = t; return 1; }
    if (g->k == RCC_A_ADDR) { g->ty = t; return 1; }
    {
        RCC_Node *n = RCC_xvalnode(S, g->ty, g->v);
        int ok;
        RCC_xpushfn(S); /* never evaluated as part of the function around it */
        RCC_xevalfn(S);
        ok = !(S->std >= 2011 && RCC_xnarrows(S, n, t)) && RCC_xconstant(S, RCC_xconvert(S, n, t, RCC_I_DIRECT, "template argument"), t, g);
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        return ok;
    }
}

/* ---- parameters ---- */

/* < class T, int N, template<class> class C, class... Ts >; the current token is '<' */
static RCC_Tmpl *RCC_xtparms(RCC_State *S) {
    RCC_Tmpl *tm = RCC_alloc(S, &S->perm, sizeof *tm);
    RCC_Tparm v[128], *p;
    RCC_Tok *q;
    int n = 0, base = S->x->c.tpbase, gt = S->x->c.nogt, m, pidx = S->x->c.pidx;
    RCC_Decl *d;
    RCC_expect(S, '<');
    tm->sc = S->x->c.sc;
    S->x->c.nogt = 1;
    while (S->tok.k != '>') {
        if (n == 128) RCC_error(S, S->tok.loc, "too many template parameters");
        p = &v[n];
        memset(p, 0, sizeof *p);
        d = NULL;
        if (S->x->c.npack && S->tok.k != RCC_K_class && !(S->tok.k == RCC_K_typename && RCC_LA(S, 2) != RCC_T_SCOPE) && (m = RCC_xparampack(S, &q)) >= 0) { p->fix = m + 1; S->x->c.pidx = 0; }
        if (p->fix == 1) { /* template<T... v> with an empty T */
            p->k = S->tok.k == RCC_K_template ? RCC_A_TMPL : RCC_A_VAL;
            p->pack = 1;
            p->ty = S->x->t_dep;
            p->tt = tm;
            p->name = q[-1].k == RCC_T_ID && q[-2].k == RCC_T_ELLIPSIS ? q[-1].u.id : NULL;
            RCC_xseek(S, q);
            d = RCC_newdecl(S, p->k == RCC_A_VAL ? RCC_D_VAL : RCC_D_TMPL, p->name, p->ty);
            d->val = base + n;
            d->building = 1;
        } else if (S->tok.k == RCC_K_template) {
            RCC_Lctx *stk = S->x->c.lstk, *lc = S->x->c.lc;
            int sb = S->nscope, tb = S->x->c.tpbase;
            RCC_next(S);
            RCC_xnewlctx(S, S->x->c.lc);
            p->tt = RCC_xtparms(S);
            RCC_xpoplctx(S, stk);
            RCC_unbind(S, sb);
            S->x->c.lc = lc;
            S->x->c.tpbase = tb;
            p->tt->form = S->tok.k == RCC_K_concept ? RCC_TM_CONCEPT : S->tok.k == RCC_K_auto ? RCC_TM_VAR : 0;
            if (p->tt->form) RCC_XSINCE(S->tok.loc, 2026, "a template parameter for concepts or variables");
            else if (S->tok.k != RCC_K_class && S->tok.k != RCC_K_typename) RCC_error(S, S->tok.loc, "expected 'class'");
            if (S->tok.k == RCC_K_typename) RCC_XSINCE(S->tok.loc, 2017, "'typename' for a template parameter that is a template");
            RCC_next(S);
            p->k = RCC_A_TMPL;
            p->pack = (uint8_t)RCC_accept(S, RCC_T_ELLIPSIS);
            if (S->tok.k == RCC_T_ID) { p->name = S->tok.u.id; RCC_next(S); }
            if (p->tt->form == RCC_TM_CONCEPT && p->name) { p->name->con = 1; S->x->nconcept++; }
            d = RCC_newdecl(S, RCC_D_TMPL, p->name, NULL);
            d->tm = RCC_alloc(S, &S->perm, sizeof *d->tm);
            *d->tm = *p->tt;
            d->tm->kind = RCC_TM_PARAM;
            d->tm->d = d;
            d->tm->depth = base + n;
        } else if ((q = RCC_xconcepthere(S)) != NULL && q->k != RCC_K_auto && q->k != RCC_K_decltype) { /* template<C T> */
            p->k = RCC_A_TYPE;
            p->con = RCC_POS(S);
            RCC_xseek(S, q);
            p->pack = (uint8_t)RCC_accept(S, RCC_T_ELLIPSIS);
            if (S->tok.k == RCC_T_ID) { p->name = S->tok.u.id; RCC_next(S); }
            d = RCC_newdecl(S, RCC_D_TYPEDEF, p->name, RCC_xparmtype(S, base + n, p->pack));
        } else if ((S->tok.k == RCC_K_class || S->tok.k == RCC_K_typename) &&
                   (RCC_LA(S, 1) == ',' || RCC_LA(S, 1) == '>' || RCC_LA(S, 1) == '=' || RCC_LA(S, 1) == RCC_T_ELLIPSIS ||
                    (RCC_LA(S, 1) == RCC_T_ID && (RCC_LA(S, 2) == ',' || RCC_LA(S, 2) == '>' || RCC_LA(S, 2) == '=')))) {
            RCC_next(S);
            p->k = RCC_A_TYPE;
            p->pack = (uint8_t)RCC_accept(S, RCC_T_ELLIPSIS);
            if (S->tok.k == RCC_T_ID) { p->name = S->tok.u.id; RCC_next(S); }
            d = RCC_newdecl(S, RCC_D_TYPEDEF, p->name, RCC_xparmtype(S, base + n, p->pack));
        } else {
            RCC_Decl a;
            RCC_Dcl dc;
            RCC_Type *t;
            memset(&a, 0, sizeof a);
            p->k = RCC_A_VAL;
            p->tytok = RCC_POS(S);
            t = RCC_xdeclspec(S, &a);
            if (!t) RCC_error(S, S->tok.loc, "expected a template parameter");
            RCC_xdeclarator(S, t, &dc, &a);
            p->pack = dc.pack;
            p->name = dc.id.y;
            p->ty = dc.ty->ref ? dc.ty : RCC_xdecayty(S, dc.ty);
            if (dc.ty->xk == RCC_XK_AUTO) p->ty = dc.ty;
            if (p->fix) p->ty = S->x->t_dep; /* each has its own */
            if (dc.ty->xk == RCC_XK_CTAD) RCC_XSINCE(p->tytok->loc, 2020, "a template parameter of class type");
            if (RCC_xhasauto(dc.ty)) RCC_XSINCE(p->tytok->loc, 2017, "a template parameter of type 'auto'");
            if (p->ty->kind == RCC_FLOAT || p->ty->kind == RCC_DOUBLE || p->ty->kind == RCC_LDOUBLE || RCC_xisclass(p->ty)) RCC_XSINCE(p->tytok->loc, 2020, "a template parameter of this type");
            d = RCC_newdecl(S, RCC_D_VAL, p->name, p->ty);
            d->val = base + n;
            d->building = 1;
        }
        S->x->c.pidx = pidx;
        if (p->fix) tm->hasfix = 1;
        if (d->name) {
            d->isref = p->pack;
            RCC_xbindlocal(S, d);
        }
        if (RCC_accept(S, '=')) { /* parsed when it is needed */
            q = RCC_POS(S);
            p->def = q;
            for (;; q++) {
                RCC_Tok *e;
                if (q->k == '(' || q->k == '[' || q->k == '{') { q += q->len; continue; }
                if (q->k == '<' && (e = q[-1].k == ']' ? RCC_xangle(q) : RCC_xtargend(S, q)) != NULL) { q = e - 1; continue; }
                if (q->k == ',' || q->k == '>' || q->k == RCC_T_EOF || q->k == ';') break;
            }
            RCC_xseek(S, q);
        }
        if (p->pack) RCC_XSINCE(S->tok.loc, 2011, "a template with '...'");
        n++;
        if (S->tok.k != '>') RCC_expect(S, ',');
    }
    RCC_next(S);
    S->x->c.nogt = (uint8_t)gt;
    S->x->c.tpbase = base + n;
    tm->np = n;
    tm->p = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *tm->p);
    memcpy(tm->p, v, (size_t)n * sizeof *v);
    tm->req = RCC_xreqclause(S);
    RCC_xconstrain(S, tm);
    return tm;
}

/* ---- arguments ---- */

static RCC_Targ RCC_xonearg(RCC_State *S, int kind) {
    RCC_Targ g;
    RCC_Tok *st = RCC_POS(S), *e;
    RCC_Type *want = S->x->argty;
    S->x->argty = NULL;
    memset(&g, 0, sizeof g);
    if (kind != RCC_A_VAL && kind != RCC_A_TYPE && (S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE || (S->tok.k == '[' && RCC_LA(S, 1) == ':') || (S->tok.k == RCC_K_template && RCC_LA(S, 1) == '['))) { /* the name of a template? */
        RCC_Id id;
        RCC_Tmpl *tm;
        if (RCC_xid(S, &id, 0, NULL, NULL) && (S->tok.k == ',' || S->tok.k == '>' || S->tok.k == RCC_T_ELLIPSIS)) {
            tm = id.hasargs ? NULL : RCC_xtemplof(&id.l);
            if (!tm && !id.hasargs && id.l.d && id.l.d->kind == RCC_D_TYPEDEF && kind == RCC_A_TMPL && id.l.d->implicit && id.l.d->ty->td && id.l.d->ty->td->from) tm = id.l.d->ty->td->from;
            if (tm && tm->kind != RCC_TM_FUNC) {
                g.k = RCC_A_TMPL;
                g.d = tm->kind == RCC_TM_PARAM ? NULL : tm->d;
                g.v = tm->kind == RCC_TM_PARAM ? tm->depth : 0;
                return g;
            }
            if (kind == RCC_A_TMPL && id.dep) { g.k = RCC_A_TMPL; g.v = -1; return g; }
        }
        RCC_xseek(S, st);
    }
    if (kind == RCC_A_TYPE || (kind != RCC_A_VAL && RCC_xistype(S))) {
        g.k = RCC_A_TYPE;
        g.ty = RCC_xtypeid(S);
        if (S->tok.k == ',' || S->tok.k == '>' || S->tok.k == RCC_T_ELLIPSIS) return g;
        if (kind == RCC_A_TYPE) RCC_error(S, S->tok.loc, "expected ',' or '>' in template arguments");
        RCC_xseek(S, st);
    }
    {
        RCC_Node *n;
        int un = S->x->c.uneval;
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        S->x->c.uneval = 0;
        n = S->tok.k == '{' && want && !want->dep ? RCC_xbraces(S) : RCC_xassigncond(S);
        e = RCC_POS(S);
        if (st->k == '[' && st[1].k == ':' && e == st + st->len + 1 && !RCC_xmadespl(st)) RCC_error(S, st->loc, "a splice of an expression as a template argument needs parentheses");
        if (want && want->ref && RCC_xhasauto(want) && !RCC_xisdep(n)) want = RCC_xautotype(S, want, n, st->loc);
        if (want && want->xk == RCC_XK_CTAD && (n->op == RCC_N_XOVL || (n->op == RCC_N_XBRACE ? !RCC_xanydep(n->b) : !RCC_xisdep(n)))) {
            want = n->op == RCC_N_XBRACE ? RCC_xctad(S, want->td, n->b, 1, 0, st->loc) : RCC_xctad(S, want->td, n, 0, 0, st->loc);
            if (n->op == RCC_N_XOVL) n = RCC_xconvert(S, n, want, 0, "template argument");
        }
        if (n->op == RCC_N_XBRACE && !RCC_xanydep(n->b)) n = RCC_xconvert(S, n, want, 0, "template argument");
        if (want && RCC_xisclass(want) && n->op != RCC_N_XOVL && !RCC_xisdep(n) && !RCC_xisclass(n->ty)) { /* or it is meant for another overload */
            RCC_Ics c;
            memset(&c, 0, sizeof c);
            RCC_xics(S, n, want, 0, &c);
            if (c.rank == RCC_CV_NO) want = NULL;
        }
        if (RCC_xisdep(n) && n->op != RCC_N_XOVL) g = RCC_xdepexpr(S, n, st, e);
        else if (n->op == RCC_N_XOVL) {
            g.k = RCC_A_ADDR;
            g.d = RCC_xaddrofovl(S, n, want && (want->dep || RCC_xhasauto(want)) ? NULL : want);
            if (!g.d && want && want->ref) g.d = RCC_xaddrofovl(S, n, NULL);
            if (!g.d) RCC_error(S, n->loc, "cannot tell which overload is meant");
            g.ty = g.d->meth && !g.d->stat ? RCC_xmfnode(S, g.d)->ty : RCC_xptr(S, g.d->ty);
        } else if (want && want->ref && !want->dep && !RCC_xisdep(n)) { /* names an object */
            n = RCC_xconvert(S, n, want, 0, "template argument");
            if (!RCC_xconstant(S, RCC_xaddr(S, n, RCC_xptr(S, want->base)), RCC_xptr(S, want->base), &g)) RCC_error(S, st->loc, "template argument is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
            g.ty = want;
        } else if (!RCC_xconstant(S, n, want && !want->dep && (RCC_xisclass(n->ty) || RCC_xisclass(want)) ? want : NULL, &g)) RCC_error(S, st->loc, "template argument is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        S->x->c.uneval = (uint8_t)un;
        if (g.k == RCC_A_ADDR && g.d && g.d->temp) RCC_error(S, st->loc, "template argument refers to a temporary object");
    }
    return g;
}

/* Which parameter does argument number k belong to? */
static int RCC_xparmat(const RCC_Tmpl *tm, int k) {
    int i;
    for (i = 0; i < tm->np && k > 0; i++) {
        if (tm->p[i].pack && !tm->p[i].fix) return i + 1 == tm->np ? i : i + k;
        k -= tm->p[i].fix ? tm->p[i].fix - 1 : 1;
        if (k < 0) return i;
    }
    while (i < tm->np && tm->p[i].fix == 1) i++;
    return k ? i + k : i;
}

/* Fits a list as written to the parameters: collects packs, converts values
   and adds defaults. Returns 0 if they do not match. v has room for np. */
static int RCC_xcanon(RCC_State *S, RCC_Tmpl *tm, const RCC_Targ *a, int n, RCC_Targ *v, int partial) {
    int i, j = 0, k;
    for (i = 0; i < tm->np; i++) {
        RCC_Tparm *p = &tm->p[i];
        memset(&v[i], 0, sizeof v[i]);
        if (p->pack) {
            int cnt = p->fix && n - j >= p->fix ? p->fix - 1 : n - j;
            if (cnt < p->fix - 1 && !partial) return 0;
            if (cnt == 1 && a[j].k == RCC_A_PACK) { v[i] = a[j++]; continue; }
            v[i].k = RCC_A_PACK;
            v[i].n = cnt;
            v[i].pack = RCC_alloc(S, &S->perm, (size_t)(cnt + 1) * sizeof *v);
            for (k = 0; k < cnt; k++) { v[i].pack[k] = a[j++]; if (!RCC_xfixarg(S, tm, i, v, &v[i].pack[k])) return 0; }
        } else if (j < n) {
            v[i] = a[j++];
            if (v[i].exp) { RCC_Targ g = v[i]; g.exp = 0; if (g.k == RCC_A_EXPR) g.v = -1; if (g.k == RCC_A_TYPE) g.ty = S->x->t_dep; v[i] = g; j--; if (i + 1 == tm->np) v[i] = a[j++]; else if (!partial) { v[i] = a[j]; for (k = i + 1; k < tm->np; k++) { v[k] = g; if (tm->p[k].k == RCC_A_VAL) { memset(&v[k], 0, sizeof g); v[k].k = RCC_A_EXPR; v[k].v = -1; } } return 1; } continue; } /* an unknown number of arguments */
            if (!RCC_xfixarg(S, tm, i, v, &v[i])) return 0;
        } else if (p->def) {
            RCC_Cx c;
            RCC_Scp *s = RCC_xtscope(S, tm, v, p->defsc ? p->defsc : tm->sc);
            RCC_xenter(S, &c, s, p->def);
            S->x->c.dep = (uint8_t)RCC_xdepargs(v, i);
            S->x->c.nogt = 1;
            S->x->argty = p->k == RCC_A_VAL && p->ty->dep && !RCC_xhasauto(p->ty) && !S->x->c.dep ? RCC_xparmty(S, tm, i, v, 0) : p->ty;
            v[i] = RCC_xonearg(S, p->k);
            RCC_xrestorecx(S, &c);
            if (!RCC_xfixarg(S, tm, i, v, &v[i])) return 0;
        } else if (partial) return 1;
        else return 0;
    }
    return j == n;
}

/* The same for the template template parameter d, which can have default
   arguments of its own. */
static void RCC_xttargs(RCC_State *S, RCC_Decl *d, RCC_Tmpl *tm, RCC_Targ **out, int *n) {
    RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(d->from->np + 1) * sizeof *v), *w = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *w);
    uint32_t loc = S->tok.loc;
    int k = 0;
    RCC_xtargs(S, NULL, out, n);
    if (*n < d->from->np && RCC_xcanon(S, d->from, *out, *n, v, 1)) {
        while (k < d->from->np && v[k].k && v[k].k != RCC_A_PACK) k++;
        if (k > *n) *out = v, *n = k;
    }
    if (!RCC_xcanon(S, tm, *out, *n, w, 0)) RCC_error(S, loc, "wrong template arguments for '%s'", d->name->name);
    *out = w;
    *n = tm->np;
}

/* Parses <...>. With a template, the result fits its parameters. */
static void RCC_xtargs(RCC_State *S, RCC_Tmpl *tm, RCC_Targ **out, int *n) {
    RCC_Targ small[32], *v = small, *r;
    int cap = 32, cnt = 0, gt = S->x->c.nogt, i, j, kind = 0, old = S->x->c.pidx, un = S->x->c.uneval;
    uint32_t loc = S->tok.loc;
    const RCC_Tmpl *ft = S->x->argtm;
    S->x->argtm = NULL;
    RCC_expect(S, '<');
    S->x->c.nogt = 1;
    while (S->tok.k != '>') {
        RCC_Tok *st = RCC_POS(S), *e;
        int m = RCC_xexpand(S, &e);
        if (tm) { int q = tm->hasfix ? RCC_xparmat(tm, cnt) : cnt; kind = q < tm->np ? tm->p[q].k : tm->np && tm->p[tm->np - 1].pack ? tm->p[tm->np - 1].k : 0; }
        for (i = 0; i < (m < 0 ? 1 : m); i++) {
            if (m >= 0) { RCC_xseek(S, st); S->x->c.pidx = i; }
            if (cnt == cap) { RCC_Targ *w = RCC_alloc(S, &S->tmp, (size_t)cap * 2 * sizeof *w); memcpy(w, v, (size_t)cap * sizeof *w); v = w; cap *= 2; }
            S->x->argty = tm && cnt < tm->np && kind == RCC_A_VAL && !tm->hasfix ? tm->p[cnt].ty : NULL;
            if (tm && cnt >= tm->np && kind == RCC_A_VAL && !tm->p[tm->np - 1].ty->dep) S->x->argty = tm->p[tm->np - 1].ty;
            if (ft && ft->np) {
                const RCC_Tparm *p = &ft->p[cnt < ft->np ? cnt : ft->np - 1];
                RCC_Type *t = p->k == RCC_A_VAL && cnt < ft->np ? RCC_xgiven(p->ty, v, cnt) : NULL;
                if (t && RCC_xisclass(t)) { S->x->argty = t; kind = RCC_A_VAL; }
                else if (p->k == RCC_A_VAL && (cnt < ft->np || p->pack) && !p->ty->dep && (p->ty->xk == RCC_XK_CTAD || RCC_xisclass(p->ty) || (p->ty->ref && (S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE || S->tok.k == '*')))) { S->x->argty = p->ty; kind = RCC_A_VAL; }
            }
            if (tm && cnt < tm->np && S->x->argty && S->x->argty->dep && !RCC_xhasauto(S->x->argty)) {
                RCC_Type *t = RCC_xgiven(S->x->argty, v, cnt);
                int q = S->x->argty->idx;
                if (t) S->x->argty = t;
                else if (S->x->argty->xk == RCC_XK_PARAM && q < cnt && v[q].k == RCC_A_TYPE && v[q].ty->kind == RCC_FUNC && !v[q].ty->dep) S->x->argty = RCC_xptr(S, v[q].ty);
                else if ((S->tok.k == '&' || S->tok.k == '{') && !RCC_xdepargs(v, cnt)) {
                    for (j = 0; j < cnt && !tm->p[j].pack; j++) {}
                    if (j == cnt) S->x->argty = RCC_xparmty(S, tm, cnt, v, 0);
                }
            }
            v[cnt] = RCC_xonearg(S, kind);
            if (m < 0 && RCC_accept(S, RCC_T_ELLIPSIS)) v[cnt].exp = 1;
            else if (m >= 0 && RCC_xdeparg(&v[cnt])) v[cnt].exp = 1;
            cnt++;
        }
        if (m >= 0) { S->x->c.pidx = old; RCC_xseek(S, e); }
        if (S->tok.k == RCC_T_ELLIPSIS) RCC_next(S);
        if (S->tok.k != '>') RCC_expect(S, ',');
    }
    if (RCC_LA(S, 1) == '>' && RCC_POS(S)[1].fl & RCC_F_GLUE) RCC_XSINCE(S->tok.loc, 2011, "'>>' at the end of two templates");
    RCC_next(S);
    S->x->c.nogt = (uint8_t)gt;
    S->x->c.uneval = (uint8_t)un;
    if (tm && tm->kind != RCC_TM_PARAM) {
        r = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *r);
        if (!RCC_xcanon(S, tm, v, cnt, r, 0)) RCC_error(S, loc, "wrong template arguments for '%s'", tm->d && tm->d->name ? tm->d->name->name : "");
        *n = tm->np;
        *out = r;
        return;
    }
    *n = cnt;
    *out = RCC_xdupargs(S, v, cnt);
}

/* ---- matching types ---- */

static int RCC_xsetarg(RCC_State *S, RCC_Targ *v, int n, int64_t i, const RCC_Targ *g) {
    (void)S;
    if (i < 0 || i >= n) return 1;
    if (!v[i].k) { uint8_t pk = v[i].exp; v[i] = *g; v[i].exp = pk; return 1; }
    if (v[i].k == RCC_A_VAL && g->k == RCC_A_VAL) return v[i].v == g->v;
    { RCC_Targ a = v[i], b = *g; a.exp = b.exp = 0; if (a.k == RCC_A_ADDR && b.k == RCC_A_ADDR) a.ty = b.ty; return RCC_xsameargs(&a, &b, 1); }
}

static int RCC_xisbaseof(RCC_Type *a, const RCC_Type *p) { /* a specialization of the template that p names? */
    return RCC_xisclass(a) && a->td && a->td->from && a->td->from->d == p->td;
}

/* Does t mention one of the template parameters from ... to - 1? Unclear cases count as no. */
static int RCC_xmentions(const RCC_Type *t, int from, int to);
static int RCC_xmentarg(const RCC_Targ *a, int n, int from, int to);

/* The parameters that a pack expansion stands for. */
static int RCC_xunifypack(RCC_State *S, RCC_Type *pt, const RCC_Targ *pa, const RCC_Targ *a, int na, RCC_Targ *v, int n) {
    RCC_Targ *t = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *t), **pk = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *pk);
    int i, k;
    for (i = 0; i < na; i++) {
        for (k = 0; k < n; k++) { t[k] = v[k]; if (v[k].exp) { memset(&t[k], 0, sizeof *t); t[k].exp = 1; if (v[k].k == RCC_A_PACK && i < v[k].n && !(v[k].v)) { t[k] = v[k].pack[i]; t[k].exp = 1; } } }
        if (a[i].k == RCC_A_TYPE && pt) { if (!RCC_xunify(S, pt, a[i].ty, t, n)) return 0; }
        else if (pa) { RCC_Targ q = *pa, e = a[i]; q.exp = e.exp = 0; if (!RCC_xunifyargs(S, &q, 1, &e, 1, t, n)) return 0; }
        else return 0;
        for (k = 0; k < n; k++) {
            if (!v[k].exp) { v[k] = t[k]; continue; }
            if (!t[k].k) continue;
            if (!pk[k]) pk[k] = RCC_alloc(S, &S->perm, (size_t)(na + 1) * sizeof **pk);
            pk[k][i] = t[k];
            pk[k][i].exp = a[i].exp;
        }
    }
    for (k = 0; k < n; k++) {
        if (!v[k].exp) continue;
        if (v[k].k == RCC_A_PACK && !v[k].v && !(na > v[k].n && pk[k] && pk[k][v[k].n].k) && !(pt ? RCC_xmentions(pt, k, k + 1) : RCC_xmentarg(pa, 1, k, k + 1))) continue; /* written out, and not in this pattern */
        if (na && !pk[k]) continue;
        if (!na) { /* an empty expansion: mentions of the pack mean no elements */
            RCC_Type *q = pt;
            if (v[k].k) { continue; }
            if (q) { while (q->xk != RCC_XK_PARAM && q->base) q = q->base; if (!(q->xk == RCC_XK_PARAM && q->idx == k)) continue; }
            else if (!(pa->k == RCC_A_EXPR && pa->v == k) && !(pa->k == RCC_A_TYPE && pa->ty->xk == RCC_XK_PARAM && pa->ty->idx == k)) continue;
        } else if (v[k].k == RCC_A_PACK && !v[k].v) { if (v[k].n > na) return 0; }
        else if (v[k].k == RCC_A_PACK) { if (v[k].n != na || !RCC_xsameargs(v[k].pack, pk[k], na)) return 0; continue; }
        memset(&v[k], 0, sizeof *v);
        v[k].k = RCC_A_PACK;
        v[k].exp = 1;
        v[k].n = na;
        v[k].v = 1; /* complete */
        v[k].pack = na ? pk[k] : RCC_alloc(S, &S->perm, sizeof **pk);
    }
    return 1;
}

static int RCC_xunifyargs(RCC_State *S, const RCC_Targ *p, int np, const RCC_Targ *a, int na, RCC_Targ *v, int n) {
    int i;
    for (i = 0; i < np; i++) {
        if (p[i].exp && p[i].k != RCC_A_PACK && na > i && a[na - 1].k == RCC_A_PACK) { /* compare with the plain list */
            int m = na - 1 + a[na - 1].n;
            RCC_Targ *w = RCC_alloc(S, &S->tmp, (size_t)(m + 1) * sizeof *w);
            memcpy(w, a, (size_t)(na - 1) * sizeof *w);
            memcpy(w + na - 1, a[na - 1].pack, (size_t)a[na - 1].n * sizeof *w);
            a = w;
            na = m;
        }
        if (p[i].exp && p[i].k != RCC_A_PACK) return RCC_xunifypack(S, p[i].k == RCC_A_TYPE ? p[i].ty : NULL, &p[i], a + i, na - i, v, n);
        if (i >= na) return 0;
        if (a[i].exp && a[i].k != RCC_A_PACK && !(p[i].exp)) return 0;
        switch (p[i].k) {
        case RCC_A_TYPE: if (a[i].k != RCC_A_TYPE || !RCC_xunify(S, p[i].ty, a[i].ty, v, n)) return 0; break;
        case RCC_A_VAL: if (a[i].k != RCC_A_VAL || a[i].v != p[i].v) return 0; break;
        case RCC_A_EXPR:
            if (a[i].k != RCC_A_VAL && a[i].k != RCC_A_ADDR && a[i].k != RCC_A_EXPR) return 0;
            if (p[i].v >= 0 && !RCC_xsetarg(S, v, n, p[i].v, &a[i])) return 0;
            if (p[i].v < 0 && a[i].k == RCC_A_EXPR && a[i].v >= 0) return 0; /* N is not the same as -M */
            break;
        case RCC_A_TMPL:
            if (a[i].k != RCC_A_TMPL) return 0;
            if (p[i].d ? p[i].d != a[i].d : !RCC_xsetarg(S, v, n, p[i].v, &a[i])) return 0;
            break;
        case RCC_A_PACK:
            { int j = 0; while (j + 1 < p[i].n && !p[i].pack[j].exp) j++; if (j + 1 < p[i].n && a[i].k == RCC_A_PACK) break; } /* <T..., U...>: not deduced */
            if (a[i].k != RCC_A_PACK || !RCC_xunifyargs(S, p[i].pack, p[i].n, a[i].pack, a[i].n, v, n)) return 0;
            break;
        default: if (!RCC_xsameargs(&p[i], &a[i], 1)) return 0;
        }
    }
    return i == na;
}

/* Finds arguments that turn the pattern p into the type a. */
static int RCC_xunify(RCC_State *S, RCC_Type *p, RCC_Type *a, RCC_Targ *v, int n) {
    RCC_Targ g;
    const RCC_Field *f, *q;
    int pq, aq;
    if (!p->dep && (p == a || !RCC_xhasauto(p))) return p == a;
    memset(&g, 0, sizeof g);
    pq = RCC_xcv(p);
    aq = RCC_xcv(a);
    if (p->xk == RCC_XK_PARAM || p->xk == RCC_XK_AUTO) {
        if (pq & ~aq) return 0;
        g.k = RCC_A_TYPE;
        g.ty = pq ? RCC_xqualto(S, a, aq & ~pq) : a;
        return RCC_xsetarg(S, v, n, p->xk == RCC_XK_AUTO ? 0 : p->idx, &g);
    }
    if (p->kind == RCC_DEPENDENT && p->xk != RCC_XK_TID && p->xk != RCC_XK_TTPARAM) return 1; /* cannot be deduced here */
    if (p->ref != a->ref) return 0;
    if (p->kind != RCC_ARRAY && pq != aq && !(p->kind == RCC_FUNC)) return 0;
    p = p->uq;
    a = a->uq;
    if (p->xk == RCC_XK_MEMPTR) {
        if (a->xk != RCC_XK_MEMPTR || !RCC_xunify(S, p->cls, a->cls, v, n)) return 0;
        if (p->base->xk == RCC_XK_PARAM && a->base->kind == RCC_FUNC) { g.k = RCC_A_TYPE; g.ty = a->base; return RCC_xsetarg(S, v, n, p->base->idx, &g); }
        return RCC_xunify(S, p->base, a->base, v, n);
    }
    if (RCC_xisvec(p) || RCC_xisvec(a)) return p == a;
    switch (p->kind) {
    case RCC_PTR: return a->kind == RCC_PTR && a->xk == p->xk && RCC_xunify(S, p->base, a->base, v, n);
    case RCC_ARRAY:
        if (a->kind != RCC_ARRAY) return 0;
        if (p->args) {
            if (a->len < 0 && !a->args) return 0;
            if (p->args->k == RCC_A_EXPR && p->args->v >= 0) {
                if (a->args) g = *a->args;
                else { g.k = RCC_A_VAL; g.ty = S->t_size; g.v = a->len; }
                if (!RCC_xsetarg(S, v, n, p->args->v, &g)) return 0;
            }
        } else if (p->len != a->len || a->args) return 0;
        return RCC_xunify(S, p->base, a->base, v, n);
    case RCC_FUNC:
        if (a->kind != RCC_FUNC || a->variadic != p->variadic || a->fq != p->fq) return 0;
        if (p->nargs) { /* noexcept(N) */
            if (p->args->k == RCC_A_EXPR && p->args->v >= 0) { g.k = RCC_A_VAL; g.ty = S->x->t_bool; g.v = a->scoped; if (!RCC_xsetarg(S, v, n, p->args->v, &g)) return 0; }
        } else if (p->scoped && !a->scoped) return 0;
        if (!RCC_xunify(S, p->base, a->base, v, n)) return 0;
        for (f = p->params, q = a->params; f; f = f->next, q = q->next) {
            if (!f->pack && q && f->ty->ref == 2 && f->ty->base->xk == RCC_XK_PARAM && !RCC_xcv(f->ty->base) && q->ty->ref == 1) { /* T && also takes lvalues */
                if (!RCC_xunify(S, f->ty->base, q->ty, v, n)) return 0;
                continue;
            }
            if (f->pack) {
                RCC_Targ *r;
                int c = 0, i;
                const RCC_Field *k;
                if (f->next) return 1; /* a pack that is not at the end */
                for (k = q; k; k = k->next) c++;
                r = RCC_alloc(S, &S->tmp, (size_t)(c + 1) * sizeof *r);
                for (i = 0; i < c; i++, q = q->next) { r[i].k = RCC_A_TYPE; r[i].ty = q->ty; r[i].exp = q->pack; }
                return RCC_xunifypack(S, f->ty, NULL, r, c, v, n);
            }
            if (!q || q->pack || !RCC_xunify(S, f->ty, q->ty, v, n)) return 0;
        }
        return !q;
    }
    if (p->xk == RCC_XK_TID) {
        if (a->xk == RCC_XK_TID) return a->td == p->td && RCC_xunifyargs(S, p->args, p->nargs, a->args, a->nargs, v, n);
        return RCC_xisbaseof(a, p) && RCC_xunifyargs(S, p->args, p->nargs, a->td->targs, a->td->ntargs, v, n);
    }
    if (p->xk == RCC_XK_TTPARAM) { /* C<args...> */
        const RCC_Targ *aa;
        int na, i;
        RCC_Decl *d;
        RCC_Targ *fl;
        if (a->xk == RCC_XK_TTPARAM) { aa = a->args; na = a->nargs; d = NULL; }
        else if (a->xk == RCC_XK_TID) { aa = a->args; na = a->nargs; d = a->td; }
        else if (RCC_xisclass(a) && a->td->from) { aa = a->td->targs; na = a->td->ntargs; d = a->td->from->d; }
        else return 0;
        g.k = RCC_A_TMPL;
        g.d = d;
        g.v = d ? 0 : a->idx;
        if (!RCC_xsetarg(S, v, n, p->idx, &g)) return 0;
        if (na && aa[na - 1].k == RCC_A_PACK) { /* compare the plain lists */
            int m = na - 1 + aa[na - 1].n;
            fl = RCC_alloc(S, &S->tmp, (size_t)(m + 1) * sizeof *fl);
            for (i = 0; i < na - 1; i++) fl[i] = aa[i];
            for (; i < m; i++) fl[i] = aa[na - 1].pack[i - na + 1];
            aa = fl;
            na = m;
        }
        if (na > p->nargs && d && !(p->nargs && p->args[p->nargs - 1].exp)) na = p->nargs; /* the rest are defaults */
        return RCC_xunifyargs(S, p->args, p->nargs, aa, na, v, n);
    }
    return p == a;
}

/* Do the parameters that two equal argument lists are made of have the same types? b may have more special ones. */
static int RCC_xsamevals(RCC_State *S, const RCC_Tmpl *a, const RCC_Tmpl *b, int more) {
    int i;
    for (i = 0; i < a->npargs && i < b->npargs; i++) {
        const RCC_Targ *p = &a->pargs[i], *q = &b->pargs[i];
        RCC_Type *t, *u;
        RCC_Targ v[1];
        if (p->k != RCC_A_EXPR || q->k != RCC_A_EXPR || p->v < 0 || q->v < 0) continue;
        t = a->p[p->v].ty;
        u = b->p[q->v].ty;
        memset(v, 0, sizeof v);
        if (t != u && !(more && !t->dep && !u->dep && (RCC_xhasauto(t) || t->xk == RCC_XK_CTAD) && !t->ref && !u->ref && RCC_xunify(S, t->uq, u->uq, v, 1))) return !RCC_xhasauto(t) && !RCC_xhasauto(u);
    }
    return 1;
}

/* template<class T, T n>: finds T from the type of the value that n was given. */
static void RCC_xvaltypes(RCC_State *S, RCC_Tmpl *tm, RCC_Targ *v) {
    int i, j;
    if (S->std < 2017) return;
    for (i = 0; i < tm->np; i++) {
        RCC_Type *t = tm->p[i].ty;
        RCC_Targ *r;
        if (tm->p[i].k != RCC_A_VAL || !t->dep || RCC_xhasauto(t)) continue;
        for (j = 0; j < i; j++) if (!v[j].k && RCC_xmentions(t, j, j + 1)) break;
        if (j == i) continue;
        if (v[i].k == RCC_A_VAL || v[i].k == RCC_A_ADDR) { if (v[i].ty) RCC_xunify(S, t, v[i].ty, v, tm->np); continue; }
        if (v[i].k != RCC_A_PACK) continue;
        r = RCC_alloc(S, &S->tmp, (size_t)(v[i].n + 1) * sizeof *r);
        for (j = 0; j < v[i].n && (r[j].ty = v[i].pack[j].ty) != NULL; j++) r[j].k = RCC_A_TYPE;
        if (j == v[i].n) RCC_xunifypack(S, t, NULL, r, j, v, tm->np);
    }
}

/* Matches a class, or if it does not fit, one of its bases. */
static RCC_Type *RCC_xunifybase(RCC_State *S, RCC_Type *p, RCC_Type *a, RCC_Targ *v, int n) {
    RCC_Targ *t = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *t), *w = NULL;
    RCC_Type *best = NULL;
    RCC_Cls *c;
    int i;
    memcpy(t, v, (size_t)n * sizeof *t);
    if (RCC_xunify(S, p, a, t, n)) { memcpy(v, t, (size_t)n * sizeof *t); return a; }
    if ((p->xk != RCC_XK_TID && p->xk != RCC_XK_TTPARAM) || !RCC_xisclass(a) || !RCC_xcomplete(S, a)) return NULL;
    c = RCC_xclsof(a);
    for (i = 0; i < c->nbase; i++) {
        RCC_Type *r;
        memcpy(t, v, (size_t)n * sizeof *t);
        r = RCC_xunifybase(S, p, RCC_xqualto(S, c->base[i].ty, RCC_xcv(a)), t, n);
        if (!r || (best && (r->uq == best->uq || RCC_xbase(S, best, r, NULL)))) continue; /* a base of what matches already */
        if (best && !RCC_xbase(S, r, best, NULL)) return NULL;
        best = r;
        if (!w) w = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *w);
        memcpy(w, t, (size_t)n * sizeof *t);
    }
    if (best) memcpy(v, w, (size_t)n * sizeof *t);
    return best;
}

static int RCC_xmentarg(const RCC_Targ *a, int n, int from, int to) {
    for (; n--; a++) {
        if (a->k == RCC_A_TYPE && RCC_xmentions(a->ty, from, to)) return 1;
        if (a->k == RCC_A_EXPR && a->v >= from && a->v < to) return 1;
        if (a->k == RCC_A_TMPL && !a->d && a->v >= from && a->v < to) return 1;
        if (a->k == RCC_A_PACK && RCC_xmentarg(a->pack, a->n, from, to)) return 1;
    }
    return 0;
}

static int RCC_xmentions(const RCC_Type *t, int from, int to) {
    const RCC_Field *p;
    for (;; t = t->base) {
        if (!t->dep) return 0;
        if ((t->xk == RCC_XK_PARAM || t->xk == RCC_XK_TTPARAM) && t->idx >= from && t->idx < to) return 1;
        if (t->nargs && RCC_xmentarg(t->args, t->nargs, from, to)) return 1;
        if (t->kind == RCC_ARRAY && t->args && RCC_xmentarg(t->args, 1, from, to)) return 1;
        if (t->cls && RCC_xmentions(t->cls, from, to)) return 1;
        if (t->kind == RCC_FUNC) for (p = t->params; p; p = p->next) if (RCC_xmentions(p->ty, from, to)) return 1;
        if (t->xk != RCC_XK_MEMPTR && t->kind != RCC_PTR && t->kind != RCC_ARRAY && t->kind != RCC_FUNC) return 0;
    }
}

/* One parameter of a function template against an argument of a call. */
/* The type t with the qualifiers that a conversion to p adds: T const * takes a U *. */
static RCC_Type *RCC_xaddcv(RCC_State *S, RCC_Type *p, RCC_Type *t) {
    if (!RCC_xisptr(p) || !RCC_xisptr(t) || t->base->kind == RCC_FUNC) return t;
    return RCC_xptr(S, RCC_xqual(S, RCC_xaddcv(S, p->base->uq, t->base), RCC_xcv(p->base)));
}

/* Can a template parameter be deduced from the type t, or from one of the arguments a? */
static int RCC_xdeducible(const RCC_Type *t, const RCC_Targ *a, int n) {
    const RCC_Field *p;
    for (; n--; a++) {
        if (a->k == RCC_A_TYPE ? RCC_xdeducible(a->ty, NULL, 0) : a->k == RCC_A_PACK ? RCC_xdeducible(NULL, a->pack, a->n) : a->k == RCC_A_EXPR ? a->v >= 0 : a->k == RCC_A_TMPL && !a->d) return 1;
    }
    if (!t || !t->dep) return 0;
    if (t->xk == RCC_XK_TID) return RCC_xdeducible(NULL, t->args, t->nargs);
    if (t->xk == RCC_XK_DEPNAME || t->xk == RCC_XK_DEP) return 0;
    if (t->xk || !t->base || t->args) return 1;
    for (p = t->kind == RCC_FUNC ? t->params : NULL; p; p = p->next) if (RCC_xdeducible(p->ty, NULL, 0)) return 1;
    return RCC_xdeducible(t->base, NULL, 0);
}

static int RCC_xdeducearg(RCC_State *S, RCC_Type *p, RCC_Node *a, RCC_Targ *v, int n) {
    RCC_Type *t = a->ty;
    if (!p->dep || !RCC_xdeducible(p, NULL, 0)) return 1;
    if (a->op == RCC_N_XBRACE) {
        RCC_Type *q = RCC_xnoref(p), *el = RCC_xilist(S, q->uq);
        RCC_Node *e;
        if (el) { for (e = a->b; e; e = e->next) if (!RCC_xdeducearg(S, el, e, v, n)) return 0; return 1; }
        if (q->kind == RCC_ARRAY && p->ref) {
            if (q->args && q->args->k == RCC_A_EXPR && q->args->v >= 0) { RCC_Targ g; memset(&g, 0, sizeof g); g.k = RCC_A_VAL; g.ty = S->t_size; g.v = RCC_xelemcount(a); if (!RCC_xsetarg(S, v, n, q->args->v, &g)) return 0; }
            for (e = a->b; e; e = e->next) if (!RCC_xdeducearg(S, q->base->kind == RCC_ARRAY ? RCC_xref(S, q->base, 2) : q->base->uq, e, v, n)) return 0;
        }
        return 1;
    }
    if (a->op == RCC_N_XOVL) { /* only if exactly one of the functions fits */
        RCC_Ovl *o = RCC_OVL(a);
        RCC_Fl *f;
        RCC_Targ *t1 = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *t1), *ok = NULL;
        RCC_Type *q = RCC_xnoref(p);
        int cnt = 0;
        int ptr = a->sub || a->paren == 2 || !p->ref, lv = !ptr && p->ref == 2 && q->xk == RCC_XK_PARAM && !q->quals; /* T&&: T is a reference to the function */
        if (o->hasargs) {
            RCC_Decl *d = RCC_xaddrofovl(S, a, NULL);
            if (!d) return 1;
            memcpy(t1, v, (size_t)n * sizeof *t1);
            if (RCC_xunify(S, q->uq, lv ? RCC_xref(S, d->ty, 1) : !ptr ? d->ty : d->meth && !d->stat ? RCC_xmemptr(S, d->sc->cls->ty, d->ty) : RCC_xptr(S, d->ty), t1, n)) memcpy(v, t1, (size_t)n * sizeof *t1);
            return 1; /* a function that does not fit is found out later */
        }
        for (f = o->l.fn; f; f = f->next) {
            RCC_Type *ft;
            if (f->d->tm) return 1;
            ft = f->d->ty;
            if (!ft) continue;
            memcpy(t1, v, (size_t)n * sizeof *t1);
            if (RCC_xunify(S, q->uq, lv ? RCC_xref(S, ft, 1) : !ptr ? ft : f->d->meth && !f->d->stat ? RCC_xmemptr(S, f->d->sc->cls->ty, ft) : RCC_xptr(S, ft), t1, n)) { cnt++; ok = t1; t1 = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *t1); }
        }
        if (cnt == 1) memcpy(v, ok, (size_t)n * sizeof *ok);
        return cnt > 0;
    }
    if (p->ref) {
        if (p->ref == 2 && p->base->xk == RCC_XK_PARAM && !p->base->quals && RCC_xvc(a) == 1) return RCC_xunify(S, p->base, RCC_xref(S, t, 1), v, n);
        p = p->base;
        t = RCC_xqual(S, t, RCC_xcv(p));
    } else {
        t = RCC_xdecayty(S, t);
        p = p->uq;
    }
    if (RCC_xisptr(p) && RCC_xisptr(t)) {
        RCC_Type *pb = p->base, *tb = t->base;
        if (pb->kind == RCC_FUNC && tb->kind == RCC_FUNC) return RCC_xunify(S, pb, tb, v, n);
        return RCC_xunifybase(S, pb, RCC_xaddcv(S, p, t)->base, v, n) != NULL;
    }
    if (p->xk == RCC_XK_MEMPTR && t->xk == RCC_XK_MEMPTR && t->base->kind != RCC_FUNC) t = RCC_xmemptr(S, t->cls, RCC_xqual(S, t->base, RCC_xcv(p->base)));
    return RCC_xunifybase(S, p, t, v, n) != NULL;
}

/* ---- specializations ---- */

static RCC_Spec **RCC_xspecslot(RCC_State *S, RCC_Tmpl *tm, const RCC_Targ *a, int n) {
    struct RCC_XState *x = S->x;
    uint32_t h = RCC_xarghash(a, n, (uint32_t)((uintptr_t)tm >> 4));
    RCC_Spec *s, **p;
    int i;
    if (x->nspecs >= x->mspecs) {
        int m = x->mspecs ? x->mspecs * 2 : 4096;
        RCC_Spec **v = RCC_xrealloc(S, NULL, (size_t)m * sizeof *v), *next;
        memset(v, 0, (size_t)m * sizeof *v);
        for (i = 0; i < x->mspecs; i++) for (s = x->specs[i]; s; s = next) { next = s->next; s->next = v[s->h & (uint32_t)(m - 1)]; v[s->h & (uint32_t)(m - 1)] = s; }
        free(x->specs);
        x->specs = v;
        x->mspecs = m;
    }
    for (p = &x->specs[h & (uint32_t)(x->mspecs - 1)]; (s = *p) != NULL; p = &s->next) if (s->h == h && s->tm == tm && s->n == n && RCC_xsameargs(s->args, a, n)) return p;
    s = *p = RCC_alloc(S, &S->perm, sizeof *s);
    s->tm = tm;
    s->h = h;
    s->args = RCC_xdupargs(S, a, n);
    s->n = n;
    x->nspecs++;
    return p;
}

/* A template with arguments, as a type. */
static RCC_Type *RCC_xspecialize(RCC_State *S, RCC_Decl *t, RCC_Targ *args, int n, uint32_t loc) {
    RCC_Tmpl *tm = t->tm;
    RCC_Spec *s;
    RCC_Decl *d;
    RCC_Cls *c;
    RCC_Type *ty;
    int dep = RCC_xdepargs(args, n);
    if (tm->kind == RCC_TM_PARAM) return RCC_xtid(S, NULL, tm->depth, args, n);
    if (tm->builtin) { /* __make_integer_seq<S, T, N> */
        RCC_Targ v[3];
        int64_t i;
        if (dep) return RCC_xdeptype(S, RCC_XK_DEP);
        if (tm->builtin == 2) { /* __type_pack_element<N, T...> */
            const RCC_Targ *p = n > 1 && args[1].k == RCC_A_PACK ? args[1].pack : args + 1;
            int cnt = n > 1 && args[1].k == RCC_A_PACK ? args[1].n : n - 1;
            if (args[0].v < 0 || args[0].v >= cnt) RCC_error(S, loc, "there is no type %d in this pack", (int)args[0].v);
            return p[args[0].v].ty;
        }
        v[0].v = args[2].v;
        memset(v + 1, 0, 2 * sizeof *v);
        v[1] = args[1];
        v[2].k = RCC_A_PACK;
        v[2].n = (int)v[0].v;
        v[2].pack = RCC_alloc(S, &S->perm, (size_t)(v[2].n + 1) * sizeof *v);
        for (i = 0; i < v[2].n; i++) { v[2].pack[i].k = RCC_A_VAL; v[2].pack[i].ty = args[1].ty; v[2].pack[i].v = i; }
        return RCC_xspecialize(S, args[0].d, v + 1, 2, loc);
    }
    if (n != tm->np || (n && !args[n - 1].k)) { RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v); if (!RCC_xcanon(S, tm, args, n, v, 0)) RCC_error(S, loc, "wrong template arguments for '%s'", t->name->name); args = v; n = tm->np; }
    if (tm->kind == RCC_TM_ALIAS) {
        RCC_Cx k;
        RCC_Decl a;
        s = dep ? NULL : *RCC_xspecslot(S, tm, args, n);
        if (s && s->d) return s->d->ty;
        memset(&a, 0, sizeof a);
        if (!dep && !RCC_xfits(S, tm, args, NULL)) RCC_error(S, loc, "the constraints of '%s' are not satisfied", t->name->name);
        RCC_xnest(S, loc);
        RCC_xenter(S, &k, RCC_xtscope(S, tm, args, tm->sc), tm->tok);
        S->x->c.dep = (uint8_t)dep;
        if (tm->body) { RCC_xseek(S, tm->body); RCC_xattrs(S, &a); RCC_xseek(S, tm->tok); }
        ty = RCC_xtypeid(S);
        RCC_xattrs(S, &a);
        if (a.vecsize) ty = RCC_xvector(S, ty, a.vecsize, loc);
        RCC_xrestorecx(S, &k);
        S->x->instdepth--;
        if (s) s->d = RCC_newdecl(S, RCC_D_TYPEDEF, NULL, ty);
        return ty;
    }
    if (tm->kind != RCC_TM_CLASS) RCC_error(S, loc, "'%s' is not a class template", t->name->name);
    if (dep) return RCC_xtid(S, tm->d, 0, args, n);
    s = *RCC_xspecslot(S, tm, args, n);
    if (s->d) return s->d->ty;
    if (!RCC_xfits(S, tm, s->args, NULL)) RCC_error(S, loc, "the constraints of '%s' are not satisfied", t->name->name);
    if (s->d) return s->d->ty;
    {
        RCC_Scp *old = S->x->c.sc, *up;
        int lc = S->x->linkc;
        S->x->c.sc = tm->sc;
        S->x->linkc = 0;
        up = RCC_xtscope(S, tm, s->args, tm->sc);
        c = RCC_xnewclass(S, tm->isunion ? RCC_UNION : RCC_STRUCT, t->name, up);
        d = c->d;
        d->sc = tm->sc;
        d->from = tm;
        d->targs = s->args;
        d->ntargs = n;
        d->loc = t->loc;
        d->hidden = t->hidden;
        c->intmpl = 1;
        c->incomplete = !tm->body;
        s->d = d;
        S->x->c.sc = old;
        S->x->linkc = lc;
    }
    return c->ty;
}

/* The partial specialization that fits the arguments best, and in *v the
   arguments for its own parameters. */
static RCC_Tmpl *RCC_xpickpart(RCC_State *S, RCC_Tmpl *tm, const RCC_Targ *args, int n, RCC_Targ **out, uint32_t loc) {
    RCC_Tmpl *p, *best = NULL;
    RCC_Targ *bv = NULL;
    int amb = 0;
    RCC_xnest(S, loc);
    for (p = tm->parts; p; p = p->nextpart) {
        RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(p->np + 1) * sizeof *v);
        RCC_Soft s;
        volatile int ok = 0;
        int i;
        for (i = 0; i < p->np; i++) v[i].exp = p->p[i].pack;
        if (!RCC_xunifyargs(S, p->pargs, p->npargs, args, n, v, p->np)) continue;
        if (RCC_TRY(S, s)) { /* the rest of the pattern must make sense, too */
            RCC_Cx k;
            RCC_Targ *w;
            int m;
            RCC_xvaltypes(S, p, v);
            for (i = 0; i < p->np; i++) {
                v[i].exp = 0;
                if (v[i].k == RCC_A_PACK) v[i].v = 0;
                if (!v[i].k && p->p[i].pack) { v[i].k = RCC_A_PACK; v[i].pack = RCC_alloc(S, &S->perm, sizeof *v); }
                if (!v[i].k) break;
                if (v[i].k == RCC_A_PACK) { int q; for (q = 0; q < v[i].n; q++) { v[i].pack[q].exp = 0; if (!RCC_xfixarg(S, p, i, v, &v[i].pack[q])) break; } if (q < v[i].n) break; }
                else if (!RCC_xfixarg(S, p, i, v, &v[i])) break;
            }
            if (i == p->np) {
                RCC_xenter(S, &k, RCC_xtscope(S, p, v, p->sc), p->pargtok);
                RCC_xtargs(S, tm, &w, &m);
                ok = m == n && RCC_xsameargs(w, args, n);
                RCC_xrestorecx(S, &k);
            }
            RCC_xsoftout(S, &s, 0);
        } else RCC_xsoftout(S, &s, 1);
        if (!ok || !RCC_xfits(S, p, v, NULL)) continue;
        if (best) { /* which one is more special? */
            RCC_Targ *t = RCC_alloc(S, &S->tmp, (size_t)(best->np + p->np + 1) * sizeof *t);
            int pb, bp;
            for (i = 0; i < best->np; i++) t[i].exp = best->p[i].pack;
            pb = RCC_xunifyargs(S, best->pargs, best->npargs, p->pargs, p->npargs, t, best->np) && RCC_xsamevals(S, best, p, 1);
            memset(t, 0, (size_t)(best->np + p->np) * sizeof *t);
            for (i = 0; i < p->np; i++) t[i].exp = p->p[i].pack;
            bp = RCC_xunifyargs(S, p->pargs, p->npargs, best->pargs, best->npargs, t, p->np) && RCC_xsamevals(S, p, best, 1);
            if (bp && pb && (i = RCC_xconcmp(S, best, NULL, p, NULL)) != 0) { if (i > 0) continue; pb = 1; bp = 0; }
            if (bp && !pb) continue;
            amb = pb == bp;
            if (amb) continue;
        }
        best = p;
        bv = v;
    }
    S->x->instdepth--;
    if (amb) RCC_error(S, loc, "partial specializations of '%s' are ambiguous", tm->d->name->name);
    *out = bv;
    return best;
}

/* template<class T> template<class U> struct A<T>::B { ... }; is the
   definition of the member template tm of a specialization of A, or of a
   partial specialization of it: struct A<T>::B<U *> { ... }; The same for
   variables. Whatever was seen earlier is not looked at again. */
static void RCC_xattachtm(RCC_State *S, RCC_Tmpl *tm) {
    RCC_Scp *s = tm->d->sc;
    RCC_Tok *p, *st, *e;
    RCC_Oml *o;
    RCC_Cx k;
    RCC_Tmpl *u, **q;
    RCC_Decl a;
    RCC_Dcl dc;
    int var = tm->kind == RCC_TM_VAR;
    if (!s || s->kind != RCC_S_CLASS || !s->cls->intmpl) return;
    while ((o = RCC_xomlfor(S, s->cls, tm->d->name, !var, &s, &p, tm->seen)) != NULL) {
        tm->seen = o;
        if (p->k == RCC_K_template) {
            RCC_xenter(S, &k, s, p);
            S->x->c.dep = 1;
            RCC_next(S);
            u = RCC_xtparms(S);
            u->kind = tm->kind;
            u->tok = st = RCC_POS(S);
            u->sc = s;
            u->d = tm->d;
            if (var) {
                memset(&a, 0, sizeof a);
                RCC_xdeclarator(S, RCC_xdeclspec(S, &a), &dc, &a);
                if (dc.id.hasargs) { u->pargs = dc.id.args; u->npargs = dc.id.nargs; for (u->pargtok = st; !(u->pargtok->k == RCC_T_ID && u->pargtok->u.id == tm->d->name && u->pargtok[1].k == '<'); u->pargtok++) {} u->pargtok++; }
            } else {
                for (p = st; p->k != '{' && p->k != ':'; p += p->k == '(' ? p->len + 1 : 1) if (p[-1].k == RCC_T_SCOPE && p->u.id == tm->d->name && p[1].k == '<') {
                    u->pargtok = p + 1;
                    if ((e = RCC_xangle(p + 1)) == NULL) break;
                    RCC_xseek(S, p + 1);
                    RCC_xtargs(S, tm, &u->pargs, &u->npargs);
                    p = e - 1;
                }
                u->body = p - (p[-1].k == RCC_T_ID && p[-1].u.id == S->x->y_final);
            }
            RCC_xrestorecx(S, &k);
            if (u->pargtok) {
                u->prim = tm;
                for (q = &tm->parts; *q && !((*q)->npargs == u->npargs && RCC_xsameargs((*q)->pargs, u->pargs, u->npargs) && RCC_xsamecon(*q, u)); q = &(*q)->nextpart) {}
                if (*q) u->nextpart = (*q)->nextpart; /* declared in the class */
                *q = u;
            } else if (u->np == tm->np && !tm->body) {
                RCC_xmergeparms(tm, u);
                tm->p = u->p;
                tm->tok = st;
                tm->sc = s;
                tm->body = u->body;
            }
        }
        s = tm->d->sc;
    }
}

/* Parses the body of a class template specialization. */
static int RCC_xinstcls(RCC_State *S, RCC_Cls *c) {
    RCC_Tmpl *tm = c->d->from, *p;
    RCC_Targ *v = NULL;
    RCC_Soft *soft = S->x->soft;
    RCC_Cx k;
    RCC_Decl b;
    int expl = S->x->expl;
    RCC_xattachtm(S, tm);
    if (c->picking && c->picking <= S->x->instdepth) return 0; /* needed to find out which specialization it is */
    c->picking = S->x->instdepth + 1;
    p = tm->parts ? RCC_xpickpart(S, tm, c->d->targs, c->d->ntargs, &v, c->d->loc) : NULL;
    c->picking = 0;
    if (p) c->sc->up = RCC_xtscope(S, p, v, p->sc);
    else {
        p = tm;
        if (c->incomplete && p->body) c->sc->up = RCC_xtscope(S, p, c->d->targs, tm->sc); /* the definition may name the parameters differently */
    }
    if (!p->body) return 0;
    c->d->alt = p->d;
    c->part = p;
    c->pargs = v ? v : c->d->targs;
    if (!tm->isplain) S->x->soft = NULL;
    S->x->expl = 0;
    RCC_xnest(S, c->d->loc);
    RCC_xenter(S, &k, c->sc->up, p->tok);
    c->d->start = p->tok;
    c->dflacc = S->tok.k == RCC_K_class;
    memset(&b, 0, sizeof b);
    RCC_next(S);
    if (RCC_xattrs(S, &b) & RCC_A_PACKED) c->packed = 1;
    c->d->align = b.align;
    RCC_xseek(S, p->body);
    RCC_xclassbody(S, c);
    RCC_xrestorecx(S, &k);
    S->x->instdepth--;
    S->x->expl = expl;
    S->x->soft = soft;
    return 1;
}

/* A variable template with arguments; NULL if they are not known yet. */
static RCC_Decl *RCC_xvarspec(RCC_State *S, RCC_Decl *t, RCC_Targ *args, int n, uint32_t loc) {
    RCC_Tmpl *tm = t->tm, *p;
    RCC_Spec *s;
    RCC_Targ *v = NULL;
    RCC_Decl *d, a;
    RCC_Dcl dc;
    RCC_Type *ty;
    RCC_Cx k;
    RCC_Scp *sc;
    if (RCC_xdepargs(args, n)) return NULL;
    s = *RCC_xspecslot(S, tm, args, n);
    if (s->d) return s->d;
    if (!RCC_xfits(S, tm, s->args, NULL)) RCC_error(S, loc, "the constraints of '%s' are not satisfied", t->name->name);
    RCC_xattachtm(S, tm);
    p = tm->parts ? RCC_xpickpart(S, tm, s->args, n, &v, loc) : NULL;
    if (!p) p = tm;
    sc = RCC_xtscope(S, p, p != tm ? v : s->args, p->sc);
    memset(&a, 0, sizeof a);
    RCC_xenter(S, &k, sc, p->tok);
    ty = RCC_xdeclspec(S, &a);
    RCC_xdeclarator(S, ty, &dc, &a);
    d = RCC_xnewdecl(S, RCC_D_VAR, t->name, a.cexpr ? RCC_xqual(S, dc.ty, RCC_CONST) : dc.ty);
    d->loc = t->loc;
    d->sc = t->sc;
    d->ns = sc;
    d->from = tm;
    d->targs = s->args;
    d->ntargs = n;
    d->cexpr = a.cexpr;
    d->inlvar = 1;
    d->defined = 1;
    d->linkc = 0;
    if (S->tok.k == '=' || S->tok.k == '{' || S->tok.k == '(') d->btok = d->start = RCC_POS(S);
    s->d = d;
    RCC_xrestorecx(S, &k);
    return d;
}

/* Fills in a function that comes from a template: the current token starts its
   declaration, and the names of the parameters are bound. */
static RCC_Decl *RCC_xfnspec(RCC_State *S, RCC_Decl *t, const RCC_Targ *args, int n, RCC_Scp *sc) {
    RCC_Decl a, *d;
    RCC_Dcl dc;
    RCC_Type *ty;
    RCC_Tmpl *tm = t->tm;
    RCC_Cls *c = t->sc && t->sc->kind == RCC_S_CLASS && (t->meth || t->stat) ? t->sc->cls : NULL;
    RCC_Decl *inh = t->inherit;
    S->x->c.fr = t;
    memset(&a, 0, sizeof a);
    if (tm->lambda) { RCC_xlambdafn(S, &dc, &a, t, args + (n - tm->nauto), tm->nauto, 0); }
    else {
        if (c && t->meth) S->x->c.thisty = c->ty;
        a.is_static = t->stat;
        ty = RCC_xdeclspec(S, &a);
        if (inh) { const RCC_Decl *o = inh; while (o->inherit) o = o->inherit; S->x->c.sc = o->sc; } /* the name in the declaration */
        if (tm->nauto) {
            RCC_La la = S->x->la;
            memset(&S->x->la, 0, sizeof la);
            S->x->la.a = args + (n - tm->nauto);
            S->x->la.n = tm->nauto;
            S->x->la.armed = 1;
            RCC_xdeclarator(S, ty, &dc, &a);
            S->x->la = la;
        } else RCC_xdeclarator(S, ty, &dc, &a);
    }
    if (dc.ty->kind != RCC_FUNC) RCC_error(S, t->loc, "the arguments do not fit '%s'", t->name ? t->name->name : "");
    d = RCC_newdecl(S, RCC_D_FUNC, t->name, dc.ty);
    d->loc = t->loc;
    d->sc = t->sc;
    d->ns = sc;
    d->from = tm;
    d->targs = RCC_xdupargs(S, args, n);
    d->ntargs = n;
    d->sp = t->sp;
    d->meth = t->meth;
    d->stat = t->stat;
    d->xobj = t->xobj;
    d->is_static = t->is_static;
    d->linkc = 0;
    d->inherit = inh;
    d->lam = t->lam;
    d->implicit = t->inherit != NULL;
    d->del = t->del;
    d->dflt = t->dflt;
    d->parms = NULL;
    d->implicit2 = t->implicit == 2;
    if (t->friendof) d->friendof = t->friendof;
    if (d->meth) RCC_xaddthis(S, d, c);
    if (RCC_xhasauto(dc.ty->base)) d->autoret = 1;
    RCC_xfillfn(S, d, &dc, &a);
    d->is_inline |= t->is_inline;
    d->cexpr |= t->cexpr;
    d->expl = a.expl;
    d->forced |= t->forced;
    d->hidden |= t->hidden;
    { /* defaults may be given in another declaration than the one that was read */
        const RCC_Field *q = t->meth ? t->parms ? t->parms->next : NULL : t->parms;
        RCC_Field *p;
        for (p = dc.parms; p && q && !q->pack; p = p->next, q = q->next) if (!p->def) p->def = q->def;
    }
    d->btok = inh ? NULL : tm->body;
    d->defined = (uint8_t)(tm->body || t->dflt || t->del || inh);
    if (d->sp == RCC_SP_CTOR && c && dc.parms && dc.parms->ty->ref == 0 && dc.parms->ty->uq == c->ty && !dc.parms->next) RCC_error(S, d->loc, "a constructor cannot take its own class by value");
    return d;
}

/* The specialization of a function template for complete arguments. */
static RCC_Decl *RCC_xapplyargs(RCC_State *S, RCC_Decl *t, RCC_Targ *args, int n) {
    RCC_Spec *s = *RCC_xspecslot(S, t->tm, args, n);
    RCC_Decl *d;
    RCC_Cx k;
    RCC_Scp *sc;
    if (s->d) return s->d;
    RCC_xnest(S, t->loc);
    sc = RCC_xtscope(S, t->tm, s->args, t->tm->sc);
    if (!RCC_xfits(S, t->tm, s->args, sc)) RCC_error(S, t->loc, "the constraints of '%s' are not satisfied", t->name ? t->name->name : "");
    RCC_xenter(S, &k, sc, t->tm->tok);
    S->x->c.uneval = 0;
    d = t->tm->guess ? RCC_xguessed(S, t, s->args, n) : RCC_xfnspec(S, t, s->args, n, sc);
    RCC_xrestorecx(S, &k);
    if (t->tm->reqp) { d->ns = sc; d->reqtok = t->tm->req2; if (!RCC_xreqok(S, d)) RCC_error(S, t->loc, "the constraints of '%s' are not satisfied", t->name ? t->name->name : ""); }
    S->x->instdepth--;
    s->d = d;
    return d;
}

/* ---- deduction ---- */

/* Finds the arguments of the function template t for a call (args), or for a
   function type (want), or for a conversion function to the type want (conv).
   ex are the arguments that were written. */
static RCC_Decl *RCC_xdeduce(RCC_State *S, RCC_Decl *t, RCC_Targ *ex, int nex, RCC_Node *args, int nargs, RCC_Node *obj, RCC_Type *want, int conv) {
    RCC_Tmpl *tm = t->tm;
    int np = tm->np, i, id = S->x->instdepth, given = 0;
    RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(np + 1) * sizeof *v);
    RCC_Soft s;
    RCC_Decl *volatile d = NULL;
    (void)obj;
    if (id > 890) return NULL;
    if (!RCC_TRY(S, s)) { RCC_xsoftout(S, &s, 1); S->x->instdepth = id; return NULL; }
    for (i = 0; i < np; i++) v[i].exp = tm->p[i].pack;
    { /* the ones that were written */
        int j = 0;
        for (i = 0; i < np && j < nex; i++) {
            if (tm->p[i].pack) {
                int q;
                v[i].k = RCC_A_PACK;
                v[i].n = nex - j;
                v[i].v = 0;
                v[i].pack = RCC_alloc(S, &S->perm, (size_t)(v[i].n + 1) * sizeof *v);
                for (q = 0; q < v[i].n; q++) { v[i].pack[q] = ex[j++]; if (!RCC_xfixarg(S, tm, i, v, &v[i].pack[q])) goto fail; }
            } else {
                v[i] = ex[j++];
                if (v[i].k && !RCC_xfixarg(S, tm, i, v, &v[i])) goto fail;
                if (v[i].k && given == i) given = i + 1;
            }
        }
        if (j < nex && ex[j].k) goto fail;
    }
    if (conv && (conv == 1 || t->ty->base->dep)) {
        RCC_Type *p = t->ty->base, *a = want;
        if (a->ref && !p->ref) a = a->base->uq; else if (a->ref && p->ref) { a = a->base; p = p->base; a = RCC_xqual(S, a, RCC_xcv(p)); }
        else if (p->ref) p = p->base;
        if (!want->ref) { p = p->uq; a = a->uq; }
        a = RCC_xaddcv(S, p, a);
        if (!RCC_xunify(S, p, a, v, np)) goto fail;
    }
    if (conv == 1) {}
    else if (want && !conv) {
        RCC_Type *p = t->ty;
        if (RCC_xhasauto(p->base)) p = RCC_xfunc(S, want->base, p->params, p->variadic, p->fq, p->scoped);
        if (p->dep ? !RCC_xunify(S, p, want, v, np) : p != want) goto fail;
    } else {
        RCC_Field *p = RCC_xparms(t);
        RCC_Node *a = args;
        for (; p && a; p = p->next) {
            if (p->pack && p->ty->dep) {
                RCC_Targ *tv, **pk;
                int cnt = 0, j, after = 0;
                RCC_Node *q;
                RCC_Field *r;
                for (r = p->next; r; r = r->next) after++;
                for (q = a; q; q = q->next) cnt++;
                cnt -= after;
                if (after) { for (j = 0; j < cnt; j++) a = a->next; continue; }
                tv = RCC_alloc(S, &S->tmp, (size_t)(np + 1) * sizeof *tv);
                pk = RCC_alloc(S, &S->tmp, (size_t)(np + 1) * sizeof *pk);
                for (j = 0; a; a = a->next, j++) {
                    for (i = 0; i < np; i++) { tv[i] = v[i]; if (v[i].exp) { memset(&tv[i], 0, sizeof *tv); if (v[i].k == RCC_A_PACK && j < v[i].n) tv[i] = v[i].pack[j]; tv[i].exp = 1; } }
                    for (i = 0; i < np; i++) if (!tv[i].k && RCC_xmentions(p->ty, i, i + 1)) break;
                    if (i < np && !RCC_xdeducearg(S, p->ty, a, tv, np)) goto fail; /* not if all of it was written */
                    for (i = 0; i < np; i++) {
                        if (!v[i].exp) { v[i] = tv[i]; continue; }
                        if (!tv[i].k) continue;
                        if (!pk[i] && v[i].k == RCC_A_PACK && j < v[i].n) continue; /* known already */
                        if (!pk[i] && v[i].k == RCC_A_PACK) { pk[i] = RCC_alloc(S, &S->perm, (size_t)(cnt + 1) * sizeof **pk); memcpy(pk[i], v[i].pack, (size_t)v[i].n * sizeof **pk); }
                        if (!pk[i]) pk[i] = RCC_alloc(S, &S->perm, (size_t)(cnt + 1) * sizeof **pk);
                        pk[i][j] = tv[i];
                        pk[i][j].exp = 0;
                    }
                }
                for (i = 0; i < np; i++) if (v[i].exp && pk[i]) { v[i].k = RCC_A_PACK; v[i].n = cnt; v[i].pack = pk[i]; }
                break;
            }
            if ((!given || RCC_xmentions(p->ty, given, np)) && !RCC_xdeducearg(S, p->ty, a, v, np)) goto fail;
            a = a->next;
        }
    }
    (void)nargs;
    RCC_xvaltypes(S, tm, v);
    for (i = 0; i < np; i++) { /* the rest are empty packs and defaults */
        uint8_t pk = v[i].exp;
        RCC_Tparm *p = &tm->p[i];
        v[i].exp = 0;
        if (v[i].k) {
            if (v[i].k == RCC_A_PACK) { int q; v[i].v = 0; if (!pk) goto fail; for (q = 0; q < v[i].n; q++) { v[i].pack[q].exp = 0; if (!v[i].pack[q].k || !RCC_xfixarg(S, tm, i, v, &v[i].pack[q])) goto fail; } }
            else if (!RCC_xfixarg(S, tm, i, v, &v[i])) goto fail;
            continue;
        }
        if (pk) { v[i].k = RCC_A_PACK; v[i].pack = RCC_alloc(S, &S->perm, sizeof *v); continue; }
        if (!p->def) goto fail;
        {
            RCC_Cx c;
            RCC_xenter(S, &c, RCC_xtscope(S, tm, v, p->defsc ? p->defsc : tm->sc), p->def);
            S->x->c.nogt = 1;
            S->x->argty = p->k != RCC_A_VAL ? NULL : p->ty->dep && !RCC_xhasauto(p->ty) ? RCC_xparmty(S, tm, i, v, 0) : p->ty;
            v[i] = RCC_xonearg(S, p->k);
            RCC_xrestorecx(S, &c);
            if (!RCC_xfixarg(S, tm, i, v, &v[i])) goto fail;
        }
    }
    if (RCC_xdepargs(v, np)) goto fail;
    if (args && !conv && !want) { /* a plain argument that cannot become the known type of its parameter: no need to find out the rest */
        const RCC_Field *p = RCC_xparms(t);
        RCC_Node *a = args;
        for (; p && a && !p->pack; p = p->next, a = a->next) {
            RCC_Ics c;
            if (p->ty->dep || RCC_xnoref(p->ty)->kind == RCC_ARRAY || RCC_xisclass(RCC_xnoref(p->ty)) || a->ty->dep || RCC_xisclass(a->ty) || a->op == RCC_N_XBRACE || a->op == RCC_N_XOVL || a->op == RCC_N_XDEP) continue;
            memset(&c, 0, sizeof c);
            RCC_xics(S, a, p->ty, 0, &c);
            if (c.rank == RCC_CV_NO) goto fail;
        }
    }
    d = RCC_xapplyargs(S, t, v, np);
    if (d->del == 9) d = NULL;
fail:
    RCC_xsoftout(S, &s, 0);
    S->x->instdepth = id;
    return d;
}

/* Could every call of a also call b, whose template is t? */
static int RCC_xatleast(RCC_State *S, RCC_Decl *a, RCC_Decl *b, int nargs, int *tie) {
    int only = a->xobj != b->xobj; /* against another kind of function the object does not count */
    RCC_Field *p = only ? RCC_xownparms(b) : RCC_xparms(b), *q = only ? RCC_xownparms(a) : RCC_xparms(a);
    int np = b->tm->np, i;
    RCC_Targ *v = RCC_alloc(S, &S->tmp, (size_t)(np + 1) * sizeof *v);
    for (i = 0; i < np; i++) v[i].exp = b->tm->p[i].pack;
    if (b->sp == RCC_SP_CONV && a->sp == RCC_SP_CONV) return RCC_xunify(S, RCC_xnoref(b->ty->base), RCC_xnoref(a->ty->base), v, np);
    if (nargs < 0) nargs = 1000;
    for (i = 0; p && q && i < nargs; i++) {
        RCC_Type *x = p->ty, *y = q->ty;
        if (x->ref && y->ref) {
            if (tie) {
                if (y->ref == 1 && x->ref == 2) ++*tie;
                if (RCC_xcv(y->base) & ~RCC_xcv(x->base)) ++*tie;
            }
        }
        x = RCC_xnoref(x);
        y = RCC_xnoref(y);
        x = RCC_xqualto(S, x, 0);
        y = RCC_xqualto(S, y, 0);
        if (q->pack && !p->pack) return 0;
        if (p->pack) {
            for (; q && i < nargs; q = q->next, i++) {
                RCC_Targ *t = RCC_alloc(S, &S->tmp, (size_t)(np + 1) * sizeof *t);
                memcpy(t, v, (size_t)np * sizeof *t);
                if (!RCC_xunify(S, x, RCC_xqualto(S, RCC_xnoref(q->ty), 0), t, np)) return 0;
            }
            return 1;
        }
        if (x->dep ? !RCC_xunify(S, x, y, v, np) : x != y) return 0;
        p = p->next;
        q = q->next;
    }
    return 1;
}

static int RCC_xmorespecial(RCC_State *S, RCC_Decl *a, RCC_Decl *b, int nargs) {
    int ta = 0, tb = 0, ab = RCC_xatleast(S, a, b, nargs, &ta), ba = RCC_xatleast(S, b, a, nargs, &tb);
    RCC_Field *p, *q;
    if (ab != ba) return ab - ba;
    if (ta != tb) return ta - tb;
    if (ab && a->sp == RCC_SP_CONV) return 0;
    if (ab) { /* a pack loses against no pack */
        int pa = 0, pb = 0;
        for (p = RCC_xparms(a); p; p = p->next) pa |= p->pack;
        for (q = RCC_xparms(b); q; q = q->next) pb |= q->pack;
        if (pb != pa) return pb - pa;
        for (p = a->xobj == b->xobj ? RCC_xparms(a) : RCC_xownparms(a), q = a->xobj == b->xobj ? RCC_xparms(b) : RCC_xownparms(b); p && q; p = p->next, q = q->next) if (p->ty->ref != q->ty->ref) return 0;
        return RCC_xconcmp(S, a->tm, NULL, b->tm, NULL);
    }
    return 0;
}

/* Whether d can throw is part of its type, but only looked at when its address is needed. */
static void RCC_xnxtype(RCC_State *S, RCC_Decl *d) {
    if (S->std >= 2017 && d->nxtok && !d->tm && !d->ty->scoped && RCC_xnothrowfn(S, d)) d->ty = RCC_xfunc(S, d->ty->base, d->ty->params, d->ty->variadic, d->ty->fq, 1);
}

/* The function of an overload set that has the type want, if there is one. */
static RCC_Decl *RCC_xaddrofovl(RCC_State *S, RCC_Node *n, RCC_Type *want) {
    RCC_Ovl *o = RCC_OVL(n);
    RCC_Fl *f;
    RCC_Decl *r = NULL, *d, *rt = NULL;
    int cnt = 0;
    if (want) {
        if (want->dep) want = NULL;
        else if (want->xk == RCC_XK_MEMPTR || (want->kind == RCC_PTR && !want->ref)) want = want->base;
        if (want && want->kind != RCC_FUNC) return NULL;
    }
    for (f = o->l.fn; f; f = f->next) {
        d = f->d;
        if (!d->ty) continue;
        if (d->tm) {
            RCC_Decl *t = d;
            if (!want && !o->hasargs) continue;
            d = RCC_xdeduce(S, d, o->args, o->hasargs ? o->nargs : 0, NULL, 0, NULL, want, 0);
            if (!d && want) d = RCC_xdeduce(S, t, o->args, o->hasargs ? o->nargs : 0, NULL, 0, NULL, RCC_xfunc(S, want->base, want->params, want->variadic, want->fq, !want->scoped), 0); /* the other one, with or without noexcept */
            if (!d) continue;
            if (want && want->scoped) { RCC_xnxtype(S, d); if (!d->ty->scoped) continue; }
            if (want) { RCC_xneedret(S, d); if (!RCC_xsamesig(d->ty, want, 1) || d->ty->base != want->base) continue; }
            if (r && !rt) continue;
            if (rt && RCC_xmorespecial(S, t, rt, -1) <= 0) { if (d != r) cnt++; continue; }
            rt = t;
            r = d;
            cnt = 1;
        } else {
            if (o->hasargs) continue;
            if (want) {
                RCC_xneedret(S, d);
                if (want->scoped) RCC_xnxtype(S, d);
                if (RCC_xsamesig(d->ty, want, 1) && d->ty->base == want->base && (d->ty->scoped || !want->scoped)) {
                    if (o->l.in && d->sc->cls) RCC_xaccess(S, o->l.in, d, NULL, n->loc);
                    return d;
                }
                continue;
            }
            if (d->reqtok && !RCC_xreqok(S, d)) continue;
            if (r && !(r->sc == d->sc && r->ty == d->ty)) cnt++;
            r = d;
            cnt += !cnt;
        }
    }
    if (!want && cnt != 1) return NULL;
    if (r) { RCC_xneedret(S, r); RCC_xnxtype(S, r); }
    if (r && o->l.in && r->sc->cls) RCC_xaccess(S, o->l.in, r, NULL, n->loc);
    if (r && r->imm && S->f && !S->x->c.uneval && !S->x->fn.inceval && !S->x->c.imm && S->curfn && !S->curfn->cexpr) RCC_error(S, n->loc, "the address of the consteval function '%s' is only known to the compiler", RCC_xdeclstr(S, r));
    return r;
}

static int RCC_xrelatedcls(RCC_State *S, RCC_Type *a, RCC_Type *b) { return a->uq == b->uq || RCC_xbase(S, a, b, NULL) != 0; }

/* ---- members defined outside of a class template ---- */

static RCC_Oml *RCC_xomlfor(RCC_State *S, RCC_Cls *c, RCC_Sym *y, int kind, RCC_Scp **sc, RCC_Tok **tok, RCC_Oml *after) {
    RCC_Cls *in1[8];
    int nin = 0, i;
    RCC_Sym *in = NULL;
    RCC_Oml *o;
    RCC_Cls *k = c;
    for (; k; k = k->sc->up && k->d->sc->kind == RCC_S_CLASS ? k->d->sc->cls : NULL) {
        if (k->part) {
            for (o = after ? after->next : k->part->oml; o; o = o->next) {
                if (o->y != y || o->kind != kind || o->in != in) continue;
                if (o->tm->np != k->part->np) continue;
                *sc = RCC_xtscope(S, o->tm, k->pargs, c->sc);
                *tok = o->tok;
                for (i = nin; i-- > 0; ) { /* the parameters of templates between the two */
                    RCC_Tmpl *tm;
                    RCC_Cx x;
                    RCC_xenter(S, &x, *sc, *tok);
                    S->x->c.dep = 1;
                    if (S->tok.k == RCC_K_template) { RCC_next(S); tm = RCC_xtparms(S); *tok = RCC_POS(S); } else tm = NULL;
                    RCC_xrestorecx(S, &x);
                    if (!tm || tm->np != in1[i]->part->np) break;
                    *sc = RCC_xtscope(S, tm, in1[i]->pargs, *sc);
                }
                if (i < 0) return o;
            }
            if (nin == 8) return NULL;
            in1[nin++] = k;
        }
        if (!in) in = k->d->name;
    }
    return NULL;
}

/* Do two function templates have the same parameters and result, with conditions such as those of enable_if? */
static int RCC_xsametm(const RCC_Tmpl *a, const RCC_Tmpl *b, const RCC_Type *t, const RCC_Type *u) {
    int i;
    for (i = 0; i < a->np; i++) if (a->p[i].k != b->p[i].k || a->p[i].ty != b->p[i].ty) return 0;
    return t->base == u->base && RCC_xsamecon(a, b);
}

/* Looks for the definition of a member of a class template specialization. */
static void RCC_xattachoml(RCC_State *S, RCC_Decl *d) {
    RCC_Cls *c = d->sc && d->sc->kind == RCC_S_CLASS ? d->sc->cls : NULL;
    RCC_Oml *o = NULL;
    RCC_Tok *ot;
    RCC_Scp *s;
    RCC_Cx k;
    RCC_Decl a;
    RCC_Dcl dc;
    RCC_Type *t;
    RCC_Soft *soft = S->x->soft;
    int loose = 0; /* overloads may differ in such conditions only, but the same one may also be written in two ways */
    if (!c || !c->intmpl || (d->btok && !(d->kind == RCC_D_VAR && !(d->defined & 1))) || d->dflt || d->del || d->pure || d->implicit || d->oml || (d->tm && d->tm->body)) return;
    d->oml = 1;
    S->x->soft = NULL;
again:
    while ((o = RCC_xomlfor(S, c, d->name, 0, &s, &ot, o)) != NULL) {
        int ok = 0;
        RCC_Tmpl *tm = NULL;
        RCC_xenter(S, &k, s, ot);
        memset(&a, 0, sizeof a);
        if (S->tok.k != RCC_K_template && d->tm && d->tm->nauto == d->tm->np) tm = RCC_alloc(S, &S->perm, sizeof *tm); /* f(auto) */
        else if ((S->tok.k == RCC_K_template) != (d->tm != NULL)) { RCC_xrestorecx(S, &k); continue; }
        if (d->tm) { S->x->c.dep = 1; if (!tm) { RCC_next(S); tm = RCC_xtparms(S); } }
        {
            RCC_Tok *st = RCC_POS(S);
            t = RCC_xdeclspec(S, &a);
            RCC_xdeclarator(S, t, &dc, &a);
            if (dc.id.qual && dc.id.sc && dc.id.sc->kind == RCC_S_CLASS && dc.id.sc != c->sc) {} /* of another specialization */
            else if (d->kind == RCC_D_VAR) {
                ok = 1;
                if (d->ty->kind == RCC_ARRAY && d->ty->len < 0) d->ty = dc.ty;
                if (S->tok.k == '=' || S->tok.k == '{' || S->tok.k == '(') d->btok = RCC_POS(S);
                d->ns = s;
                d->defined |= 1;
            } else if (d->tm) {
                RCC_xabbreviated(S, tm, &dc);
                if (tm->np == d->tm->np && RCC_xsamesig(dc.ty, d->ty, 1) && dc.id.sp == (d->sp == RCC_SP_COPYASG || d->sp == RCC_SP_MOVEASG ? 0 : d->sp) && (loose || RCC_xsametm(tm, d->tm, dc.ty, d->ty))) {
                    ok = 1;
                    RCC_xmergedefs(tm, d->tm);
                    { RCC_Field *p, *q; for (p = dc.parms, q = RCC_xparms(d); p && q; p = p->next, q = q->next) if (q->def) { p->def = q->def; } }
                    d->tm->p = tm->p;
                    if (!loose) { d->tm->req = tm->req; d->tm->req2 = tm->req2; d->tm->norm = NULL; }
                    d->tm->sc = s;
                    d->tm->tok = st;
                    if (RCC_xfnrest(S, d)) { d->tm->body = d->btok; d->btok = NULL; }
                }
            } else if (RCC_xsamesig(dc.ty, d->ty, 1) && (loose || RCC_xsamereq(d->reqtok, NULL, dc.req, NULL)) && (d->sp != RCC_SP_CONV || dc.ty->base == d->ty->base)) {
                RCC_Field *p, *q;
                ok = 1;
                for (p = dc.parms, q = RCC_xparms(d); p && q; p = p->next, q = q->next) if (q->def) p->def = q->def;
                if (d->meth) d->parms->next = dc.parms; else d->parms = dc.parms;
                d->elems = dc.packs;
                d->nelem = dc.npacks;
                if (a.is_inline) d->is_inline = 1;
                d->ns = s;
                RCC_xfnrest(S, d);
            }
        }
        RCC_xrestorecx(S, &k);
        if (ok) break;
    }
    if (!o && (d->tm || d->reqtok) && !loose++) goto again;
    S->x->soft = soft;
}

/* The end of the template arguments that begin at q, or NULL if q is "less than". */
static RCC_Tok *RCC_xtargend(RCC_State *S, RCC_Tok *q) {
    RCC_Tok *e = RCC_xangle(q);
    RCC_Look l;
    if (!e || (q[-1].k != RCC_T_ID && !(q[-1].k >= RCC_K_static_cast && q[-1].k <= RCC_K_reinterpret_cast))) return NULL;
    if (q[-1].k != RCC_T_ID) return e;
    if (q[-2].k != RCC_T_SCOPE && RCC_xlookup(S, q[-1].u.id, &l)) {
        RCC_Fl *f;
        for (f = l.fn; f; f = f->next) if (f->d->tm) return e;
        if (l.d && l.d->kind == RCC_D_TYPEDEF && l.d->implicit && l.d->ty->td && (l.d->ty->td->from || l.d->ty->xk == RCC_XK_TID)) return e; /* the name of the class itself */
        return RCC_xtemplof(&l) ? e : NULL;
    }
    return e;
}

/* ---- declarations of templates ---- */

/* Where is the name that a declaration at p declares, and is it a member of a
   class template (then the template is stored)? Returns the last "::" or NULL. */
static RCC_Tok *RCC_xdeclqual(RCC_State *S, RCC_Tok *p, RCC_Tok **first, RCC_Tok **name) {
    RCC_Tok *st = NULL, *colon = NULL, *q;
    (void)S;
    *name = NULL;
    for (;; p++) {
        switch (p->k) {
        case RCC_T_ID:
            if ((p[-1].k != RCC_T_SCOPE && !(p[-1].k == '~' && p[-2].k == RCC_T_SCOPE)) || !st) { st = p; colon = NULL; }
            *name = p;
            if (p[1].k == '<' && (q = RCC_xangle(p + 1)) != NULL) { if (q->k != RCC_T_SCOPE && q->k != '(' && q->k != ';' && q->k != '=' && q->k != '{' && q->k != ':') { st = NULL; } p = q - 1; }
            break;
        case RCC_T_SCOPE: if (!st) st = p; colon = p; break;
        case RCC_K_operator: if (p[-1].k != RCC_T_SCOPE) colon = NULL; *name = p; *first = st; return colon;
        case '~': break;
        case RCC_K_decltype: case RCC_K___attribute__: case RCC_K__Alignas: case RCC_K_noexcept: case RCC_K_typeof: case RCC_K_explicit:
            if (p[1].k == '(') p += p[1].len + 1;
            if (p[1].k == RCC_T_SCOPE) { p++; while (p[1].k == RCC_T_ID && p[2].k == RCC_T_SCOPE) p += 2; p++; }
            st = colon = NULL;
            break;
        case '[': if (p[1].k == '[') { p += p->len; break; } *first = st; return colon;
        case '(':
            if (p[1].k == '*' || p[1].k == '&') { p++; st = NULL; break; }
            *first = st; return colon;
        case ')': case ';': case '=': case '{': case ':': case RCC_T_EOF: *first = st; return colon;
        case RCC_K_template: break;
        default: st = colon = NULL;
        }
    }
}

/* The class template that A::B<T>:: at p names. *in: a class inside it. */
static RCC_Tmpl *RCC_xqualtmpl(RCC_State *S, RCC_Tok *p, RCC_Tok *colon, RCC_Sym **in) {
    RCC_Look l;
    RCC_Scp *sc = NULL;
    RCC_Tmpl *tm, *q;
    *in = NULL;
    if (p->k == RCC_T_SCOPE) { sc = S->x->glob; p++; }
    for (; p < colon + 1; p += 2) { /* a name and "::" */
        if (p->k == RCC_K_template) p++;
        if (p->k != RCC_T_ID) return NULL;
        if (sc) RCC_xlookin(S, sc, p->u.id, &l); else RCC_xlookup(S, p->u.id, &l);
        tm = RCC_xtemplof(&l);
        if (tm && tm->kind == RCC_TM_CLASS && p[1].k == '<') {
            RCC_Tok *e = RCC_xangle(p + 1), *pos = RCC_POS(S);
            RCC_Targ *v;
            int n;
            if (!e) return NULL;
            RCC_xseek(S, p + 1);
            RCC_xtargs(S, tm, &v, &n);
            RCC_xseek(S, pos);
            if (!RCC_xdepargs(v, n)) { /* a member template of A<int> */
                RCC_Type *t = e < colon ? RCC_xspecialize(S, tm->d, v, n, p->loc) : NULL;
                if (!t || !RCC_xisclass(t) || !RCC_xcomplete(S, t)) return NULL;
                sc = RCC_xclsof(t)->sc;
                p = e - 1;
                continue;
            }
            for (q = tm->parts; q; q = q->nextpart) if (q->npargs == n && RCC_xsameargs(q->pargs, v, n)) break;
            p = e;
            while (p < colon) { /* the innermost of the classes in it */
                if (p[1].k == RCC_K_template) p++;
                if (p[1].k != RCC_T_ID) return NULL;
                *in = p[1].u.id;
                p += 2;
                if (p->k == '<' && (p = RCC_xangle(p)) == NULL) return NULL;
            }
            return q ? q : tm;
        }
        if (l.d && l.d->kind == RCC_D_NS) sc = l.d->ns;
        else if (l.tag && l.tag->kind == RCC_D_TYPEDEF && RCC_xisclass(l.tag->ty)) sc = RCC_xclsof(l.tag->ty)->sc;
        else return NULL;
    }
    return NULL;
}

static RCC_Sym *RCC_xdeclsym(RCC_State *S, RCC_Tok *name, RCC_Tok *colon) { /* the symbol under which a member is stored */
    RCC_Tok *pos = RCC_POS(S), *q;
    RCC_Sym *y;
    RCC_Id id;
    if (name->k == RCC_T_ID) {
        q = colon - 1;
        if (colon[1].k == '~') return S->x->y_dtor;
        if (q->k == '>') { int d = 0; for (;; q--) { if (q->k == '>') d++; if (q->k == '<' && !--d) break; } q--; }
        return q->k == RCC_T_ID && q->u.id == name->u.id ? S->x->y_ctor : name->u.id;
    }
    memset(&id, 0, sizeof id);
    RCC_xseek(S, name + 1);
    if ((S->tok.k >= RCC_T_ID && S->tok.k != RCC_K_new && S->tok.k != RCC_K_delete && S->tok.k != RCC_T_STR) || S->tok.k == RCC_T_SCOPE) y = S->x->y_conv;
    else y = RCC_xoperator(S, &id);
    RCC_xseek(S, pos);
    return y;
}

/* Skips the rest of a declaration. */
static void RCC_xskipdecl(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S);
    for (;; p++) {
        if (p->k == '(' || p->k == '[') { p += p->len; continue; }
        if (p->k == ';') { p++; break; }
        if (p->k == RCC_K_requires) { p = RCC_xreqend(p + 1) - 1; continue; }
        if (p->k == ':' && p[-1].k != ')' && 0) break;
        if (p->k == '{') {
            RCC_Tok *e = p + p->len + 1;
            if (e->k == RCC_K_catch) { p = e + 1; continue; }
            if (e->k == ',' || (e->k == RCC_T_ELLIPSIS && e[1].k == ',')) { p = e; continue; }       /* a member initializer X{...} */
            if (e->k == '{' || e->k == '(') { p = e - 1; continue; }
            if (e->k == ';' && 1) { RCC_Tok *b = p; while (b > S->x->toks && b[-1].k != ';' && b[-1].k != '}' && b[-1].k != '{' && b[-1].k != ')' && b[-1].k != '=') b--; if (b[-1].k != ')') e++; }
            p = e;
            break;
        }
        if (p->k == RCC_T_EOF || p->k == '}') break;
    }
    RCC_xseek(S, p);
}

static void RCC_xmergeparms(RCC_Tmpl *old, RCC_Tmpl *tm) { /* defaults from an earlier declaration */
    RCC_xmergedefs(tm, old);
}

static void RCC_xaddtmpl(RCC_State *S, RCC_Decl *d) { d->sc = S->x->c.sc; RCC_xaddname(S, d->sc, d, d->name); }

static void RCC_xclasstmpl(RCC_State *S, RCC_Tmpl *tm, RCC_Lctx *lc) {
    RCC_Tok *st = RCC_POS(S), *p, *e;
    RCC_Sym *y;
    RCC_Name *n;
    RCC_Decl a, *d;
    RCC_Tmpl *old = NULL;
    memset(&a, 0, sizeof a);
    (void)lc;
    tm->kind = RCC_TM_CLASS;
    tm->isunion = S->tok.k == RCC_K_union;
    tm->tok = st;
    RCC_next(S);
    RCC_xattrs(S, &a);
    p = RCC_POS(S);
    while (p[1].k == RCC_T_SCOPE) p += 2; /* namespaces */
    y = p->u.id;
    e = p + 1;
    { RCC_Scp *sc = S->x->c.sc; RCC_Look l; if (p != RCC_POS(S)) { RCC_Id id; RCC_Tok *pos = RCC_POS(S); RCC_xid(S, &id, RCC_ID_DECL | RCC_ID_NOTYPE, NULL, NULL); (void)pos; l = id.l; sc = l.tag && l.tag->kind == RCC_D_TMPL && l.tag->sc ? l.tag->sc : id.sc; } n = RCC_xentry(S, sc, y, 0); (void)l; }
    if (!n && e->k == '<') { int i; RCC_Scp *s = S->x->c.sc; for (i = 0; i < s->nuse && !n; i++) if (s->use[i]->inl) n = RCC_xentry(S, s->use[i], y, 0); }
    if (n && n->tag && n->tag->kind == RCC_D_TMPL) old = n->tag->tm;
    else if (n && n->tag) RCC_error(S, p->loc, "'%s' is not a template", y->name);
    if (e->k == '<') { /* partial specialization */
        if (!old) RCC_error(S, p->loc, "'%s' is not a class template", y->name);
        RCC_xseek(S, e);
        tm->pargtok = e;
        RCC_xtargs(S, old, &tm->pargs, &tm->npargs);
        tm->sc = old->sc;
        tm->prim = old;
        tm->d = old->d;
        { RCC_Tmpl **q; for (q = &old->parts; *q; q = &(*q)->nextpart) if (RCC_xsamecon(*q, tm) && RCC_xsamevals(S, *q, tm, 0) && (*q)->npargs == tm->npargs && RCC_xsameargs((*q)->pargs, tm->pargs, tm->npargs)) break; if (*q) { old = *q; if (S->tok.k != ';') { old->p = tm->p; old->tok = tm->tok; old->pargtok = tm->pargtok; } tm = old; } else *q = tm; }
    } else {
        RCC_xseek(S, e);
        if (old) {
            RCC_xmergeparms(old, tm);
            if (S->tok.k != ';') { old->tok = st; old->p = tm->p; old->req = tm->req; old->constrained = tm->constrained; }
            else RCC_xmergedefs(old, tm);
            tm = old;
        } else {
            d = RCC_xnewdecl(S, RCC_D_TMPL, y, NULL);
            d->tm = tm;
            d->loc = p->loc;
            d->hidden = a.hidden;
            tm->d = d;
            d->tags = a.tags;
            if (a.isfriend) {}
            RCC_xaddtmpl(S, d);
            if (S->x->nbuiltin < 2) tm->builtin = ++S->x->nbuiltin; /* the first two of the prelude in unit.c */
        }
    }
    if (S->tok.k == ';') { RCC_next(S); return; }
    if (tm->body) RCC_xredef(S, p->loc, y->name);
    tm->body = RCC_POS(S);
    if (a.tags) tm->d->tags = a.tags;
    RCC_xseek(S, RCC_xclassbrace(RCC_POS(S)));
    if (S->tok.k != '{') RCC_expect(S, '{');
    RCC_xskip(S);
    RCC_xattrs(S, NULL);
    RCC_expect(S, ';');
}

/* A function template, whose parameters are bound. isfriend: declared in a class. */
static void RCC_xfntmpl(RCC_State *S, RCC_Tmpl *tm, RCC_Scp *sc) {
    RCC_Decl a, *d = NULL;
    RCC_Dcl dc;
    RCC_Type *t;
    RCC_Name *n;
    RCC_Fl *f;
    RCC_Cls *c;
    RCC_Scp *in = sc;
    int i, body;
    memset(&a, 0, sizeof a);
    tm->tok = RCC_POS(S);
    RCC_xattrs(S, &a);
    tm->kind = RCC_TM_FUNC;
    if (!a.vecsize) tm->tok = RCC_POS(S);
    t = RCC_xdeclspec(S, &a);
    RCC_xdeclarator(S, t, &dc, &a);
    RCC_xattrs(S, &a);
    if (!dc.id.y) RCC_error(S, dc.loc, "expected a name");
    RCC_xabbreviated(S, tm, &dc);
    if (dc.ty->kind != RCC_FUNC || dc.ty->xk) { /* a variable template */
        tm->kind = RCC_TM_VAR;
        RCC_XSINCE(dc.loc, 2014, "a variable template");
        d = NULL;
        n = RCC_xentry(S, sc, dc.id.y, 0);
        if (dc.id.hasargs) {
            RCC_Tmpl *p = n && n->d && n->d->kind == RCC_D_TMPL ? n->d->tm : dc.id.l.d && dc.id.l.d->kind == RCC_D_TMPL ? dc.id.l.d->tm : NULL;
            RCC_Tok *q = tm->tok;
            if (!p) RCC_error(S, dc.loc, "'%s' is not a variable template", dc.id.y->name);
            while (!(q->k == RCC_T_ID && q->u.id == dc.id.y && q[1].k == '<')) q++;
            tm->pargtok = q + 1;
            tm->pargs = dc.id.args;
            tm->npargs = dc.id.nargs;
            tm->d = p->d;
            tm->prim = p;
            tm->sc = p->sc;
            tm->nextpart = p->parts;
            p->parts = tm;
        } else {
            if (n && n->d) { /* declared earlier, or a static member */
                if (S->tok.k == '=' || S->tok.k == '{') { n->d->tm->tok = tm->tok; n->d->tm->p = tm->p; }
            } else {
                d = RCC_xnewdecl(S, RCC_D_TMPL, dc.id.y, NULL);
                d->tm = tm;
                d->loc = dc.loc;
                d->stat = a.is_static;
                tm->d = d;
                tm->cexpr = a.cexpr;
                d->tags = a.tags;
                d->sc = sc;
                RCC_xaddname(S, sc, d, dc.id.y);
            }
        }
        RCC_xskipinit(S);
        RCC_expect(S, ';');
        return;
    }
    if (dc.id.sp == 200) { tm->d = RCC_xguide(S, &dc, &a, tm); return; }
    if (a.isfriend && in->cls) RCC_xaddfriend(S, in->cls, NULL, dc.id.y, NULL);
    if (dc.id.qual && dc.id.sc) sc = dc.id.sc;
    else if (a.isfriend) while (sc->kind != RCC_S_NS) sc = sc->up;
    c = sc->kind == RCC_S_CLASS ? sc->cls : NULL;
    n = RCC_xentry(S, sc, dc.id.y, 1);
    for (i = 0; i < tm->np; i++) if (tm->p[i].def) RCC_XSINCE(dc.loc, 2011, "a default argument of a function template");
    for (f = n->fn; f; f = f->next)
        if (f->d->tm && f->d->tm->np == tm->np && f->d->ty == dc.ty && RCC_xsamecon(f->d->tm, tm) && (!c || f->d->sc == sc)) {
            int bad = 0;
            for (i = 0; i < tm->np; i++) bad |= f->d->tm->p[i].k != tm->p[i].k || f->d->tm->p[i].ty != tm->p[i].ty;
            if (!bad) { d = f->d; break; }
        }
    if (!d && dc.id.qual) for (f = n->fn; f; f = f->next) if (f->d->tm && f->d->tm->np == tm->np && RCC_xsamesig(f->d->ty, dc.ty, 1) && RCC_xsamecon(f->d->tm, tm)) d = f->d;
    if (!d && dc.id.qual && !a.isfriend) RCC_error(S, dc.loc, "no declaration in the class matches '%s'", dc.id.y->name);
    if (!d) {
        d = RCC_xnewdecl(S, RCC_D_FUNC, dc.id.y, dc.ty);
        d->tm = tm;
        d->loc = dc.loc;
        d->sc = sc;
        d->sp = dc.id.sp;
        d->linkc = 0;
        d->tags = a.tags;
        d->xobj = dc.xobj;
        tm->d = d;
        if (c) { d->meth = !a.is_static && dc.id.y != S->x->y_new && dc.id.y != S->x->y_newa && dc.id.y != S->x->y_delete && dc.id.y != S->x->y_deletea; d->stat = !d->meth; if (d->meth) RCC_xaddthis(S, d, c); if (d->sp == RCC_SP_CTOR) { c->ctors = 1; if (a.cexpr) c->constexprctor = 1; } }
        else d->is_static = a.is_static;
        if (a.isfriend) tm->sc = in;
        if (a.isfriend) {
            RCC_Cls *me = in->kind == RCC_S_CLASS ? in->cls : NULL;
            d->implicit = 2;
            if (me) { if (!me->sc->fsc) me->sc->fsc = RCC_xnewscope(S, RCC_S_NS, sc, NULL); RCC_xaddname(S, me->sc->fsc, d, d->name); }
        } else RCC_xaddname(S, sc, d, dc.id.y);
        RCC_xfillfn(S, d, &dc, &a);
    } else {
        RCC_Tmpl *old = d->tm;
        RCC_xfillfn(S, d, &dc, &a);
        RCC_xmergeparms(old, tm);
        if (S->tok.k == '{' || S->tok.k == ':' || S->tok.k == RCC_K_try || S->tok.k == '=') { old->p = tm->p; old->tok = tm->tok; old->req = tm->req; old->req2 = tm->req2; old->norm = NULL; { RCC_Field *p, *q; p = dc.parms; q = d->meth ? d->parms->next : d->parms; for (; p && q; p = p->next, q = q->next) if (!p->def) p->def = q->def; } if (d->meth) d->parms->next = dc.parms; else d->parms = dc.parms; if (dc.id.qual && c) old->sc = c->sc; else old->sc = tm->sc; }
        else RCC_xmergedefs(old, tm);
        tm = old;
    }
    if (d->implicit == 2 && !a.isfriend) { d->implicit = 0; }
    if (a.forced & 1) d->forced |= 1;
    body = RCC_xfnrest(S, d);
    if (body) { tm->body = d->btok; d->btok = NULL; }
    if (!body) RCC_expect(S, ';');
}

static void RCC_xtemplate(RCC_State *S) {
    RCC_Tmpl *h[8], *tm;
    int nh = 0, base = S->nscope, i, level = S->level;
    RCC_Lctx *stk = S->x->c.lstk, *lc = S->x->c.lc;
    RCC_Scp *sc = S->x->c.sc;
    uint8_t dep = S->x->c.dep, noacc = S->x->c.noacc;
    int tb = S->x->c.tpbase;
    RCC_Tok *first, *name, *colon, *start, *second = NULL;
    RCC_Decl a;
    if (RCC_LA(S, 1) != '<') { S->x->c.noacc = 1; RCC_xinstantiate(S, 0); S->x->c.noacc = noacc; return; }
    RCC_next(S);
    if (RCC_LA(S, 1) == '>') { /* explicit specialization */
        int old = S->x->expl;
        RCC_next(S);
        RCC_next(S);
        if (S->tok.k == RCC_K_template) { RCC_xtemplate(S); return; }
        S->x->expl = S->x->c.noacc = 1;
        RCC_xdeclaration(S);
        S->x->expl = old;
        S->x->c.noacc = noacc;
        return;
    }
    S->level = level + 1;
    RCC_xnewlctx(S, lc);
    S->x->c.dep = 1;
    for (;;) {
        if (nh == 8) RCC_error(S, S->tok.loc, "too many template headers");
        if (nh == 1) { second = RCC_POS(S) - 1; }
        if (RCC_LA(S, 1) == '>') { RCC_next(S); RCC_next(S); }
        else h[nh++] = RCC_xtparms(S);
        if (S->tok.k != RCC_K_template) break;
        RCC_next(S);
    }
    for (i = 0; i < nh; i++) h[i]->sc = sc;
    tm = h[nh - 1];
    start = RCC_POS(S);
    memset(&a, 0, sizeof a);
    RCC_xattrs(S, &a);
    if (S->tok.k == RCC_K_friend && (RCC_LA(S, 1) == RCC_K_class || RCC_LA(S, 1) == RCC_K_struct || RCC_LA(S, 1) == RCC_K_union)) { /* only grants access */
        RCC_Tok *p = RCC_POS(S) + 2, *q;
        for (q = p; q->k != ';' && q->k != '{' && q->k != RCC_T_EOF; q++) {}
        if (q[-1].k == RCC_T_ID && S->x->c.sc->cls) RCC_xaddfriend(S, S->x->c.sc->cls, NULL, q[-1].u.id, NULL);
        while (p->k == RCC_T_ID && p[1].k != ';') p++;
        if (p->k == RCC_T_ID && p[1].k == ';' && p[-1].k != RCC_T_SCOPE) {
            RCC_Look l;
            if (!RCC_xlookup(S, p->u.id, &l)) { /* declares it in the namespace */
                RCC_Decl *d = RCC_xnewdecl(S, RCC_D_TMPL, p->u.id, NULL);
                RCC_Scp *ns = sc;
                while (ns->kind != RCC_S_NS) ns = ns->up;
                d->tm = tm; tm->d = d; tm->sc = ns; tm->kind = RCC_TM_CLASS; tm->tok = RCC_POS(S) + 1; tm->isunion = tm->tok->k == RCC_K_union;
                d->sc = ns;
                RCC_xaddname(S, ns, d, d->name);
            }
        }
        RCC_xskipdecl(S);
        goto out;
    }
    if (S->tok.k == RCC_K_concept) { RCC_xconceptdecl(S, tm); goto out; }
    if (S->tok.k == RCC_K_using) { /* alias template */
        RCC_Decl *d;
        RCC_XSINCE(S->tok.loc, 2011, "an alias template");
        RCC_next(S);
        d = RCC_xnewdecl(S, RCC_D_TMPL, S->tok.u.id, NULL);
        d->loc = S->tok.loc;
        RCC_next(S);
        if (S->tok.k != '=') tm->body = RCC_POS(S); /* attributes, which may use the parameters */
        RCC_xattrs(S, NULL);
        RCC_expect(S, '=');
        d->tm = tm;
        tm->d = d;
        tm->kind = RCC_TM_ALIAS;
        tm->tok = RCC_POS(S);
        { RCC_Name *n = RCC_xentry(S, sc, d->name, 0); if (!n || !n->d) { d->sc = sc; RCC_xaddname(S, sc, d, d->name); } }
        while (S->tok.k != ';') { if (S->tok.k == '(' || S->tok.k == '{' || S->tok.k == '[') RCC_xskip(S); else if (S->tok.k == RCC_T_EOF) RCC_expect(S, ';'); else RCC_next(S); }
        RCC_next(S);
        goto out;
    }
    if (S->tok.k == RCC_K_class || S->tok.k == RCC_K_struct || S->tok.k == RCC_K_union) {
        RCC_Tok *p = RCC_POS(S) + 1, *q, *lastc = NULL, *f0;
        while (p->k == RCC_K___attribute__ || p->k == RCC_K__Alignas) p += p[1].len + 2;
        while (p->k == '[' && p[1].k == '[') p += p->len + 1;
        f0 = p;
        while (p->k == RCC_T_ID || p->k == RCC_T_SCOPE) {
            if (p->k == RCC_T_SCOPE) lastc = p;
            if (p->k == RCC_T_ID && p[1].k == '<') { q = RCC_xangle(p + 1); if (!q) break; p = q; }
            else { if (p[1].k == RCC_T_ID && p->k == RCC_T_ID) { p++; break; } p++; }
        }
        if (p->k == '{' || p->k == ':' || p->k == ';' || (p->k == RCC_T_ID && p->u.id == S->x->y_final)) {
            RCC_Sym *in;
            RCC_Tmpl *ct = lastc ? RCC_xqualtmpl(S, f0, lastc, &in) : NULL;
            if (ct) { /* template<class T> struct A<T>::B { ... }; */
                RCC_Oml *o = RCC_alloc(S, &S->perm, sizeof *o), **po;
                o->tm = h[0];
                o->y = lastc[1].u.id;
                o->in = in;
                o->kind = 1;
                o->tok = nh > 1 ? second : RCC_POS(S);
                for (po = &ct->oml; *po; po = &(*po)->next) {}
                *po = o;
                RCC_xskipdecl(S);
                goto out;
            }
            RCC_xclasstmpl(S, tm, lc);
            goto out;
        }
    }
    colon = RCC_xdeclqual(S, start, &first, &name);
    if (colon && first && name && name > colon) {
        RCC_Sym *in;
        RCC_Tmpl *ct = RCC_xqualtmpl(S, first, colon, &in);
        if (ct && start->k == RCC_K_friend) {
            if (sc->cls) RCC_xaddfriend(S, sc->cls, NULL, RCC_xdeclsym(S, name, colon), NULL);
            RCC_xskipdecl(S);
            goto out;
        }
        if (ct) { /* a member of a class template */
            RCC_Oml *o = RCC_alloc(S, &S->perm, sizeof *o), **po;
            o->tm = h[0];
            o->y = RCC_xdeclsym(S, name, colon);
            o->in = in;
            o->tok = nh > 1 ? second : start;
            for (po = &ct->oml; *po; po = &(*po)->next) {}
            *po = o;
            RCC_xskipdecl(S);
            goto out;
        }
    }
    if (a.vecsize) RCC_xseek(S, start); /* part of the type */
    RCC_xfntmpl(S, tm, sc);
out:
    RCC_xpoplctx(S, stk);
    RCC_unbind(S, base);
    S->level = level;
    S->x->c.lc = lc;
    S->x->c.dep = dep;
    S->x->c.tpbase = tb;
    S->x->serial++;
}

/* A declaration of a function with parameters of type auto, which starts at st. */
static void RCC_xabbrev(RCC_State *S, RCC_Tok *st) {
    RCC_Tmpl *tm = RCC_alloc(S, &S->perm, sizeof *tm);
    int base = S->nscope, level = S->level, tb = S->x->c.tpbase;
    RCC_Lctx *stk = S->x->c.lstk, *lc = S->x->c.lc;
    uint8_t dep = S->x->c.dep;
    S->level = level + 1;
    RCC_xnewlctx(S, lc);
    S->x->c.dep = 1;
    tm->sc = S->x->c.sc;
    tm->p = RCC_alloc(S, &S->perm, sizeof *tm->p);
    RCC_xseek(S, st);
    RCC_xfntmpl(S, tm, tm->sc);
    RCC_xpoplctx(S, stk);
    RCC_unbind(S, base);
    S->level = level;
    S->x->c.lc = lc;
    S->x->c.dep = dep;
    S->x->c.tpbase = tb;
    S->x->serial++;
}

/* template<> of a function: finds the specialization that is meant. */
static RCC_Decl *RCC_xspecof(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Ovl o;
    RCC_Node n;
    RCC_Decl *d;
    RCC_Scp *sc = dc->id.qual && dc->id.sc ? dc->id.sc : S->x->c.sc;
    memset(&o, 0, sizeof o);
    memset(&n, 0, sizeof n);
    if (sc->kind == RCC_S_CLASS) RCC_xlookin(S, sc, dc->id.y, &o.l); else { RCC_xnslook(S, sc, dc->id.y, &o.l, 1); }
    o.y = dc->id.y;
    o.args = dc->id.args;
    o.nargs = dc->id.nargs;
    o.hasargs = dc->id.hasargs;
    n.op = RCC_N_XOVL;
    n.ty = S->x->t_ovl;
    n.loc = dc->loc;
    n.a = (RCC_Node *)(void *)&o;
    { RCC_Fl *f, *l = NULL; for (f = o.l.fn; f; f = f->next) if (f->d->tm) l = RCC_xfl(S, f->d, l); o.l.fn = l; }
    d = RCC_xaddrofovl(S, &n, dc->ty);
    if (!d && !dc->ty->scoped) d = RCC_xaddrofovl(S, &n, RCC_xfunc(S, dc->ty->base, dc->ty->params, dc->ty->variadic, dc->ty->fq, 1)); /* "noexcept" may be left out */
    if (!d && RCC_xhasauto(dc->ty->base)) { /* the return type follows from the body */
        RCC_Fl *f;
        for (f = o.l.fn; f && !d; f = f->next) if (RCC_xhasauto(f->d->ty->base)) d = RCC_xdeduce(S, f->d, o.args, o.nargs, NULL, 0, NULL, dc->ty, 0);
    }
    if (!d) RCC_error(S, dc->loc, "'%s' does not match any template", dc->id.y->name);
    if (S->x->expl) {
        d->btok = NULL;
        d->defined = 0;
        d->tmplt = 1;
        d->ns = NULL;
        d->is_inline = a->is_inline;
        d->cexpr = 0;
        d->dflt = d->del = 0;
        if (d->meth) d->parms->next = dc->parms; else d->parms = dc->parms;
        d->elems = dc->packs;
        d->nelem = dc->npacks;
        RCC_xfillfn(S, d, dc, a);
    }
    return d;
}

/* Marks all members of a class for output (ext 0), or as being elsewhere. */
static void RCC_xinstall(RCC_State *S, RCC_Cls *c, int ext) {
    int i;
    RCC_Name *n;
    RCC_Fl *f, *in = NULL;
    if (!RCC_xcomplete(S, c->ty)) RCC_error(S, S->tok.loc, "'%s' is incomplete", RCC_xtystr(S, c->ty));
    if (ext) { if (!c->d->extinst) c->d->extinst = 1; return; }
    c->d->extinst = 2;
    RCC_xdeclimplicit(S, c);
    if (c->dyn) RCC_xneed(S, RCC_xvtable(S, c));
    for (i = 0; i < S->x->mnames; i++)
        for (n = S->x->names[i]; n; n = n->next) {
            if (n->sc != c->sc) continue;
            for (f = n->fn; f; f = f->next) {
                RCC_Decl *d = f->d;
                if (d->tm || d->sc != c->sc || d->del || d->implicit || d->pure || !RCC_xreqok(S, d)) continue;
                RCC_xattachoml(S, d);
                if (d->btok || d->dflt) RCC_xneed(S, d);
            }
            if (n->tag && n->tag->sc == c->sc && n->tag->ty && RCC_xclsof(n->tag->ty)) in = RCC_xfl(S, n->tag, in);
            if (n->d && n->d->kind == RCC_D_VAR) { RCC_xattachoml(S, n->d); if (n->d->defined & 1) RCC_xneed(S, n->d); }
        }
    for (; in; in = in->next) if (RCC_xcomplete(S, in->d->ty)) RCC_xinstall(S, RCC_xclsof(in->d->ty), 0);
}

/* template class X<int>; the current token is "template". */
static void RCC_xinstantiate(RCC_State *S, int ext) {
    RCC_Decl a, *d;
    RCC_Dcl dc;
    RCC_Type *t;
    int old = S->x->expl;
    RCC_next(S);
    memset(&a, 0, sizeof a);
    if (S->tok.k == RCC_K_class || S->tok.k == RCC_K_struct || S->tok.k == RCC_K_union) {
        RCC_Id id;
        RCC_next(S);
        RCC_xattrs(S, &a);
        if (!RCC_xid(S, &id, 0, NULL, NULL) || !id.ty || !RCC_xisclass(id.ty)) RCC_error(S, S->tok.loc, "expected a class template specialization");
        RCC_xinstall(S, RCC_xclsof(id.ty), ext);
        RCC_expect(S, ';');
        return;
    }
    S->x->expl = 0;
    t = RCC_xdeclspec(S, &a);
    RCC_xdeclarator(S, t, &dc, &a);
    S->x->expl = old;
    if (dc.ty->kind == RCC_FUNC) {
        RCC_Fl *f;
        d = NULL;
        if (dc.id.qual && dc.id.sc && dc.id.sc->kind == RCC_S_CLASS && (!dc.id.hasargs || dc.id.sp == RCC_SP_CTOR || dc.id.sp == RCC_SP_DTOR)) {
            RCC_xcomplete(S, dc.id.sc->cls->ty);
            RCC_xdeclimplicit(S, dc.id.sc->cls);
            RCC_Name *n = RCC_xentry(S, dc.id.sc, dc.id.y, 0);
            for (f = n ? n->fn : NULL; f && !d; f = f->next) if (!f->d->tm && RCC_xsamesig(f->d->ty, dc.ty, 1)) d = f->d;
        }
        if (!d) d = RCC_xspecof(S, &dc, &a);
        if (ext) { if (!d->extinst) d->extinst = 1; }
        else { d->extinst = 2; RCC_xattachoml(S, d); RCC_xneed(S, d); }
    } else if (dc.id.l.d && dc.id.l.d->kind == RCC_D_VAR) {
        d = dc.id.l.d;
        if (ext) d->extinst = 1; else { d->extinst = 2; RCC_xattachoml(S, d); RCC_xneed(S, d); }
    }
    RCC_expect(S, ';');
}

/* ---- deducing the arguments of a class template ---- */

/* A deduction guide; tm: its parameters, if any. */
static RCC_Decl *RCC_xguide(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a, RCC_Tmpl *tm) {
    RCC_Look l;
    RCC_Tmpl *k;
    RCC_Decl *d;
    RCC_xlookup(S, dc->id.y, &l);
    k = RCC_xtemplof(&l);
    if (!k) RCC_error(S, dc->loc, "'%s' is not a class template", dc->id.y->name);
    d = RCC_xnewdecl(S, RCC_D_FUNC, dc->id.y, dc->ty);
    d->tm = tm;
    d->expl = a->expl;
    d->parms = dc->parms;
    k->guides = RCC_xfl(S, d, k->guides);
    RCC_expect(S, ';');
    return d;
}

/* ---- deduction guides from constructors ---- */

static RCC_Targ RCC_xownarg(RCC_State *S, const RCC_Tparm *p, int i) { /* parameter i as an argument */
    RCC_Targ g;
    memset(&g, 0, sizeof g);
    if (p->k == RCC_A_TYPE) { g.k = RCC_A_TYPE; g.ty = RCC_xparmtype(S, i, p->pack); }
    else if (p->k == RCC_A_VAL) { g.k = RCC_A_EXPR; g.ty = p->ty; g.v = i; }
    else {
        g.k = RCC_A_TMPL;
        g.d = RCC_newdecl(S, RCC_D_TMPL, p->name, NULL);
        g.d->tm = RCC_alloc(S, &S->perm, sizeof *g.d->tm);
        *g.d->tm = *p->tt;
        g.d->tm->kind = RCC_TM_PARAM;
        g.d->tm->d = g.d;
        g.d->tm->depth = i;
    }
    if (p->pack) {
        RCC_Targ *e = RCC_alloc(S, &S->perm, sizeof *e);
        g.exp = 1;
        *e = g;
        memset(&g, 0, sizeof g);
        g.k = RCC_A_PACK;
        g.n = 1;
        g.pack = e;
    }
    return g;
}

/* The constructor at the current token, as a function that returns the class. */
static RCC_Decl *RCC_xguess1(RCC_State *S, RCC_Tmpl *tm, RCC_Type *self) {
    RCC_Tmpl *h = NULL, *nt;
    RCC_Decl a, *d;
    RCC_Dcl dc;
    int n;
    RCC_xnewlctx(S, S->x->c.lc);
    S->x->c.tpbase = tm->np;
    if (RCC_accept(S, RCC_K_template)) h = RCC_xtparms(S);
    memset(&a, 0, sizeof a);
    RCC_xdeclarator(S, RCC_xdeclspec(S, &a), &dc, &a);
    n = tm->np + (h ? h->np : 0);
    nt = RCC_alloc(S, &S->perm, sizeof *nt);
    nt->kind = RCC_TM_FUNC;
    nt->guess = 1;
    nt->prim = tm;
    nt->sc = tm->sc;
    nt->np = n;
    nt->p = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *nt->p);
    memcpy(nt->p, tm->p, (size_t)tm->np * sizeof *nt->p);
    if (h) memcpy(nt->p + tm->np, h->p, (size_t)h->np * sizeof *nt->p);
    for (n = tm->np; n < nt->np; n++) if (!nt->p[n].defsc) nt->p[n].defsc = S->x->c.sc; /* default arguments may name members */
    d = RCC_xnewdecl(S, RCC_D_FUNC, tm->d->name, RCC_xfunc(S, self, dc.ty->params, dc.ty->variadic, 0, 0));
    d->tm = nt;
    nt->d = d;
    d->sc = tm->sc;
    d->loc = dc.loc;
    d->parms = dc.parms;
    d->expl = a.expl;
    dc.req = NULL; /* checked for the constructor itself */
    RCC_xabbreviated(S, nt, &dc);
    return d;
}

/* Does the declaration at p have an initializer, but no parameters? */
static int RCC_xinitfirst(const RCC_Tok *p) {
    for (; p->k != '=' && p->k != ';' && p->k != '{'; p++) if (p->k == '(') return 0;
    return p->k == '=';
}

/* Reads the constructors of the class template tm with its parameters unknown.
   Of the other members, only the names of types matter. */
static void RCC_xguess(RCC_State *S, RCC_Tmpl *tm) {
    RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v);
    RCC_Tok *p = tm->body, *q, *next, *volatile pos;
    RCC_Type *self;
    RCC_Cls *c;
    RCC_Cx k;
    RCC_Soft s;
    int i, acc = 0;
    tm->guess = 1;
    for (i = 0; i < tm->np; i++) v[i] = RCC_xownarg(S, &tm->p[i], i);
    self = RCC_xtid(S, tm->d, 0, v, tm->np);
    c = RCC_xnewclass(S, RCC_STRUCT, tm->d->name, RCC_xtscope(S, tm, v, tm->sc));
    c->d->from = tm;
    RCC_xentry(S, c->sc, tm->d->name, 1)->d->ty = self;
    p = RCC_xclassbrace(p);
    for (pos = p + 1; pos->k != '}'; pos = next) {
        p = pos;
        if (p->k == ';') { next = p + 1; continue; }
        if (p->k == RCC_K_public || p->k == RCC_K_private || p->k == RCC_K_protected) { next = p + 2; continue; }
        q = p;
        if (q->k == RCC_K_template && q[1].k == '<') { q = RCC_xangle(q + 1); if (!q) return; if (q->k == RCC_K_requires) q = RCC_xreqend(q + 1); }
        while (q->k == RCC_K_explicit || q->k == RCC_K_constexpr || q->k == RCC_K_inline || q->k == '[' || q->k == RCC_K___attribute__) {
            if (q->k == '[') q += q->len;
            if (q->k == RCC_K___attribute__ || (q->k == RCC_K_explicit && q[1].k == '(')) { q++; q += q->len; }
            q++;
        }
        i = q->k == RCC_T_ID && q->u.id == tm->d->name && q[1].k == '(' ? 2 : p->k == RCC_K_typedef || (q->k == RCC_K_using && q[1].k == RCC_T_ID) || q->k == RCC_K_enum || q->k == RCC_K_struct || q->k == RCC_K_class ||
            (p->k == RCC_K_template && q->k == RCC_K_static && q[1].k == RCC_K_constexpr && RCC_xinitfirst(q));
        RCC_xenter(S, &k, c->sc, p);
        RCC_xskipdecl(S);
        next = RCC_POS(S);
        RCC_xrestorecx(S, &k);
        if (S->std >= 2023 && q->k == RCC_K_using && RCC_TRY(S, s)) { /* using Base<T>::Base; */
            RCC_Id id;
            RCC_xenter(S, &k, c->sc, q + 1);
            S->x->c.dep = 1;
            RCC_accept(S, RCC_K_typename);
            if (RCC_xid(S, &id, 0, NULL, NULL) && id.dep && id.q && id.q->xk == RCC_XK_TID && id.q->td && id.y == id.q->td->name && id.q->td->tm && id.q->td->tm->kind == RCC_TM_CLASS) {
                RCC_Field *h = RCC_alloc(S, &S->perm, sizeof *h);
                h->ty = id.q;
                h->next = tm->inh;
                tm->inh = h;
            }
            RCC_xrestorecx(S, &k);
            RCC_xsoftout(S, &s, 0);
        } else if (S->std >= 2023 && q->k == RCC_K_using) RCC_xsoftout(S, &s, 1);
        if (!i) continue;
        if (RCC_TRY(S, s)) {
            RCC_xenter(S, &k, c->sc, p);
            S->x->c.dep = 1;
            if (i == 2) tm->ctorg = RCC_xfl(S, RCC_xguess1(S, tm, self), tm->ctorg);
            else RCC_xmember(S, c, &acc);
            RCC_xrestorecx(S, &k);
            RCC_xsoftout(S, &s, 0);
        } else RCC_xsoftout(S, &s, 1);
    }
    { /* from an object of the class itself */
        RCC_Field *f = RCC_alloc(S, &S->perm, sizeof *f);
        RCC_Tmpl *nt;
        f->ty = self;
        f->bitw = -1;
        nt = RCC_xaggguide(S, tm, self, f);
        nt->guess = 5;
        tm->copyg = nt->d;
    }
    if (!tm->ctorg) { /* as if it had a constructor without parameters */
        RCC_Tmpl *nt = RCC_xaggguide(S, tm, self, NULL);
        if (S->std >= 2020) RCC_xguessagg(S, tm, c, self);
        nt->guess = 4;
        tm->ctorg = RCC_xfl(S, nt->d, tm->ctorg);
    }
}

/* A guide for the class template tm with the parameters ps. */
static RCC_Tmpl *RCC_xaggguide(RCC_State *S, RCC_Tmpl *tm, RCC_Type *self, RCC_Field *ps) {
    RCC_Tmpl *nt = RCC_alloc(S, &S->perm, sizeof *nt);
    RCC_Decl *d;
    *nt = *tm;
    nt->kind = RCC_TM_FUNC;
    nt->guess = 2;
    nt->prim = tm;
    nt->body = NULL;
    nt->guides = nt->ctorg = NULL;
    d = RCC_xnewdecl(S, RCC_D_FUNC, tm->d->name, RCC_xfunc(S, self, ps, 0, 0, 0));
    d->tm = nt;
    nt->d = d;
    d->sc = tm->sc;
    d->loc = tm->d->loc;
    d->parms = ps;
    return nt;
}

/* If the class template tm is an aggregate, a guide with a parameter for each of its parts. */
static void RCC_xguessagg(RCC_State *S, RCC_Tmpl *tm, RCC_Cls *c, RCC_Type *self) {
    RCC_Tok *volatile p = tm->body, *q, *next;
    struct { RCC_Field *ps, **end; } *o = RCC_alloc(S, &S->tmp, sizeof *o); /* the parameters */
    RCC_Field *f;
    RCC_Cx k;
    RCC_Soft s;
    int acc = 0;
    o->end = &o->ps;
    while (p->k != '{' && p->k != ':') p += p->k == '(' ? p->len + 1 : 1;
    while (p->k != '{') { /* the bases */
        p++;
        while (p->k == RCC_K_public || p->k == RCC_K_virtual || p->k == RCC_K_typename) p++;
        if (!RCC_TRY(S, s)) { RCC_xsoftout(S, &s, 1); return; }
        RCC_xenter(S, &k, c->sc, p);
        S->x->c.dep = 1;
        f = RCC_alloc(S, &S->perm, sizeof *f);
        f->bitw = -1;
        if (RCC_xexpand(S, &q) >= 0) S->x->c.pidx = 0;
        f->ty = RCC_xdeclspec(S, NULL);
        f->pack = (uint8_t)RCC_accept(S, RCC_T_ELLIPSIS);
        q = RCC_POS(S);
        RCC_xrestorecx(S, &k);
        RCC_xsoftout(S, &s, 0);
        *o->end = f;
        o->end = &f->next;
        if (q->k != ',' && q->k != '{') return;
        p = q;
    }
    for (p = p + 1; p->k != '}'; p = next) {
        q = p;
        RCC_xenter(S, &k, c->sc, q);
        RCC_xskipdecl(S);
        next = RCC_POS(S);
        RCC_xrestorecx(S, &k);
        if (q->k == RCC_K_private || q->k == RCC_K_protected || q->k == RCC_K_virtual) return;
        if (q->k == RCC_K_public) { next = q + 2; continue; }
        if (q->k == ';' || q->k == RCC_K_template || q->k == RCC_K_using || q->k == RCC_K_typedef || q->k == RCC_K_friend || q->k == RCC_K_static || q->k == RCC_K__Static_assert) continue;
        if (RCC_TRY(S, s)) {
            RCC_xenter(S, &k, c->sc, q);
            S->x->c.dep = 1;
            RCC_xmember(S, c, &acc);
            RCC_xrestorecx(S, &k);
            RCC_xsoftout(S, &s, 0);
        } else { RCC_xsoftout(S, &s, 1); return; }
    }
    for (f = c->ty->rec->fields; f; f = f->next) {
        RCC_Field *g = RCC_alloc(S, &S->perm, sizeof *g);
        if (f->bitw >= 0 && !f->name) continue;
        g->bitw = -1;
        g->ty = f->ty->kind == RCC_ARRAY ? RCC_xref(S, f->ty, 2) : f->ty->ref ? f->ty : f->ty->uq;
        g->def = tm->body; /* may be left out */
        g->name = f->name;
        *o->end = g;
        o->end = &g->next;
    }
    if (!o->ps) return;
    tm->ctorg = RCC_xfl(S, RCC_xaggguide(S, tm, self, o->ps)->d, NULL);
}

/* Which of two implicit guides is better: from the class itself, or from a base. */
static int RCC_xguessrank(const RCC_Tmpl *t) { return t->guess == 3 ? 4 + !!t->orig->tm->guess : t->guess == 5 ? 1 : 2 * !!t->guess; }

/* The guide b of a base, with known types, as one for the class template tm that
   has pat as that base; NULL if it does not say what the arguments of tm are. */
static RCC_Decl *RCC_xinhguide(RCC_State *S, RCC_Tmpl *tm, RCC_Type *pat, RCC_Decl *b) {
    RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v);
    RCC_Decl *d;
    int i;
    for (i = 0; i < tm->np; i++) v[i].exp = tm->p[i].pack;
    if (!RCC_xunify(S, pat, b->ty->base->uq, v, tm->np)) return NULL;
    for (i = 0; i < tm->np; i++) {
        v[i].exp = 0;
        if (v[i].k == RCC_A_PACK) v[i].v = 0;
        else if (!v[i].k && tm->p[i].pack) { v[i].k = RCC_A_PACK; v[i].pack = RCC_alloc(S, &S->perm, sizeof *v); }
        if (!v[i].k) return NULL;
    }
    if (!RCC_xfits(S, tm, v, NULL)) return NULL;
    d = RCC_newdecl(S, RCC_D_FUNC, tm->d->name, RCC_xfunc(S, RCC_xspecialize(S, tm->d, v, tm->np, b->loc), RCC_xparms(b), b->ty->variadic, 0, 0));
    d->parms = RCC_xparms(b);
    d->sc = tm->sc;
    d->loc = b->loc;
    d->expl = b->expl;
    d->del = b->del;
    return d;
}

/* Adds the guides that tm gets from bases whose constructors it inherits. */
static int RCC_xinhguides(RCC_State *S, RCC_Tmpl *tm, RCC_CandIn *in, int n) {
    RCC_Field *h;
    RCC_Fl *f;
    int k;
    for (h = tm->inh; h; h = h->next) {
        RCC_Tmpl *bt = h->ty->td->tm;
        RCC_CandIn *c = RCC_alloc(S, &S->tmp, 128 * sizeof *c);
        int m = 0;
        RCC_xattachtm(S, bt);
        if (!bt->guess && bt->body) RCC_xguess(S, bt);
        for (f = bt->guides; f; f = f->next) if (m < 128) c[m++].d = f->d;
        for (f = bt->ctorg; f; f = f->next) if (m < 128 && (!f->d->tm || (f->d->tm->guess != 2 && f->d->tm->guess != 4))) c[m++].d = f->d;
        m = RCC_xinhguides(S, bt, c, m);
        for (k = 0; k < m && n < 128; k++) {
            RCC_Decl *d = c[k].d;
            if (d->tm) {
                RCC_Tmpl *nt = RCC_alloc(S, &S->perm, sizeof *nt);
                *nt = *d->tm;
                nt->guess = 3;
                nt->prim = tm;
                nt->orig = d;
                nt->pat = h->ty;
                nt->d = RCC_newdecl(S, RCC_D_FUNC, tm->d->name, d->ty);
                nt->d->tm = nt;
                nt->d->sc = tm->sc;
                nt->d->loc = d->loc;
                nt->d->parms = d->parms;
                nt->d->expl = d->expl;
                d = nt->d;
            } else if ((d = RCC_xinhguide(S, tm, h->ty, d)) == NULL) continue;
            in[n].d = d;
            in[n++].obj = NULL;
        }
    }
    return n;
}

/* The constructor at loc of the class ty made from tm, for the guide t with the arguments args. */
static RCC_Decl *RCC_xguessctor(RCC_State *S, RCC_Type *ty, const RCC_Decl *t, RCC_Targ *args, int n) {
    RCC_Name *e = RCC_xentry(S, RCC_xclsof(ty)->sc, S->x->y_ctor, 0);
    RCC_Fl *f;
    int np = t->tm->prim->np;
    for (f = e ? e->fn : NULL; f; f = f->next) if (f->d->loc == t->loc) return f->d->tm ? RCC_xapplyargs(S, f->d, args + np, n - np) : f->d;
    return NULL;
}

/* The same if ty is specialized: from what the class template itself says. */
static RCC_Field *RCC_xplainparms(RCC_State *S, RCC_Type *ty, const RCC_Decl *t, RCC_Targ *args, int n, RCC_Decl **r) {
    RCC_Tmpl *tm = t->tm->prim;
    RCC_Type *u;
    RCC_Field *p, *ps = NULL, **end = &ps;
    if (!tm->plain) {
        RCC_Tmpl *nt = RCC_alloc(S, &S->perm, sizeof *nt);
        *nt = *tm;
        nt->parts = NULL;
        nt->isplain = 1;
        nt->d = tm->plain = RCC_xnewdecl(S, tm->d->kind, tm->d->name, tm->d->ty);
        nt->d->sc = tm->d->sc;
        nt->d->loc = tm->d->loc;
        nt->d->tm = nt;
    }
    u = RCC_xspecialize(S, tm->plain, args, tm->np, t->loc);
    if (!RCC_xcomplete(S, u) || (*r = RCC_xguessctor(S, u, t, args, n)) == NULL) return NULL;
    for (p = RCC_xparms(*r); p; p = p->next) {
        RCC_Field *q = RCC_alloc(S, &S->perm, sizeof *q);
        *q = *p;
        q->next = NULL;
        if (RCC_xnoref(p->ty)->uq == u) { q->ty = RCC_xqual(S, ty, RCC_xcv(RCC_xnoref(p->ty))); if (p->ty->ref) q->ty = RCC_xref(S, q->ty, p->ty->ref); }
        *end = q;
        end = &q->next;
    }
    return ps;
}

/* Such a guide with all arguments known: takes the types from the class. */
static RCC_Decl *RCC_xguessed(RCC_State *S, RCC_Decl *t, RCC_Targ *args, int n) {
    int np;
    RCC_Type *ty;
    RCC_Field *parms;
    RCC_Decl *d, *r;
    if (t->tm->guess == 3) {
        d = RCC_xinhguide(S, t->tm->prim, t->tm->pat, RCC_xapplyargs(S, t->tm->orig, args, n));
        if (!d) RCC_error(S, t->loc, "the arguments of '%s' do not follow from its base", t->name->name);
        d->from = t->tm;
        d->targs = args;
        d->ntargs = n;
        return d;
    }
    np = t->tm->prim->np;
    ty = RCC_xspecialize(S, t->tm->prim->d, args, np, t->loc);
    if (!RCC_xcomplete(S, ty)) RCC_error(S, t->loc, "'%s' is incomplete", RCC_xtystr(S, ty));
    if (t->tm->guess == 2 || t->tm->guess >= 4) { /* the parts of an aggregate, or nothing, or a copy */
        RCC_Field *p, *g, *ps = NULL, **end = &ps;
        RCC_Cls *c = RCC_xclsof(ty);
        int i = 0;
        if (t->tm->guess == 5) { ps = RCC_alloc(S, &S->perm, sizeof *ps); ps->bitw = -1; ps->ty = ty; }
        if (t->tm->guess == 2) for (p = ty->rec->fields; i < c->nbase || p; ) {
            RCC_Type *pt;
            if (i < c->nbase) pt = c->base[i++].ty;
            else { RCC_Field *q = p; p = p->next; if (q->isbase || (q->bitw >= 0 && !q->name)) continue; pt = q->ty; }
            g = RCC_alloc(S, &S->perm, sizeof *g);
            g->bitw = -1;
            g->ty = pt->kind == RCC_ARRAY ? RCC_xref(S, pt, 2) : pt->ref ? pt : pt->uq;
            g->def = t->tm->tok;
            *end = g;
            end = &g->next;
        }
        d = RCC_newdecl(S, RCC_D_FUNC, t->name, RCC_xfunc(S, ty, ps, 0, 0, 0));
        d->parms = ps;
        d->sc = t->sc;
        d->loc = t->loc;
        d->from = t->tm;
        d->targs = args;
        d->ntargs = n;
        return d;
    }
    r = RCC_xguessctor(S, ty, t, args, n);
    parms = r ? RCC_xparms(r) : S->x->useplain ? RCC_xplainparms(S, ty, t, args, n, &r) : NULL;
    if (!r) RCC_error(S, t->loc, "constructor not found");
    if (!r->from && !RCC_xreqok(S, r)) RCC_error(S, t->loc, "the constraints of the constructor are not satisfied");
    d = RCC_newdecl(S, RCC_D_FUNC, t->name, RCC_xfunc(S, ty, parms, r->ty->variadic, 0, 0));
    d->parms = parms;
    d->sc = t->sc;
    d->loc = t->loc;
    d->from = t->tm;
    d->targs = args;
    d->ntargs = n;
    d->expl = r->expl;
    d->del = r->del;
    return d;
}

/* Is the class t, or one of its bases, a specialization of tm? */
static int RCC_xisspecof(RCC_State *S, const RCC_Tmpl *tm, RCC_Type *t) {
    const RCC_Cls *c;
    int i;
    if (!RCC_xisclass(t)) return 0;
    if (t->td->from == tm) return 1;
    if (!RCC_xcomplete(S, t)) return 0;
    c = RCC_xclsof(t);
    for (i = 0; i < c->nbase; i++) if (RCC_xisspecof(S, tm, c->base[i].ty)) return 1;
    return 0;
}

/* Is the class t of the form pat, which the alias al stands for? */
static int RCC_xsamepat(RCC_State *S, const RCC_Tmpl *al, RCC_Type *pat, RCC_Type *t) {
    RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(al->np + 1) * sizeof *v);
    int i;
    for (i = 0; i < al->np; i++) v[i].exp = al->p[i].pack;
    return RCC_xunify(S, pat, t, v, al->np);
}

/* An alias stands for pat, a specialization of the template of guide in->d: what
   the parameters of the guide must be for that. Returns 0 if it cannot be. */
static int RCC_xguidefor(RCC_State *S, RCC_CandIn *in, const RCC_Tmpl *al, RCC_Type *pat) {
    const RCC_Tmpl *tm = in->d->tm;
    const RCC_Type *r = in->d->ty->base;
    const RCC_Targ *a = r->xk == RCC_XK_TID ? r->args : r->td->targs;
    int na = r->xk == RCC_XK_TID ? r->nargs : r->td->ntargs, i;
    RCC_Targ *v, *t;
    in->pat = pat;
    in->al = al;
    if (!tm) return 1;
    v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v);
    t = RCC_alloc(S, &S->tmp, (size_t)(tm->np + 1) * sizeof *t);
    for (i = 0; i < tm->np; i++) v[i].exp = tm->p[i].pack;
    for (i = 0; i < na && i < pat->nargs; i++) {
        memcpy(t, v, (size_t)tm->np * sizeof *t);
        if (RCC_xunifyargs(S, &a[i], 1, &pat->args[i], 1, t, tm->np)) memcpy(v, t, (size_t)tm->np * sizeof *t);
        else if (!RCC_xdeparg(&a[i]) && !RCC_xdeparg(&pat->args[i])) return 0;
    }
    for (i = 0; i < tm->np && !tm->p[i].pack; i++) {
        if (v[i].k && !RCC_xdeparg(&v[i])) in->nex = i + 1;
        else memset(&v[i], 0, sizeof *v);
    }
    in->ex = v;
    return 1;
}

/* For an aggregate: a guide with one parameter for each of the values args,
   which may name members, or be elements of an array without braces of its own. */
static RCC_Decl *RCC_xaggdeduce(RCC_State *S, RCC_Tmpl *tm, RCC_Decl *g, const RCC_Node *a) {
    RCC_Field *f = g->parms, *ps = NULL, **pe = &ps, *p;
    RCC_Node *as = NULL, **ae = &as, *b;
    int n = 0;
    while (a) {
        RCC_Type *t;
        int64_t k = 1;
        if (a->op == RCC_N_XDESIG) { for (f = g->parms; f && f->name != (RCC_Sym *)(void *)a->b; f = f->next) {} }
        if (!f) return NULL;
        t = f->ty;
        if (f->pack) k = RCC_xcount(a);
        else if (t->ref && t->base->kind == RCC_ARRAY && a->op != RCC_N_XBRACE && a->op != RCC_N_XDESIG) {
            t = t->base;
            if (a->ty->kind == RCC_ARRAY) t = RCC_xref(S, RCC_xqual(S, t, RCC_CONST), 1); /* "text" */
            else if (t->args) return NULL;
            else for (; t->kind == RCC_ARRAY; t = t->base) k *= t->len;
        }
        for (; k-- && a; a = a->next) {
            if (!f->pack || !n || !ps || pe != &ps) {
                p = RCC_alloc(S, &S->perm, sizeof *p);
                p->bitw = -1;
                p->ty = t;
                p->pack = f->pack;
                *pe = p;
                if (!f->pack) pe = &p->next;
            }
            b = RCC_alloc(S, &S->tmp, sizeof *b);
            *b = a->op == RCC_N_XDESIG ? *a->a : *a;
            b->next = NULL;
            *ae = b;
            ae = &b->next;
            n++;
        }
        f = f->next;
    }
    { RCC_Tmpl *nt = RCC_xaggguide(S, tm, g->ty->base, ps); nt->guess = 5; return RCC_xdeduce(S, nt->d, NULL, 0, as, n, NULL, NULL, 0); }
}

/* The best of the n guides in. The constructors of a class template that is
   specialized for these arguments only count if nothing else fits, since
   reading them there may fail for good. */
static RCC_Decl *RCC_xbestguide(RCC_State *S, RCC_CandIn *in, int n, RCC_Node *args, int nargs, int fl, uint32_t loc, int *why) {
    RCC_Decl *d = RCC_xbest(S, in, n, NULL, 0, args, nargs, fl, loc, why);
    if (d || *why != 1 || S->x->useplain) return d;
    S->x->useplain = 1;
    d = RCC_xbest(S, in, n, NULL, 0, args, nargs, fl, loc, why);
    S->x->useplain = 0;
    return d;
}

/* The class that the template t means with the initializer args. list: it is written in braces. */
static RCC_Type *RCC_xctad(RCC_State *S, RCC_Decl *t, RCC_Node *args, int list, int fl, uint32_t loc) {
    RCC_Tmpl *tm = t->tm, *al = NULL;
    RCC_CandIn in[128], i2[128];
    RCC_Type *pat = NULL, *r;
    RCC_Fl *f;
    RCC_Decl *d = NULL;
    int n = 0, m = 0, i, why = 1, self, gf = RCC_I_GUIDE | (list || fl & RCC_I_DIRECT ? 0 : RCC_I_NOEXPL);
    RCC_XSINCE(loc, 2017, "a class template without its arguments");
    if (tm->kind == RCC_TM_ALIAS && S->std >= 2020) { /* deduce for the template behind it */
        RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v);
        RCC_Cx k;
        for (i = 0; i < tm->np; i++) v[i] = RCC_xownarg(S, &tm->p[i], i);
        RCC_xenter(S, &k, RCC_xtscope(S, tm, v, tm->sc), tm->tok);
        S->x->c.dep = 1;
        pat = RCC_xtypeid(S);
        RCC_xrestorecx(S, &k);
        if (RCC_xisclass(pat) && !pat->dep && pat->td->from) return pat;
        if (pat->xk != RCC_XK_TID || !pat->td || !pat->td->tm) RCC_error(S, loc, "'%s' needs template arguments", t->name->name);
        al = tm;
        tm = pat->td->tm;
    }
    if (tm->kind != RCC_TM_CLASS) RCC_error(S, loc, "'%s' needs template arguments", t->name->name);
    self = args && !args->next && args->op != RCC_N_XBRACE && args->op != RCC_N_XOVL && RCC_xisspecof(S, tm, args->ty);
    if (self && !tm->guides && !pat && args->ty->td->from == tm) return args->ty->uq; /* a copy */
    memset(in, 0, sizeof in);
    for (f = tm->guides; f; f = f->next) if (n < 128) in[n++].d = f->d;
    RCC_xattachtm(S, tm);
    if (!tm->guess && tm->body) RCC_xguess(S, tm);
    if (tm->copyg && n < 128) in[n++].d = tm->copyg;
    for (f = tm->ctorg; f; f = f->next) if (n < 128) in[n++].d = f->d;
    if (tm->inh) n = RCC_xinhguides(S, tm, in, n);
    if (pat) { for (i = 0; i < n; i++) if (RCC_xguidefor(S, &in[i], al, pat)) in[m++] = in[i]; n = m; }
    if (list && args && !self) { /* first as one std::initializer_list */
        RCC_Node *b = RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, args);
        for (i = m = 0; i < n; i++) { RCC_Field *p = RCC_xparms(in[i].d); if (p && RCC_xilist(S, RCC_xnoref(p->ty)->uq)) i2[m++] = in[i]; }
        if (m) d = RCC_xbestguide(S, i2, m, b, 1, gf, loc, &why);
    }
    if (!d) d = RCC_xbestguide(S, in, n, args, RCC_xcount(args), gf, loc, &why);
    if (!d && list && why == 1 && !pat && S->std >= 2020) for (f = tm->ctorg; f && !d; f = f->next) if (f->d->tm->guess == 2) d = RCC_xaggdeduce(S, tm, f->d, args);
    if (!d) RCC_xnomatch(S, why, t->name->name, in, n, args, loc);
    r = d->ty->base->uq;
    if (al) { /* the constraints of the alias */
        RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(al->np + 1) * sizeof *v), *w = RCC_alloc(S, &S->perm, (size_t)(al->np + 1) * sizeof *w);
        for (i = 0; i < al->np; i++) v[i].exp = al->p[i].pack;
        if (RCC_xunify(S, pat, r, v, al->np)) for (i = 0; i < al->np && v[i].k; i++) v[i].exp = 0; else i = 0;
        if (!RCC_xcanon(S, al, v, i, w, 0) || !RCC_xfits(S, al, w, NULL)) RCC_error(S, loc, "'%s' does not fit '%s'", RCC_xtystr(S, r), t->name->name);
    }
    return r;
}
