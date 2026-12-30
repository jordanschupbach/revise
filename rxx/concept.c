/* Concepts. A constraint is kept as a position in the token array, like a
   template: checking it means parsing it with the parameters bound to the
   arguments. To find out which of two templates is more constrained, their
   constraints are also taken apart once, down to the "atoms" between && and
   ||, with the parameters unknown. */

struct RCC_Norm { uint8_t op; RCC_Norm *l, *r; RCC_Tok *tok; RCC_Targ *args; int n; }; /* op: RCC_T_LAND, RCC_T_LOR, or 0 for an atom */

/* ---- finding constraints ---- */

/* The end of the name at p, with its qualifiers and arguments. *last: its last part. */
static RCC_Tok *RCC_xnameend(RCC_Tok *p, RCC_Tok **last) {
    if (p->k == RCC_T_SCOPE) p++;
    for (;; p++) {
        if (p->k == RCC_K_template) p++;
        if (p->k != RCC_T_ID) return NULL;
        *last = p++;
        if (p->k == '<' && !(p = RCC_xangle(p))) return NULL;
        if (p->k != RCC_T_SCOPE) return p;
    }
}

/* If a concept is named at the current token, returns the end of that name. */
static RCC_Tok *RCC_xconcepthere(RCC_State *S) {
    RCC_Tok *st = RCC_POS(S), *e, *last;
    RCC_Id id;
    if (!S->x->nconcept || (st->k != RCC_T_ID && st->k != RCC_T_SCOPE)) return NULL;
    e = RCC_xnameend(st, &last);
    if (!e || !last->u.id->con) return NULL;
    if (last == st) { if (!RCC_xlookup(S, st->u.id, &id.l)) return NULL; }
    else {
        int ok = RCC_xid(S, &id, RCC_ID_CONCEPT | RCC_ID_NOTYPE, NULL, NULL) && !id.dep;
        RCC_xseek(S, st);
        if (!ok) return NULL;
    }
    return id.l.d && id.l.d->kind == RCC_D_TMPL && (id.l.d->tm->kind == RCC_TM_CONCEPT || (id.l.d->tm->kind == RCC_TM_PARAM && id.l.d->tm->form == RCC_TM_CONCEPT)) ? e : NULL;
}

/* The end of "C auto" or "C decltype(auto)" at the current token, or NULL. */
static RCC_Tok *RCC_xconauto(RCC_State *S) {
    RCC_Tok *e = RCC_xconcepthere(S);
    return e && (e->k == RCC_K_auto || e->k == RCC_K_decltype) ? e : NULL;
}

/* The end of the expression of a requires-clause that starts at p. */
static RCC_Tok *RCC_xreqend(RCC_Tok *p) {
    RCC_Tok *q, *last;
    for (;; p++) {
        if (p->k == '(') p += p->len + 1;
        else if (p->k == RCC_K_requires) {
            p++;
            if (p->k == '(') p += p->len + 1;
            if (p->k != '{') return p;
            p += p->len + 1;
        } else if (p->k == RCC_K_true || p->k == RCC_K_false || p->k == RCC_T_NUM) p++;
        else {
            if (!(q = RCC_xnameend(p, &last))) return p;
            if (q == last + 1 && q->k == '(' && !strncmp(last->u.id->name, "__", 2)) q += q->len + 1; /* __is_same(T, U) */
            p = q;
        }
        if (p->k != RCC_T_LAND && p->k != RCC_T_LOR) return p;
    }
}

/* A requires-clause at the current token: returns where its expression starts. */
static RCC_Tok *RCC_xreqclause(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S) + 1;
    if (S->tok.k != RCC_K_requires) return NULL;
    RCC_xseek(S, RCC_xreqend(p));
    if (RCC_POS(S) == p) RCC_error(S, p->loc, "expected a constraint after 'requires'");
    return p;
}

/* The first top-level op between p and e, or NULL. */
static RCC_Tok *RCC_xconsplit(RCC_State *S, RCC_Tok *p, RCC_Tok *e, int op) {
    RCC_Tok *q, *r = NULL;
    for (; p < e; p++) {
        if (p->k == '(' || p->k == '[' || p->k == '{') p += p->len;
        else if (p->k == '<' && (q = RCC_xtargend(S, p)) != NULL && q <= e) p = q - 1;
        else if (p->k == '?' || p->k == ',') return NULL;
        else if (p->k == op && !r) r = p;
    }
    return r;
}

/* ---- checking ---- */

/* Parses a concept and its arguments, of which the first may be given. */
static RCC_Tmpl *RCC_xconceptid(RCC_State *S, const RCC_Targ *first, RCC_Targ **out) {
    RCC_Id id;
    RCC_Tmpl *tm;
    RCC_Targ *a = NULL, *w;
    int n = 0;
    uint32_t loc = S->tok.loc;
    tm = RCC_xid(S, &id, RCC_ID_CONCEPT | RCC_ID_NOTYPE, NULL, NULL) ? RCC_xtemplof(&id.l) : NULL;
    if (!tm || tm->kind != RCC_TM_CONCEPT) RCC_error(S, loc, "expected the name of a concept");
    if (S->tok.k == '<') RCC_xtargs(S, first ? NULL : tm, &a, &n);
    if (first) {
        w = RCC_alloc(S, &S->perm, (size_t)(n + 2) * sizeof *w);
        w[0] = *first;
        if (n) memcpy(w + 1, a, (size_t)n * sizeof *w);
        a = w;
        n++;
        w = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *w);
        if (!RCC_xcanon(S, tm, a, n, w, 0)) RCC_error(S, loc, "wrong template arguments for '%s'", tm->d->name->name);
        a = w;
    }
    *out = a;
    return tm;
}

/* Is the concept true for these arguments? The answer is kept, as a constant. */
static RCC_Decl *RCC_xconceptval(RCC_State *S, RCC_Tmpl *tm, RCC_Targ *v, uint32_t loc) {
    RCC_Spec *s = *RCC_xspecslot(S, tm, v, tm->np);
    RCC_Cx k;
    if (!s->d) {
        s->d = RCC_newdecl(S, RCC_D_VAL, tm->d->name, S->x->t_bool);
        s->d->val = 2;
        RCC_xnest(S, loc);
        RCC_xenter(S, &k, RCC_xtscope(S, tm, s->args, tm->sc), tm->tok);
        s->d->val = RCC_xsatisfied(S, tm->tok, tm->body);
        RCC_xrestorecx(S, &k);
        S->x->instdepth--;
    }
    if (s->d->val == 2) RCC_error(S, loc, "the concept '%s' depends on itself", tm->d->name->name);
    return s->d;
}

/* Does the type or value g satisfy the type constraint at p? */
static int RCC_xtypefits(RCC_State *S, RCC_Tok *p, const RCC_Targ *g) {
    RCC_Tok *st = RCC_POS(S);
    RCC_Targ *v;
    RCC_Tmpl *tm;
    int r, gt = S->x->c.nogt;
    RCC_xseek(S, p);
    tm = RCC_xconceptid(S, g, &v);
    r = (int)RCC_xconceptval(S, tm, v, p->loc)->val;
    RCC_xseek(S, st);
    S->x->c.nogt = (uint8_t)gt;
    return r;
}

/* Is the constraint between p and e satisfied, with the names bound here? What
   does not make sense is not satisfied. */
static int RCC_xsatisfied(RCC_State *S, RCC_Tok *p, RCC_Tok *e) {
    RCC_Tok *q, *last;
    RCC_Soft s;
    volatile int r = 0;
    while (p->k == '(' && p + p->len + 1 == e && !RCC_xfolddots(p)) { p++; e--; }
    if ((q = RCC_xconsplit(S, p, e, RCC_T_LOR)) != NULL) return RCC_xsatisfied(S, p, q) || RCC_xsatisfied(S, q + 1, e);
    if ((q = RCC_xconsplit(S, p, e, RCC_T_LAND)) != NULL) return RCC_xsatisfied(S, p, q) && RCC_xsatisfied(S, q + 1, e);
    if (RCC_TRY(S, s)) {
        RCC_Targ g, *v;
        RCC_Tmpl *tm;
        RCC_Node *n;
        S->x->c.nogt = S->x->c.dep = 0;
        RCC_xseek(S, p);
        if (RCC_xnameend(p, &last) == e && RCC_xconcepthere(S)) {
            tm = RCC_xconceptid(S, NULL, &v);
            r = (int)RCC_xconceptval(S, tm, v, p->loc)->val;
        } else {
            RCC_xpushfn(S);
            RCC_xevalfn(S);
            S->x->c.uneval = 0;
            n = RCC_xbinexpr(S, RCC_binprec(RCC_T_LAND));
            if (S->tok.k == '?') { RCC_xseek(S, p); n = RCC_xassigncond(S); }
            r = RCC_xconstant(S, RCC_xbool(S, n), S->x->t_bool, &g) && g.v;
            if (RCC_POS(S) != e) RCC_error(S, S->tok.loc, "unexpected token in a constraint");
            RCC_xdropfn(S);
            RCC_xpopfn(S);
        }
        RCC_xsoftout(S, &s, 0);
        RCC_xrestorecx(S, &s.cx);
    } else { RCC_xsoftout(S, &s, 1); r = 0; }
    return r;
}

/* The place of the constraint in a type that contains a constrained auto, or NULL. */
static RCC_Tok *RCC_xautocon(RCC_State *S, const RCC_Type *t) {
    while (t && t->xk != RCC_XK_AUTO && t->xk != RCC_XK_DECLAUTO) t = t->base;
    return t && t->idx ? S->x->toks + t->idx - 1 : NULL;
}

/* Checks what auto stands for: t is the type as written, r the deduced one. */
static void RCC_xcheckauto(RCC_State *S, const RCC_Type *t, RCC_Type *r, uint32_t loc) {
    RCC_Tok *p = RCC_xautocon(S, t);
    RCC_Targ g;
    if (!p) return;
    while (t->xk != RCC_XK_AUTO && t->xk != RCC_XK_DECLAUTO && !(t->ref == 2 && r->ref == 1)) { t = t->base; r = r->base; }
    memset(&g, 0, sizeof g);
    g.k = RCC_A_TYPE;
    g.ty = t->xk == RCC_XK_AUTO && !r->ref ? RCC_xqualto(S, r, RCC_xcv(r) & ~RCC_xcv(t)) : r;
    if (!g.ty->dep && !RCC_xtypefits(S, p, &g)) RCC_error(S, loc, "'%s' does not satisfy the constraint of 'auto'", RCC_xtystr(S, g.ty));
}

/* Do the arguments v satisfy the constraints of the template tm? With sc, its
   scope for them. The part after the parameters of a function may use their
   names; that is left to RCC_xapplyargs. */
static int RCC_xfits(RCC_State *S, RCC_Tmpl *tm, const RCC_Targ *v, RCC_Scp *sc) {
    RCC_Soft s;
    RCC_Cx k;
    volatile int ok = 1;
    int i, j, n;
    if (!tm->constrained) return 1;
    if (RCC_TRY(S, s)) {
        RCC_xenter(S, &k, sc ? sc : RCC_xtscope(S, tm, v, tm->sc), tm->tok);
        for (i = 0; ok && i < tm->np; i++) {
            RCC_Tparm *p = &tm->p[i];
            const RCC_Targ *g = v[i].k == RCC_A_PACK ? v[i].pack : &v[i];
            RCC_Tok *con = p->k == RCC_A_VAL ? RCC_xautocon(S, p->ty) : p->con;
            if (!con) continue;
            n = v[i].k == RCC_A_PACK ? v[i].n : 1;
            for (j = 0; ok && j < n; j++) {
                RCC_Targ t = g[j];
                if (p->k == RCC_A_VAL) { memset(&t, 0, sizeof t); t.k = RCC_A_TYPE; t.ty = g[j].ty->uq; }
                if (v[i].k == RCC_A_PACK) S->x->c.pidx = j;
                ok = RCC_xtypefits(S, con, &t);
            }
            S->x->c.pidx = -1;
        }
        if (ok && tm->req) ok = RCC_xsatisfied(S, tm->req, RCC_xreqend(tm->req));
        if (ok && tm->req2 && !tm->reqp) ok = RCC_xsatisfied(S, tm->req2, RCC_xreqend(tm->req2));
        RCC_xrestorecx(S, &k);
        RCC_xsoftout(S, &s, 0);
    } else { RCC_xsoftout(S, &s, 1); ok = 0; }
    return ok;
}

/* Is the requires-clause after the declaration of the function d satisfied? */
static int RCC_xreqok(RCC_State *S, RCC_Decl *d) {
    RCC_Cx k;
    if (!d->reqtok) return 1;
    if (!d->reqst) {
        RCC_Cls *c = d->sc && d->sc->kind == RCC_S_CLASS ? d->sc->cls : NULL;
        d->reqst = 3;
        RCC_xenter(S, &k, d->ns ? d->ns : d->sc, d->reqtok);
        if (c) S->x->c.thisty = RCC_xqual(S, c->ty, d->ty->fq & 3);
        RCC_xbindparms(S, d);
        d->reqst = RCC_xsatisfied(S, d->reqtok, RCC_xreqend(d->reqtok)) ? 1 : 2;
        RCC_xrestorecx(S, &k);
    }
    return d->reqst == 1;
}

/* ---- comparing ---- */

/* Are the constraints at a and b written alike? The names of template parameters may differ. */
static int RCC_xsametoks(RCC_Tok *a, RCC_Tok *ae, const RCC_Tmpl *x, RCC_Tok *b, const RCC_Tmpl *y) {
    int i, j;
    for (; a < ae; a++, b++) {
        if (a->k != b->k) return 0;
        if (a->k == RCC_T_ID) {
            for (i = x ? x->np - 1 : -1; i >= 0 && x->p[i].name != a->u.id; i--) {}
            for (j = y ? y->np - 1 : -1; j >= 0 && y->p[j].name != b->u.id; j--) {}
            if (i != j || (i < 0 && a->u.id != b->u.id)) return 0;
        }
        if (a->k > RCC_T_ID && a->k < RCC_T_KW && (a->len != b->len || memcmp(a->u.s, b->u.s, (size_t)a->len))) return 0;
    }
    return 1;
}
static int RCC_xsamereq(RCC_Tok *a, const RCC_Tmpl *x, RCC_Tok *b, const RCC_Tmpl *y) {
    if (!a || !b) return a == b;
    return a == b || (RCC_xreqend(a) - a == RCC_xreqend(b) - b && RCC_xsametoks(a, RCC_xreqend(a), x, b, y));
}

/* Do two declarations of templates have the same constraints? */
static int RCC_xsamecon(const RCC_Tmpl *a, const RCC_Tmpl *b) {
    RCC_Tok *l;
    int i;
    if (!a->constrained && !b->constrained) return 1;
    for (i = 0; i < a->np && i < b->np; i++) {
        RCC_Tok *p = a->p[i].con, *q = b->p[i].con;
        if (p != q && (!p || !q || !RCC_xsametoks(p, RCC_xnameend(p, &l), a, q, b))) return 0;
    }
    return RCC_xsamereq(a->req, a, b->req, b) && RCC_xsamereq(a->req2, a, b->req2, b);
}

static RCC_Norm *RCC_xnorm2(RCC_State *S, int op, RCC_Norm *l, RCC_Norm *r) {
    RCC_Norm *n;
    if (!l || !r) return l ? l : r;
    n = RCC_alloc(S, &S->perm, sizeof *n);
    n->op = (uint8_t)op;
    n->l = l;
    n->r = r;
    return n;
}

/* An atom: the same one appears again only through the same concept with the
   same arguments, as far as it uses them. */
static RCC_Norm *RCC_xatom(RCC_State *S, RCC_Tok *p, RCC_Tok *e, const RCC_Tmpl *tm, const RCC_Targ *v) {
    RCC_Norm *n = RCC_alloc(S, &S->perm, sizeof *n);
    RCC_Tok *q;
    int i;
    n->tok = p;
    if (!tm) return n;
    n->args = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *n->args);
    for (i = 0; i < tm->np; i++) {
        for (q = p; q < e && !(q->k == RCC_T_ID && q->u.id == tm->p[i].name); q++) {}
        if (q < e) n->args[n->n++] = v[i];
    }
    return n;
}

/* The meaning of the concept at the current token. first: see RCC_xconceptid. */
static RCC_Norm *RCC_xnormconcept(RCC_State *S, const RCC_Targ *first) {
    RCC_Targ *v;
    RCC_Tmpl *tm = RCC_xconceptid(S, first, &v);
    RCC_Norm *n;
    RCC_Cx k;
    RCC_xenter(S, &k, RCC_xtscope(S, tm, v, tm->sc), tm->tok);
    S->x->c.dep = 1;
    n = RCC_xnorm(S, tm->tok, tm->body, tm, v);
    RCC_xrestorecx(S, &k);
    return n;
}

/* The constraint between p and e; the names bound here are the parameters of tm, which stand for v. */
static RCC_Norm *RCC_xnorm(RCC_State *S, RCC_Tok *p, RCC_Tok *e, const RCC_Tmpl *tm, const RCC_Targ *v) {
    RCC_Tok *q, *last;
    RCC_Norm *l, *volatile n = NULL;
    RCC_Soft s;
    while (p->k == '(' && p + p->len + 1 == e && !RCC_xfolddots(p)) { p++; e--; }
    if ((q = RCC_xconsplit(S, p, e, RCC_T_LOR)) != NULL || (q = RCC_xconsplit(S, p, e, RCC_T_LAND)) != NULL) {
        l = RCC_xnorm(S, p, q, tm, v);
        return RCC_xnorm2(S, q->k, l, RCC_xnorm(S, q + 1, e, tm, v));
    }
    RCC_xseek(S, p);
    if (RCC_xnameend(p, &last) == e && RCC_xconcepthere(S)) {
        if (RCC_TRY(S, s)) { n = RCC_xnormconcept(S, NULL); RCC_xsoftout(S, &s, 0); }
        else { RCC_xsoftout(S, &s, 1); n = NULL; }
    }
    return n ? n : RCC_xatom(S, p, e, tm, v);
}

/* All constraints of a template, or of the function d if it is none; NULL if it has none. */
static RCC_Norm *RCC_xnormof(RCC_State *S, RCC_Tmpl *tm, RCC_Decl *d) {
    RCC_Norm *n = NULL;
    RCC_Targ *v = NULL;
    RCC_Cx k;
    RCC_Soft s;
    int i;
    if (tm ? !tm->constrained : !d->reqtok) return NULL;
    if (tm ? tm->norm != NULL : d->norm != NULL) return tm ? tm->norm : d->norm;
    if (tm) {
        v = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *v);
        for (i = 0; i < tm->np; i++) v[i] = RCC_xownarg(S, &tm->p[i], i);
        RCC_xenter(S, &k, RCC_xtscope(S, tm, v, tm->sc), tm->tok);
        S->x->c.dep = 1;
        for (i = 0; i < tm->np; i++) {
            RCC_Norm *volatile m = NULL;
            RCC_Tok *con = tm->p[i].k == RCC_A_VAL ? RCC_xautocon(S, tm->p[i].ty) : tm->p[i].con;
            if (!con) continue;
            if (tm->p[i].k == RCC_A_TYPE && !tm->p[i].pack) {
                if (RCC_TRY(S, s)) { RCC_xseek(S, con); m = RCC_xnormconcept(S, &v[i]); RCC_xsoftout(S, &s, 0); }
                else { RCC_xsoftout(S, &s, 1); m = NULL; }
            }
            n = RCC_xnorm2(S, RCC_T_LAND, n, m ? m : RCC_xatom(S, con, con, NULL, NULL));
        }
        if (tm->req) n = RCC_xnorm2(S, RCC_T_LAND, n, RCC_xnorm(S, tm->req, RCC_xreqend(tm->req), tm, v));
        if (tm->req2) n = RCC_xnorm2(S, RCC_T_LAND, n, RCC_xnorm(S, tm->req2, RCC_xreqend(tm->req2), tm, v));
        tm->norm = n;
    } else {
        RCC_xenter(S, &k, d->ns ? d->ns : d->sc, d->reqtok);
        d->norm = n = RCC_xnorm(S, d->reqtok, RCC_xreqend(d->reqtok), NULL, NULL);
    }
    RCC_xrestorecx(S, &k);
    return n;
}

/* Is n true if the n atoms v are? */
static int RCC_xholds(const RCC_Norm *n, const RCC_Norm **v, int nv) {
    int i;
    if (n->op == RCC_T_LAND) return RCC_xholds(n->l, v, nv) && RCC_xholds(n->r, v, nv);
    if (n->op == RCC_T_LOR) return RCC_xholds(n->l, v, nv) || RCC_xholds(n->r, v, nv);
    for (i = 0; i < nv; i++) if (v[i]->tok == n->tok && v[i]->n == n->n && RCC_xsameargs(v[i]->args, n->args, n->n)) return 1;
    return 0;
}

/* Does what is in v, up to nv, imply g? The first at of them are atoms. */
static int RCC_ximplies(const RCC_Norm **v, int at, int nv, const RCC_Norm *g) {
    const RCC_Norm *n, *w[RCC_MAXATOMS];
    while (at < nv) {
        n = v[at];
        if (nv + 1 >= RCC_MAXATOMS) return 0;
        if (!n->op) { if (RCC_xholds(n, v, at)) v[at] = v[--nv]; else at++; continue; }
        v[at] = n->l;
        if (n->op == RCC_T_LAND) { v[nv++] = n->r; continue; }
        v[at] = v[--nv]; /* first without it: maybe it does not matter */
        memcpy(w, v, (size_t)nv * sizeof *v);
        if (RCC_ximplies(w, at, nv, g)) return 1;
        memcpy(w, v, (size_t)nv * sizeof *v);
        w[nv] = n->l;
        if (!RCC_ximplies(w, at, nv + 1, g)) return 0;
        v[nv++] = n->r;
    }
    return RCC_xholds(g, v, nv);
}

/* Which of two templates, or functions, is more constrained: > 0 the first, < 0 the second, 0 neither. */
static int RCC_xconcmp(RCC_State *S, RCC_Tmpl *a, RCC_Decl *da, RCC_Tmpl *b, RCC_Decl *db) {
    const RCC_Norm *x = RCC_xnormof(S, a, da), *y = RCC_xnormof(S, b, db), *v[RCC_MAXATOMS];
    int xy, yx;
    if (!x || !y) return (x != NULL) - (y != NULL);
    v[0] = x;
    xy = RCC_ximplies(v, 0, 1, y);
    v[0] = y;
    yx = RCC_ximplies(v, 0, 1, x);
    return xy - yx;
}

/* ---- special member functions ---- */

/* Of the special members that a class has several of, only those count whose
   constraints are satisfied, and of these the most constrained one. */
static void RCC_xeligible(RCC_State *S, RCC_Cls *c) {
    RCC_Sym *y[3];
    RCC_Name *n;
    RCC_Fl **p, **q;
    int i, k;
    y[0] = S->x->y_ctor; y[1] = S->x->y_asg; y[2] = S->x->y_dtor;
    for (i = 0; i < 3; i++) {
        if (!(n = RCC_xentry(S, c->sc, y[i], 0))) continue;
        for (p = &n->fn; *p; ) if (!(*p)->d->tm && ((*p)->d->ck || i == 2) && !RCC_xreqok(S, (*p)->d)) *p = (*p)->next; else p = &(*p)->next;
        for (p = &n->fn; *p; ) {
            RCC_Decl *d = (*p)->d;
            for (q = &n->fn, k = 0; *q && k <= 0; q = &(*q)->next)
                if (*q != *p && !d->tm && !(*q)->d->tm && (d->ck || i == 2) && (*q)->d->ck == d->ck && RCC_xsamesig((*q)->d->ty, d->ty, 1)) k = RCC_xconcmp(S, NULL, (*q)->d, NULL, d);
            if (k > 0) *p = (*p)->next; else p = &(*p)->next;
        }
        if (i == 2 && n->fn) c->dtor = n->fn->d;
    }
    S->x->serial++;
}

/* ---- requires-expressions ---- */

/* The type of an expression in decltype((n)). */
static RCC_Type *RCC_xexprtype(RCC_State *S, RCC_Node *n) {
    int vc;
    if (n->op == RCC_N_XOVL) n = RCC_xrval(S, n);
    vc = RCC_xvc(n);
    return n->ty->kind == RCC_FUNC ? RCC_xref(S, n->ty, 1) : vc ? RCC_xref(S, n->ty, vc) : RCC_xisclass(n->ty) ? n->ty : n->ty->uq;
}

/* One requirement in the braces. An error means that it is not met. */
static void RCC_xrequirement(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S), *e;
    RCC_Node *n;
    if (S->tok.k == RCC_K_requires) {
        for (e = ++p; e->k != ';' && e->k != '}'; e++) if (e->k == '(' || e->k == '{' || e->k == '[') e += e->len;
        if (!RCC_xsatisfied(S, p, e)) RCC_error(S, p->loc, "the constraint is not satisfied");
        RCC_xseek(S, e);
    } else if (S->tok.k == RCC_K_typename) {
        RCC_xtypespec(S);
        if (S->tok.k != ';') { RCC_xseek(S, p); RCC_xexpr(S); } /* typename T::X(...) */
    } else if (S->tok.k == '{') {
        int th = S->x->c.throws;
        RCC_next(S);
        S->x->c.throws = 0;
        n = RCC_xexpr(S);
        RCC_expect(S, '}');
        if (S->tok.k == RCC_K_noexcept) { if (S->x->c.throws) RCC_error(S, S->tok.loc, "the expression can throw"); RCC_next(S); }
        S->x->c.throws = th;
        if (RCC_accept(S, RCC_T_ARROW)) {
            RCC_Targ g;
            RCC_Tok *last;
            memset(&g, 0, sizeof g);
            g.k = RCC_A_TYPE;
            g.ty = RCC_xexprtype(S, n);
            e = RCC_xnameend(RCC_POS(S), &last);
            if (!e || !RCC_xtypefits(S, RCC_POS(S), &g)) RCC_error(S, S->tok.loc, "the type of the expression does not satisfy the constraint");
            RCC_xseek(S, e);
        }
    } else if (S->tok.k != ';') {
        n = RCC_xexpr(S);
        if (n->op == RCC_N_XOVL) RCC_xrval(S, n);
    }
    RCC_expect(S, ';');
}

static RCC_Node *RCC_xrequires(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S) + 1, *par = p->k == '(' ? p : NULL, *body = par ? p + p->len + 1 : p;
    RCC_Soft s;
    volatile int ok = 0;
    if (body->k != '{') RCC_error(S, p->loc, "expected '{' after 'requires'");
    if (S->x->c.dep) { RCC_xseek(S, body + body->len + 1); return RCC_xdepnode(S); }
    if (RCC_TRY(S, s)) {
        S->level++;
        RCC_xnewlctx(S, S->x->c.lc);
        if (par) {
            RCC_Dcl dc;
            int variadic;
            memset(&dc, 0, sizeof dc);
            RCC_xseek(S, par + 1);
            RCC_xparams(S, &dc, &variadic);
        }
        RCC_xseek(S, body + 1);
        S->x->c.uneval = 1;
        S->x->c.nogt = S->x->c.defer = 0;
        while (S->tok.k != '}') RCC_xrequirement(S);
        RCC_xsoftout(S, &s, 0);
        RCC_xrestorecx(S, &s.cx);
        ok = 1;
    } else { RCC_xsoftout(S, &s, 1); ok = 0; }
    RCC_xseek(S, body + body->len + 1);
    return RCC_num(S, S->x->t_bool, ok);
}

/* ---- declarations ---- */

/* concept X = ...; after template<...> */
static void RCC_xconceptdecl(RCC_State *S, RCC_Tmpl *tm) {
    RCC_Decl *d;
    RCC_next(S);
    if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected the name of a concept");
    d = RCC_xnewdecl(S, RCC_D_TMPL, S->tok.u.id, NULL);
    d->loc = S->tok.loc;
    RCC_next(S);
    RCC_xattrs(S, NULL);
    RCC_expect(S, '=');
    d->tm = tm;
    tm->d = d;
    tm->kind = RCC_TM_CONCEPT;
    tm->tok = RCC_POS(S);
    d->name->con = 1;
    S->x->nconcept++;
    d->sc = tm->sc;
    RCC_xaddname(S, d->sc, d, d->name);
    while (S->tok.k != ';') { if (S->tok.k == '(' || S->tok.k == '{' || S->tok.k == '[') RCC_xskip(S); else if (S->tok.k == RCC_T_EOF) RCC_expect(S, ';'); else RCC_next(S); }
    tm->body = RCC_POS(S);
    RCC_next(S);
}

/* Adds the constraints in the declarator of a function template, and its
   parameters of type auto, to the template. */
static void RCC_xabbreviated(RCC_State *S, RCC_Tmpl *tm, const RCC_Dcl *dc) {
    int i;
    const RCC_Field *f;
    RCC_Tok *p;
    if (dc->nauto) {
        RCC_Tparm *v = RCC_alloc(S, &S->perm, (size_t)(tm->np + dc->nauto + 1) * sizeof *v);
        if (tm->np) memcpy(v, tm->p, (size_t)tm->np * sizeof *v);
        memcpy(v + tm->np, dc->autos, (size_t)dc->nauto * sizeof *v);
        tm->p = v;
        tm->np += dc->nauto;
        tm->nauto = dc->nauto;
    }
    tm->req2 = dc->req;
    if (dc->req) for (p = RCC_xreqend(dc->req); p-- > dc->req; ) { /* does it use the parameters? */
        if (p->k == RCC_K_this) tm->reqp = 1;
        if (p->k != RCC_T_ID) continue;
        for (f = dc->parms; f; f = f->next) if (f->name == p->u.id) tm->reqp = 1;
        for (i = 0; i < dc->npacks; i++) if (dc->packs[i]->name == p->u.id) tm->reqp = 1;
    }
    RCC_xconstrain(S, tm);
}

static void RCC_xconstrain(RCC_State *S, RCC_Tmpl *tm) {
    int i;
    tm->constrained = tm->req || tm->req2;
    for (i = 0; i < tm->np; i++) if (tm->p[i].con || (tm->p[i].k == RCC_A_VAL && RCC_xautocon(S, tm->p[i].ty))) tm->constrained = 1;
}
