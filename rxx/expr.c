/* The expression parser. */


/* ---- parameter packs ---- */

static RCC_Decl *RCC_xpackat(RCC_State *S, const RCC_Tok *p, const RCC_Tok *from) {
    RCC_Decl *d;
    if (p->k != RCC_T_ID || (p > from && (p[-1].k == '.' || p[-1].k == RCC_T_ARROW || p[-1].k == RCC_T_SCOPE)) || !p->u.id->decl) return NULL;
    d = RCC_xlocal(S, p->u.id);
    return d && d->kind == RCC_D_PACK ? d : NULL;
}

/* Does an index of a pack start here: the "...[N]" of T...[N]? */
static int RCC_xispackidx(const RCC_Tok *p) { return p->k == RCC_T_ELLIPSIS && p[1].k == '[' && p[2].k != ']' && p[2].k != '['; }

/* The length of the packs named in [p, end) that an expansion there would
   expand, or -1 if there are none. */
static int RCC_xpackn(RCC_State *S, RCC_Tok *p, RCC_Tok *end) {
    RCC_Tok *from = p, *e, *q;
    RCC_Decl *d;
    int n = -1, k;
    for (; p < end; p++) {
        if (p->k == RCC_K_sizeof && p[1].k == RCC_T_ELLIPSIS) { p += 2 + p[2].len; continue; }
        if (p->k == '(' || p->k == '{' || p->k == '[' || (p->k == '<' && p > from && p[-1].k == RCC_T_ID && (q = RCC_xangle(p)) != NULL && q <= end)) {
            RCC_Tok *close = p->k == '<' ? RCC_xangle(p) - 1 : p + p->len; /* element by element: some may be expansions of their own */
            for (q = p + 1; q < close; q = e + 1) {
                e = RCC_xelemend(S, q);
                if (e > close) e = close;
                if (e > q && e[-1].k == RCC_T_ELLIPSIS) continue;
                k = RCC_xpackn(S, q, e);
                if (k >= 0) { if (n >= 0 && n != k) RCC_error(S, p->loc, "parameter packs of different lengths"); n = k; }
            }
            p = close;
            continue;
        }
        if (S->std >= 2026 && RCC_xispackidx(p + 1)) { p++; continue; } /* one element: only the index can be a pattern */
        if ((d = RCC_xpackat(S, p, from)) != NULL) {
            if (n >= 0 && n != d->nelem) RCC_error(S, p->loc, "parameter packs of different lengths");
            n = d->nelem;
        }
    }
    return n;
}

/* The '{' of a class whose head goes on at p. */
static RCC_Tok *RCC_xclassbrace(RCC_Tok *p) {
    RCC_Tok *q;
    while (p->k != '{' && p->k != ';' && p->k != RCC_T_EOF) {
        if (p->k == '(') p += p->len + 1;
        else if (p->k == '<' && (q = RCC_xangle(p)) != NULL) p = q;
        else p++;
    }
    return p;
}

/* At the start of a list element: if it is an expansion of known packs,
   returns how many elements it stands for, and its end. Otherwise -1. */
static int RCC_xexpand(RCC_State *S, RCC_Tok **end) {
    RCC_Tok *p, *e;
    if (!S->x->c.npack) return -1;
    p = RCC_POS(S);
    e = RCC_xelemend(S, p);
    if (e <= p + 1 || e[-1].k != RCC_T_ELLIPSIS) return -1;
    *end = e;
    return RCC_xpackn(S, p, e - 1);
}

/* ---- names ---- */

static RCC_Sym *RCC_xopname(RCC_State *S, int k) {
    if (!S->x->opsym[k]) {
        RCC_Tok t;
        const char *s;
        int n;
        t.k = (uint16_t)k;
        n = RCC_spell(&t, &s);
        S->x->opsym[k] = RCC_intern(S, RCC_fmt(S, "operator%.*s", n, s));
    }
    return S->x->opsym[k];
}

/* After the keyword operator: an operator, a literal suffix or a type. */
static RCC_Sym *RCC_xoperator(RCC_State *S, RCC_Id *id) {
    int k = S->tok.k;
    RCC_Sym *y;
    if (k == RCC_K_new || k == RCC_K_delete) {
        RCC_next(S);
        if (S->tok.k == '[') { RCC_next(S); RCC_expect(S, ']'); return k == RCC_K_new ? S->x->y_newa : S->x->y_deletea; }
        return k == RCC_K_new ? S->x->y_new : S->x->y_delete;
    }
    if (k == RCC_K_co_await) { RCC_next(S); return S->x->y_coawait; }
    if (k == '(' && RCC_LA(S, 1) == ')') { RCC_next(S); RCC_next(S); return S->x->y_call; }
    if (k == '[' && RCC_LA(S, 1) == ']') { RCC_next(S); RCC_next(S); return S->x->y_index; }
    if (k == RCC_T_STR) {
        RCC_XSINCE(S->tok.loc, 2011, "a user-defined literal");
        while (S->tok.k == RCC_T_STR) RCC_next(S);
        if (S->tok.k != RCC_T_ID && S->tok.k < RCC_T_KW) RCC_error(S, S->tok.loc, "expected a literal suffix");
        y = RCC_intern(S, RCC_fmt(S, "operator\"\"%s", S->tok.u.id->name));
        RCC_next(S);
        return y;
    }
    if (k == '>' && S->replay->k == '>' && S->replay->fl & RCC_F_GLUE) { RCC_next(S); RCC_next(S); return RCC_xopname(S, RCC_T_SHR); }
    if (k == '>' && S->replay->k == RCC_T_GE && S->replay->fl & RCC_F_GLUE) { RCC_next(S); RCC_next(S); return RCC_xopname(S, RCC_T_SHRA); }
    if ((k < RCC_T_ID && k > 32 && k != '(' && k != '{' && k != RCC_T_SCOPE) || k == RCC_T_ARROWSTAR || k == RCC_T_CMP3) { RCC_next(S); return RCC_xopname(S, k); }
    { /* conversion function: type specifiers and pointer operators only */
        id->sp = RCC_SP_CONV;
        id->conv = RCC_xconvtype(S);
        return S->x->y_conv;
    }
}

static RCC_Tmpl *RCC_xtemplof(const RCC_Look *l) {
    if (l->d && l->d->kind == RCC_D_TMPL) return l->d->tm;
    if (l->tag && l->tag->kind == RCC_D_TMPL) return l->tag->tm;
    return NULL;
}

static int RCC_xhasfntmpl(const RCC_Look *l) {
    const RCC_Fl *f;
    for (f = l->fn; f; f = f->next) if (f->d->tm) return 1;
    return 0;
}

static RCC_Decl *RCC_xpackelem(RCC_State *S, RCC_Decl *d) {
    if (d->kind != RCC_D_PACK) return d;
    if (S->x->c.pidx < 0 && RCC_xispackidx(RCC_POS(S))) RCC_XSINCE(S->tok.loc, 2026, "an index of a parameter pack");
    if (S->x->c.pidx < 0 || S->x->c.pidx >= d->nelem) RCC_error(S, S->tok.loc, "parameter pack '%s' is not expanded with '...'", d->name ? d->name->name : "");
    return d->elems[S->x->c.pidx];
}

/* The element of the pack d that the index at the current token names, or NULL if that is not known yet. */
static RCC_Decl *RCC_xpackidx(RCC_State *S, RCC_Decl *d) {
    uint32_t loc = S->tok.loc;
    int64_t n;
    int i, gt = S->x->c.nogt, dep;
    RCC_next(S);
    RCC_next(S);
    S->x->c.nogt = 0;
    n = RCC_xconstexpr(S);
    dep = S->x->cdep;
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ']');
    if (d->kind != RCC_D_PACK) { if (!S->x->c.dep) RCC_error(S, loc, "'%s' is not a parameter pack", d->name->name); return NULL; }
    if (dep) return NULL;
    for (i = 0; i < d->nelem && i <= n; i++) if (d->elems[i]->tmplt && d->elems[i]->isref) return NULL; /* an expansion of unknown length */
    if (n < 0 || n >= d->nelem) RCC_error(S, loc, "index %lld is outside of the parameter pack '%s', which has %d elements", (long long)n, d->name->name, d->nelem);
    return d->elems[n];
}

static RCC_Type *RCC_xctadtype(RCC_State *S, RCC_Decl *d) {
    RCC_Type k = RCC_xkey(RCC_DEPENDENT);
    k.xk = RCC_XK_CTAD;
    k.td = d->tm->d;
    return RCC_xintern(S, &k);
}

/* The type that a declaration names, or NULL. */
static RCC_Type *RCC_xdecltype(RCC_State *S, RCC_Decl *d) {
    if (!d) return NULL;
    if (d->kind == RCC_D_TYPEDEF) return d->ty;
    if (d->kind == RCC_D_TMPL && d->tm->kind == RCC_TM_CLASS) return RCC_xctadtype(S, d);
    if (d->kind == RCC_D_TMPL && d->tm->kind == RCC_TM_ALIAS) return RCC_xctadtype(S, d);
    return NULL;
}


enum { RCC_ID_MEMBER = 1, RCC_ID_DECL = 2, RCC_ID_NOTYPE = 4, RCC_ID_TYPENAME = 8, RCC_ID_CONCEPT = 16 /* stop after the name of a concept */, RCC_ID_TMPL = 64 /* the name of a template */, RCC_ID_REFL = 32 /* the operand of ^^ */ };

/* Parses a possibly qualified name and looks it up. scope: where to look for a
   member after "." or "->". Returns 0 if there is no name here. */
static int RCC_xid(RCC_State *S, RCC_Id *id, int fl, RCC_Scp *scope, RCC_Type *depobj) {
    struct RCC_XState *x = S->x;
    RCC_Tok *start = RCC_POS(S);
    RCC_Scp *sc = scope;
    RCC_Type *dq = depobj;
    int k = S->tok.k, tmplt = 0;
    if (k != RCC_T_ID && k != RCC_T_SCOPE && k != RCC_K_operator && k != RCC_K_decltype && k != '~' && k != RCC_K_template && !(k == '[' && RCC_LA(S, 1) == ':')) return 0;
    if (!fl && x->idc.at == start && x->idc.serial == x->serial && x->idc.sc == x->c.sc && x->idc.lc == x->c.lc && x->idc.pidx == x->c.pidx && x->idc.dep == x->c.dep) {
        *id = x->idc.id;
        RCC_xseek(S, x->idc.after);
        return 1;
    }
    memset(id, 0, sizeof *id);
    id->loc = S->tok.loc;
    if (k == RCC_T_SCOPE) {
        if (RCC_LA(S, 1) != RCC_T_ID && RCC_LA(S, 1) != RCC_K_operator && RCC_LA(S, 1) != RCC_K_template) return 0;
        RCC_next(S);
        sc = x->glob;
        dq = NULL;
        id->qual = id->global = 1;
    } else if (k == RCC_K_decltype) {
        RCC_Type *t = RCC_xdecltypespec(S);
        id->ty = t;
        if (S->tok.k != RCC_T_SCOPE) goto done;
        RCC_next(S);
        id->qual = 1;
        id->ty = NULL;
        id->q = t;
        if (t->dep) dq = t;
        else if (RCC_xisclass(t)) sc = t->rec->cls->sc;
        else RCC_error(S, id->loc, "'%s' has no members", RCC_xtystr(S, t));
    }
    for (;;) {
        RCC_Sym *y;
        RCC_Type *ty = NULL;
        RCC_Decl *d;
        uint32_t loc = S->tok.loc;
        if (S->tok.k == RCC_K_template) { RCC_next(S); tmplt = 1; }
        k = S->tok.k;
        if (k == '[' && RCC_LA(S, 1) == ':') { /* [: r :] */
            int made = RCC_xmadespl(RCC_POS(S));
            int64_t v = RCC_xsplice(S);
            if (v < 0) {
                id->y = RCC_intern(S, "[: :]");
                if (S->tok.k == '<' && RCC_xangle(RCC_POS(S))) { RCC_xtargs(S, NULL, &id->args, &id->nargs); id->hasargs = 1; }
                dq = x->t_dep;
                sc = NULL;
                id->qual = 1;
                if (S->tok.k == RCC_T_SCOPE && RCC_LA(S, 1) != '*') { RCC_next(S); tmplt = 0; continue; }
                id->dep = 1;
                id->q = dq;
                id->tmplt = (uint8_t)tmplt;
                goto done;
            }
            RCC_xspliced(S, id, v);
            if (!made) {
                int t = id->l.fn ? id->l.fn->d->tm != NULL : id->l.d && id->l.d->kind == RCC_D_TMPL;
                if (tmplt && !t) RCC_error(S, id->loc, "'template' before a splice of '%s', which is not a template", id->y->name);
                if (t && !tmplt && (id->l.fn || id->l.d->tm->kind == RCC_TM_VAR)) RCC_error(S, id->loc, "'template' is needed before a splice of the template '%s'", id->y->name);
            }
            if (fl & RCC_ID_MEMBER) id->qual = 0;
            y = id->y;
            ty = id->ty;
            dq = NULL;
            goto found;
        }
        if (k == '~') {
            RCC_next(S);
            id->sp = RCC_SP_DTOR;
            id->y = x->y_dtor;
            id->hasargs = 0;
            if (S->tok.k == RCC_K_decltype || (S->tok.k == RCC_T_ID && RCC_xispackidx(RCC_POS(S) + 1))) id->conv = RCC_xtypeid(S);
            else if (S->tok.k == RCC_T_ID) {
                RCC_Look l;
                y = S->tok.u.id;
                RCC_next(S);
                if (S->tok.k == '<') { RCC_Tok *e = RCC_xangle(RCC_POS(S)); if (e) RCC_xseek(S, e); }
                if (RCC_xlookup(S, y, &l) && l.d && l.d->kind == RCC_D_TYPEDEF) id->conv = l.d->ty;
            } else if (S->tok.k == RCC_K_auto) RCC_next(S);
            else if (S->tok.k >= RCC_T_KW) { id->conv = RCC_xtypeid(S); }
            else RCC_error(S, S->tok.loc, "expected a class name after '~'");
            id->sc = sc;
            goto done;
        }
        if (k == RCC_K_operator) {
            RCC_next(S);
            y = RCC_xoperator(S, id);
        } else {
            if (k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected a name");
            y = S->tok.u.id;
            RCC_next(S);
        }
        id->y = y;
        id->hasargs = 0;
        id->args = NULL;
        id->nargs = 0;
        memset(&id->l, 0, sizeof id->l);
        if (dq) { /* a member of something that depends on a template parameter */
            if (S->tok.k == '<' && (tmplt || fl & RCC_ID_TMPL || fl & RCC_ID_TYPENAME /* only a type can follow */ || (RCC_xangle(RCC_POS(S)) && RCC_xangle(RCC_POS(S))->k == RCC_T_SCOPE))) {
                RCC_xtargs(S, NULL, &id->args, &id->nargs);
                id->hasargs = 1;
            }
            if (S->tok.k == RCC_T_SCOPE) { dq = RCC_xdepname(S, dq, y, id->args, id->nargs); RCC_next(S); tmplt = 0; continue; }
            id->dep = 1;
            id->q = dq;
            id->tmplt = (uint8_t)tmplt;
            goto done;
        }
        id->sc = sc;
        if (sc) RCC_xlookin(S, sc, y, &id->l);
        else if (S->tok.k == RCC_T_SCOPE) RCC_xlookq(S, y, &id->l);
        else RCC_xlookup(S, y, &id->l);
        if (!RCC_xfound(&id->l) && fl & RCC_ID_MEMBER && S->tok.k != '(' && (S->tok.k == RCC_T_SCOPE || S->tok.k == '<')) { /* x.Base::f, x.Base<T>::f */
            sc = NULL;
            RCC_xlookup(S, y, &id->l);
            if (S->tok.k == '<') { id->l.fn = NULL; if (id->l.d && id->l.d->kind == RCC_D_TMPL && id->l.d->tm->kind == RCC_TM_VAR) id->l.d = NULL; }
        }
        if (S->std >= 2026 && id->l.d && RCC_xispackidx(RCC_POS(S)) && (id->l.d->kind == RCC_D_PACK || x->c.dep)) {
            d = id->l.d;
            id->l.d = RCC_xpackidx(S, d);
            if (!id->l.d) {
                if (d->kind != RCC_D_TYPEDEF && !(d->kind == RCC_D_PACK && !d->val && d->nelem && d->elems[0]->kind == RCC_D_TYPEDEF)) { id->dep = 1; goto done; }
                ty = x->t_dep;
            }
        }
    found:
        if (id->l.d && id->l.d->kind == RCC_D_PACK) id->l.d = RCC_xpackelem(S, id->l.d);
        if (S->tok.k == '<') {
            RCC_Tmpl *tm = RCC_xtemplof(&id->l);
            d = id->l.d && !(id->l.d->kind == RCC_D_TMPL) ? id->l.d : NULL;
            if (d && !d->ty) { RCC_xtargs(S, NULL, &id->args, &id->nargs); id->hasargs = 1; ty = x->t_dep; tm = NULL; } /* a template parameter that is an unknown template */
            else if (d && d->kind == RCC_D_TYPEDEF && d->ty->td && d->ty->td->name == y && d->ty->td->from) tm = d->ty->td->from->prim ? d->ty->td->from->prim : d->ty->td->from; /* injected-class-name */
            else if (d && d->kind == RCC_D_TYPEDEF && d->ty->xk == RCC_XK_TID && d->implicit) tm = d->ty->td->tm;
            else if (!tm && !d && id->l.tag && id->l.tag->ty && id->l.tag->ty->td && id->l.tag->ty->td->from && id->l.tag->inclass) tm = id->l.tag->ty->td->from;
            else if (d) tm = NULL;
            if (S->std >= 2020 && !tm && !d && !ty && !id->qual && !tmplt && !id->l.tag && !(fl & (RCC_ID_DECL | RCC_ID_MEMBER)) && !RCC_xhasfntmpl(&id->l)) { /* f<T>(x), where only the arguments tell where f is */
                RCC_Tok *e = RCC_xangle(RCC_POS(S));
                if (e && e->k == '(') { RCC_xtargs(S, NULL, &id->args, &id->nargs); id->hasargs = 1; goto done; }
            }
            if (tm && tm->kind == RCC_TM_CONCEPT) {
                RCC_Tok *e = RCC_xangle(RCC_POS(S));
                if (fl & RCC_ID_CONCEPT || (e && (e->k == RCC_K_auto || e->k == RCC_K_decltype))) goto done;
                RCC_xtargs(S, tm, &id->args, &id->nargs);
                if (x->c.dep || RCC_xdepargs(id->args, id->nargs)) id->dep = 1;
                else id->l.d = RCC_xconceptval(S, tm, id->args, loc);
                id->l.tag = NULL;
                goto done;
            }
            if (tm && tm->kind != RCC_TM_FUNC) {
                if (fl & RCC_ID_DECL && tm->kind == RCC_TM_VAR) { RCC_xtargs(S, tm, &id->args, &id->nargs); id->hasargs = 1; goto done; }
                if (!d && id->l.d && id->l.d->kind == RCC_D_TMPL && id->l.d->from && tm->kind != RCC_TM_PARAM) RCC_xttargs(S, id->l.d, tm, &id->args, &id->nargs);
                else RCC_xtargs(S, tm, &id->args, &id->nargs);
                if (tm->kind == RCC_TM_VAR) {
                    id->l.d = RCC_xvarspec(S, tm->d, id->args, id->nargs, loc);
                    if (!id->l.d) { id->dep = 1; }
                    id->l.tag = NULL;
                    goto done;
                }
                if (tm->kind == RCC_TM_PARAM && tm->form) { id->dep = 1; id->l.d = id->l.tag = NULL; goto done; }
                ty = RCC_xspecialize(S, tm->d, id->args, id->nargs, loc);
                id->hasargs = 1;
            } else if (RCC_xhasfntmpl(&id->l) || (tmplt && id->l.fn)) {
                RCC_Fl *f;
                for (f = id->l.fn; f && !f->d->tm; f = f->next) {}
                if (f) x->argtm = f->d->tm;
                RCC_xtargs(S, NULL, &id->args, &id->nargs);
                id->hasargs = 1;
                goto done;
            }
        }
        if (S->tok.k == RCC_T_SCOPE && RCC_LA(S, 1) != '*') {
            RCC_Decl *q = id->l.d;
            if (id->l.in && !(fl & RCC_ID_DECL && id->qual) && (q || id->l.tag)) RCC_xaccess(S, id->l.in, q ? q : id->l.tag, NULL, loc);
            if (!ty) {
                if (q && q->kind == RCC_D_NS) { RCC_next(S); sc = q->ns; id->qual = 1; id->q = NULL; continue; }
                ty = q && q->kind == RCC_D_TYPEDEF ? q->ty : id->l.tag && id->l.tag->kind == RCC_D_TYPEDEF ? id->l.tag->ty : NULL;
                if (!ty && RCC_xtemplof(&id->l) && fl & RCC_ID_DECL) ty = RCC_xctadtype(S, RCC_xtemplof(&id->l)->d); /* deduction guides etc. */
                if (!ty) RCC_error(S, loc, RCC_xfound(&id->l) ? "'%s' is not a class or namespace" : "'%s' is not declared", y->name);
            }
            RCC_next(S);
            ty = RCC_xnoref(ty);
            id->qual = 1;
            id->q = ty;
            id->ty = NULL;
            tmplt = 0;
            if (ty->dep) {
                dq = ty;
                sc = NULL;
                if (ty->xk == RCC_XK_TID && ty->rec) dq = NULL;
                continue;
            }
            dq = NULL;
            if (RCC_xisclass(ty)) {
                sc = ty->rec->cls->sc;
                if (S->tok.k == RCC_T_ID && ty->td && ty->td->name == S->tok.u.id && RCC_LA(S, 1) != RCC_T_SCOPE && !(fl & RCC_ID_TYPENAME)) {
                    /* X::X names the constructor, except where a type is wanted */
                    if (fl & RCC_ID_DECL) {
                        RCC_next(S);
                        if (S->tok.k == '<' && RCC_xangle(RCC_POS(S))) RCC_xseek(S, RCC_xangle(RCC_POS(S)));
                        id->sp = RCC_SP_CTOR;
                        id->y = x->y_ctor;
                        id->sc = sc;
                        goto done;
                    }
                }
            } else if (ty->isenum && ty->td && ty->td->ns) { sc = ty->td->ns; RCC_XSINCE(loc, 2011, "an enumerator after the name of its type"); }
            else {
                if (S->tok.k == '~') { sc = NULL; continue; } /* p->T::~T() for a scalar */
                RCC_error(S, loc, "'%s' is not a class or namespace", RCC_xtystr(S, ty));
            }
            continue;
        }
        if (ty) { id->ty = ty; goto done; }
        if (!(fl & RCC_ID_NOTYPE)) {
            if (id->l.d) id->ty = RCC_xdecltype(S, id->l.d);
            else if (!id->l.fn && id->l.tag) id->ty = RCC_xdecltype(S, id->l.tag);
        }
        goto done;
    }
done:
    if (id->l.amb && !x->c.dep) RCC_error(S, id->loc, "'%s' is ambiguous", id->y->name);
    if (id->l.in && !id->dep && !(fl & (RCC_ID_DECL | RCC_ID_MEMBER)) && !id->l.fn && (id->l.d || id->l.tag)) RCC_xaccess(S, id->l.in, id->l.d ? id->l.d : id->l.tag, NULL, id->loc);
    if (!fl) {
        x->idc.at = start;
        x->idc.after = RCC_POS(S);
        x->idc.id = *id;
        x->idc.sc = x->c.sc;
        x->idc.lc = x->c.lc;
        x->idc.pidx = x->c.pidx;
        x->idc.dep = x->c.dep;
        x->idc.serial = x->serial;
    }
    return 1;
}

/* Does a type start here? */
static int RCC_xistype(RCC_State *S) {
    int k = S->tok.k, r;
    RCC_Tok *p;
    RCC_Id id;
    if (k >= RCC_K_void && k <= RCC_K___int64 && k != RCC_K___extension__) return 1;
    switch (k) {
    case RCC_K_bool: case RCC_K_class: case RCC_K_typename: case RCC_K_wchar_t: case RCC_K_char16_t: case RCC_K_char32_t: case RCC_K_char8_t:
    case RCC_K_constexpr: case RCC_K_consteval: case RCC_K___builtin_va_list: case RCC_K___float128: case RCC_K_constinit: case RCC_K_mutable: return 1;
    case RCC_T_ID: case RCC_T_SCOPE: case RCC_K_decltype: break;
    case '[': if (RCC_LA(S, 1) != ':') return 0; break;
    case RCC_K_template: if (RCC_LA(S, 1) != '[') return 0; break;
    default: return 0;
    }
    if (k == RCC_T_ID && S->tok.u.id->name[0] == '_' && RCC_xistypetrait(S->tok.u.id) && RCC_LA(S, 1) == '(') return 1;
    if (RCC_xconauto(S)) return 1;
    p = RCC_POS(S);
    r = RCC_xid(S, &id, 0, NULL, NULL);
    RCC_xseek(S, p);
    return r && id.ty != NULL;
}

/* ---- naming things ---- */

static RCC_Node *RCC_xvarnode(RCC_State *S, RCC_Decl *d, uint32_t loc) {
    RCC_Type *t = d->ty;
    RCC_Node *n = RCC_node(S, RCC_N_VAR, t, NULL, NULL);
    n->u.d = d;
    n->loc = loc;
    if (t->ref) {
        n->ty = RCC_xptr(S, t->base);
        n = RCC_node(S, RCC_N_DEREF, t->base, n, NULL);
        n->sub2 = 1;
        n->loc = loc;
    }
    if (S->x->c.pred && (d->kind == RCC_D_VAR || d->scope < S->x->c.predlv) && n->ty->kind != RCC_FUNC) n->ty = RCC_xqual(S, n->ty, RCC_CONST);
    return n;
}

/* The member f of the object n. */
static RCC_Node *RCC_xfieldof(RCC_State *S, RCC_Node *n, RCC_Decl *d, uint32_t loc) {
    RCC_Field *f = d->fld;
    RCC_Type *t = f->ty;
    RCC_Node *r;
    int vc;
    if (d->alt) n = RCC_xfieldof(S, n, d->alt, loc); /* inside an anonymous union */
    else if (n->ty->uq != d->sc->cls->ty->uq) n = RCC_xbaselv(S, n, d->sc->cls->ty, loc);
    if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
    vc = RCC_xvc(n);
    if (!t->ref && !f->mut) t = RCC_xqual(S, t, RCC_xcv(n->ty));
    else if (!t->ref) t = RCC_xqual(S, t, RCC_xcv(n->ty) & RCC_VOLATILE);
    r = RCC_node(S, RCC_N_MEMBER, t, n, RCC_num(S, S->t_size, f->off));
    r->u.fld = f;
    r->loc = loc;
    r->sub2 = (uint8_t)vc;
    if (t->ref) {
        r->ty = RCC_xptr(S, t->base);
        r = RCC_node(S, RCC_N_DEREF, t->base, r, NULL);
        r->sub2 = 1;
        r->loc = loc;
    }
    return r;
}

/* *this for a member of class c, or NULL outside of member functions. */
static RCC_Node *RCC_xthisobj(RCC_State *S, RCC_Cls *c, uint32_t loc) {
    RCC_Cx *x = &S->x->c;
    RCC_Node *n;
    if (!x->thisty) return NULL;
    if (c && RCC_xclsof(x->thisty) != c && !RCC_xbase(S, x->thisty, c->ty, NULL)) return NULL;
    if (x->pred & 4) RCC_error(S, loc, "a member of an object that does not exist here needs 'this->'");
    n = RCC_xthis(S, loc);
    return RCC_xderef(S, n, x->thisty, 1);
}

static RCC_Node *RCC_xovlnode(RCC_State *S, const RCC_Id *id, RCC_Node *obj) {
    RCC_Ovl *o = RCC_alloc(S, &S->tmp, sizeof *o);
    RCC_Node *n = RCC_node(S, RCC_N_XOVL, S->x->t_ovl, (RCC_Node *)(void *)o, NULL);
    n->loc = id->loc;
    o->l = id->l;
    o->y = id->y;
    o->args = id->args;
    o->nargs = id->nargs;
    o->hasargs = id->hasargs;
    o->qual = id->qual;
    o->q = id->q;
    o->obj = obj;
    return n;
}
#define RCC_OVL(n) ((RCC_Ovl *)(void *)(n)->a)

/* A use of the declaration d as an expression. */
static RCC_Node *RCC_xuse(RCC_State *S, RCC_Decl *d, uint32_t loc) {
    RCC_Node *n;
    switch (d->kind) {
    case RCC_D_ENUM:
        n = RCC_num(S, d->ty, d->val);
        n->loc = loc;
        return n;
    case RCC_D_VAL: /* a template parameter that is a value */
        if (d->ty->dep || d->building) { n = RCC_xdepnode(S); n->u.i = d->val + 1; n->ty = d->ty; n->loc = loc; return n; }
        if (d->init) {
            n = RCC_alloc(S, &S->tmp, sizeof *n);
            *n = *d->init;
            n->loc = loc;
            return n;
        }
        n = RCC_xvalnode(S, d->ty, d->val);
        n->loc = loc;
        return n;
    case RCC_D_BIND: /* structured bindings and members of local anonymous unions */
        if (d->alt->kind == RCC_D_LOCAL && !S->x->c.uneval && d->alt->lc != S->x->c.lc && d->alt->leaffn != S->fnid && (n = RCC_xfindcap(S, d)) != NULL) return n;
        return RCC_xbinding(S, d, loc);
    case RCC_D_VAR: case RCC_D_LOCAL:
        if (d->kind == RCC_D_VAR && d->ty && !d->cstate && RCC_xhasauto(d->ty)) RCC_xneedvar(S, d);
        if (!d->ty || d->ty->xk == RCC_XK_AUTO || (d->kind == RCC_D_LOCAL && RCC_xhasauto(d->ty))) RCC_error(S, loc, "'%s' is used in its own initializer", d->name->name);
        if (d->kind == RCC_D_LOCAL && !S->x->c.uneval && (d->scope < 0 || d->lc != S->x->c.lc || (S->x->fn.inceval && d->leaffn != S->fnid))) {
            RCC_Node *c = NULL;
            if (S->x->fn.inceval && d->leaffn != S->fnid && d->ty->xk == RCC_XK_NULLPTR) return RCC_num(S, d->ty->uq, 0); /* there is only one value */
            if (d->scope < 0) RCC_error(S, loc, "the parameter '%s' is used in a default argument", d->name->name);
            if (RCC_xiscapture(S, d, &c)) return c;
        }
        if (d->ty->dep) { n = RCC_xdepnode(S); n->ty = d->ty->ref ? d->ty->base : d->ty; n->sub2 = 1; n->loc = loc; return n; }
        if (S->x->c.pred & 2 && d->kind == RCC_D_LOCAL && d->scope == 1 && !d->ty->ref && !(RCC_xcv(d->ty) & RCC_CONST)) RCC_error(S, loc, "the parameter '%s' is used after the function, but not const", d->name->name);
        if (d->kind == RCC_D_VAR) RCC_xneedvar(S, d);
        return RCC_xvarnode(S, d, loc);
    case RCC_D_FIELD:
        n = RCC_xthisobj(S, d->sc->cls, loc);
        if (!n) {
            if (!S->x->c.uneval) RCC_error(S, loc, "'%s' needs an object", d->name ? d->name->name : "member");
            RCC_XSINCE(loc, 2011, "the size of a member without an object");
            n = RCC_node(S, RCC_N_DEREF, d->sc->cls->ty, RCC_num(S, RCC_xptr(S, d->sc->cls->ty), 0), NULL);
        }
        return RCC_xfieldof(S, n, d, loc);
    case RCC_D_TYPEDEF: RCC_error(S, loc, "unexpected type name '%s'", d->name ? d->name->name : "");
        break;
    case RCC_D_TMPL: RCC_error(S, loc, "template '%s' needs arguments", d->name->name);
        break;
    default: break;
    }
    RCC_error(S, loc, "'%s' cannot be used here", d->name ? d->name->name : "name");
    return NULL;
}

/* ---- calls ---- */

/* An argument, or an element of a braced list: maybe ".name = value", or "name: value". */
static RCC_Node *RCC_xlistelt(RCC_State *S, int close) {
    RCC_Sym *y = NULL;
    RCC_Node *n, *a;
    if (S->tok.k == '{') return RCC_xbraces(S);
    if (close == '}') {
        if (S->tok.k == '.' && RCC_LA(S, 1) == RCC_T_ID) { RCC_since(S, S->tok.loc, 9999, 2020, 1, "a designated initializer"); RCC_next(S); y = S->tok.u.id; RCC_next(S); if (S->tok.k != '{') RCC_expect(S, '='); }
        else if (S->tok.k == RCC_T_ID && RCC_LA(S, 1) == ':') { y = S->tok.u.id; RCC_next(S); RCC_next(S); }
    }
    a = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
    if (!y || RCC_xisdep(a)) return a;
    n = RCC_node(S, RCC_N_XDESIG, a->ty, a, (RCC_Node *)(void *)y);
    n->loc = a->loc;
    return n;
}

/* Parses expressions up to the closing bracket. */
static RCC_Node *RCC_xarglist(RCC_State *S, int close) {
    RCC_Node *first = NULL, **pa = &first, *a;
    int gt = S->x->c.nogt, i, n;
    RCC_Tok *st, *e;
    S->x->c.nogt = 0;
    while (S->tok.k != close) {
        st = RCC_POS(S);
        n = RCC_xexpand(S, &e);
        if (n >= 0) {
            int old = S->x->c.pidx;
            for (i = 0; i < n; i++) {
                RCC_xseek(S, st);
                S->x->c.pidx = i;
                a = RCC_xlistelt(S, close);
                if (S->tok.k != RCC_T_ELLIPSIS) RCC_error(S, S->tok.loc, "expected '...'");
                if (a->next) { RCC_Node *b = RCC_alloc(S, &S->tmp, sizeof *b); *b = *a; a = b; a->next = NULL; }
                *pa = a;
                pa = &a->next;
            }
            S->x->c.pidx = old;
            RCC_xseek(S, e);
        } else {
            a = RCC_xlistelt(S, close);
            if (a->next) { RCC_Node *b = RCC_alloc(S, &S->tmp, sizeof *b); *b = *a; a = b; a->next = NULL; }
            if (RCC_accept(S, RCC_T_ELLIPSIS)) { a = RCC_xdepnode(S); a->paren = 3; } /* any number of values */
            *pa = a;
            pa = &a->next;
        }
        if (S->tok.k != close) RCC_expect(S, ',');
    }
    RCC_next(S);
    S->x->c.nogt = (uint8_t)gt;
    return first;
}

static RCC_Node *RCC_xbraces(RCC_State *S) {
    RCC_Node *n = RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, NULL);
    if (RCC_deep(S)) RCC_error(S, S->tok.loc, "too deeply nested");
    RCC_expect(S, '{');
    n->b = RCC_xarglist(S, '}');
    n->u.i = RCC_POS(S)[-1].loc;
    return n;
}

static int RCC_xanydep(const RCC_Node *a) {
    for (; a; a = a->next) {
        if (a->op == RCC_N_XBRACE) { if (RCC_xanydep(a->b)) return 1; }
        else if (a->op == RCC_N_XOVL) { int i; const RCC_Ovl *o = RCC_OVL(a); for (i = 0; i < o->nargs; i++) if (RCC_xdeparg(&o->args[i])) return 1; }
        else if (RCC_xisdep(a)) return 1;
    }
    return 0;
}

/* Adds the functions that the arguments' types bring in, except those at from and after it. */
static int RCC_xadl(RCC_State *S, RCC_Sym *y, RCC_Node *args, RCC_CandIn **in, int from, int n, int *cap) {
    RCC_Assoc a;
    RCC_Look l;
    RCC_Fl *f;
    RCC_Node *r;
    int i;
    a.n = a.nseen = 0;
    for (r = args; r; r = r->next) {
        if (r->op == RCC_N_XOVL) { for (f = RCC_OVL(r)->l.fn; f; f = f->next) if (f->d->ty) RCC_xassoc(S, &a, f->d->ty); }
        else if (r->op != RCC_N_XBRACE) RCC_xassoc(S, &a, r->ty);
    }
    for (i = 0; i < a.n; i++) {
        memset(&l, 0, sizeof l);
        S->x->inadl = 1;
        RCC_xnslook(S, a.s[i], y, &l, 0);
        S->x->inadl = 0;
        for (f = l.fn; f; f = f->next) {
            if (n == *cap) *in = RCC_xmorecands(S, *in, cap);
            { int j; for (j = from; j < n && (*in)[j].d != f->d; j++) {} if (j < n) continue; }
            (*in)[n].d = f->d;
            (*in)[n++].obj = NULL;
        }
    }
    return n;
}

static RCC_CandIn *RCC_xcands(RCC_State *S, RCC_Fl *f, struct RCC_Cls *cls, RCC_Node *obj, int *n, int *cap) {
    RCC_Fl *g;
    RCC_CandIn *in;
    int c = 0;
    for (g = f; g; g = g->next) c++;
    *cap = c + 16;
    in = RCC_alloc(S, &S->tmp, (size_t)*cap * sizeof *in);
    for (c = 0; f; f = f->next) { in[c].d = f->d; in[c].in = cls; in[c++].obj = obj; }
    *n = c;
    return in;
}

static int RCC_xcount(const RCC_Node *a) { int n = 0; for (; a; a = a->next) n++; return n; }

/* A call through a pointer or reference to a function of type ft. */
static RCC_Node *RCC_xcallptr(RCC_State *S, RCC_Node *f, RCC_Type *ft, RCC_Node *args, uint32_t loc) {
    RCC_Node *n = RCC_node(S, RCC_N_CALL, ft->base, f, NULL), **pa = &n->b, *a, *next;
    RCC_Field *p = ft->params;
    if (!ft->scoped) S->x->c.throws = 1;
    for (a = args; a; a = next) {
        next = a->next;
        a->next = NULL;
        if (p) { a = RCC_xarg(S, a, p->ty); p = p->next; }
        else if (ft->variadic) a = RCC_xdotsarg(S, a);
        else RCC_error(S, loc, "too many arguments in function call");
        if (a->next) { RCC_Node *b = RCC_alloc(S, &S->tmp, sizeof *b); *b = *a; a = b; }
        *pa = a;
        a->next = NULL;
        pa = &a->next;
    }
    if (p) RCC_error(S, loc, "too few arguments in function call");
    if (S->f) S->f->hascall = 1;
    if (RCC_xisclass(ft->base)) RCC_xcomplete(S, ft->base);
    return RCC_xresult(S, n, ft->base, loc);
}

/* f(args), for anything f can be. */
static RCC_Node *RCC_xcall(RCC_State *S, RCC_Node *f, RCC_Node *args, uint32_t loc) {
    RCC_Type *t = f->ty;
    RCC_CandIn *in;
    RCC_Decl *d;
    int n, cap, why;
    if (RCC_xanydep(args) || RCC_xisdep(f)) {
        if (f->op != RCC_N_XOVL || RCC_xanydep(args)) { RCC_Node *r = RCC_xdepnode(S); r->loc = loc; return r; }
    }
    if (f->op == RCC_N_XOVL) {
        RCC_Ovl *o = RCC_OVL(f);
        RCC_Node *obj = o->obj;
        RCC_Cls *cls = o->l.cls;
        RCC_Fl *g;
        if (RCC_xdepargs(o->args, o->nargs)) return RCC_xdepnode(S);
        if (cls && !obj && S->x->c.thisty && RCC_xrelatedcls(S, S->x->c.thisty, cls->ty)) {
            for (g = o->l.fn; g && g->d->stat && !g->d->xobj; g = g->next) {}
            if (g) obj = RCC_xthisobj(S, NULL, loc);
        }
        if (obj && o->qual && o->q && RCC_xisclass(o->q) && RCC_xisclass(obj->ty) && obj->ty->uq != o->q->uq && RCC_xbase(S, obj->ty, o->q, NULL) == 1) obj = RCC_xbaselv(S, obj, o->q, loc); /* x.Base::f() */
        in = RCC_xcands(S, o->l.fn, cls, obj, &n, &cap);
        for (g = o->l.fn; g && !(g->d->lc && !g->d->tm); g = g->next) {}
        if (!o->qual && !cls && !o->noadl && !f->paren) n = RCC_xadl(S, o->y, args, &in, 0, n, &cap);
        if (!n) RCC_error(S, loc, "'%s' is not declared", o->y->name);
        d = RCC_xbest(S, in, n, o->hasargs ? o->args : NULL, o->hasargs ? o->nargs + (o->nargs == 0) : 0, args, RCC_xcount(args), 0, loc, &why);
        if (!d && o->hasargs && !o->nargs) d = RCC_xbest(S, in, n, NULL, 0, args, RCC_xcount(args), 0, loc, &why);
        if (!d) RCC_xnomatch(S, why, o->y->name, in, n, args, loc);
        if (o->l.in && d->sc->cls) RCC_xaccess(S, o->l.in, d, o->obj ? o->obj->ty : NULL, loc);
        return RCC_xcallfn(S, d, (d->meth && !d->stat) || d->xobj ? obj : o->obj, args, loc, !o->qual);
    }
    if (f->op == RCC_N_XMCALL) { /* (obj.*p)(args) */
        RCC_Node *r, *self = RCC_slotnode(S, S->t_voidp, (int)f->u.i);
        r = RCC_xcallptr(S, f, t, args, loc);
        { RCC_Node *c = r; while (c->op != RCC_N_CALL) c = c->a; f->ty = RCC_xptr(S, t); self->next = c->b; c->b = self; }
        return r;
    }
    if (RCC_xisclass(t)) { /* operator(), or conversion to a function pointer */
        RCC_Node *r = RCC_xcallmem(S, f, S->x->y_call, args, loc);
        if (r) return r;
        if (!RCC_xvc(f)) f = RCC_xtemp(S, f);
        {
            RCC_Decl *v[32];
            int i, m = RCC_xconvfns(S, RCC_xclsof(t), v, 0, 32);
            for (i = 0; i < m; i++) {
                RCC_Type *r = v[i]->ty ? RCC_xnoref(v[i]->ty->base) : NULL;
                if (!r || v[i]->tm) continue;
                if (RCC_xisptr(r)) r = r->base;
                if (r->kind == RCC_FUNC) return RCC_xcallptr(S, RCC_xrval(S, RCC_xcallfn(S, v[i], f, NULL, loc, 1)), r, args, loc);
            }
        }
        RCC_error(S, loc, "'%s' cannot be called", RCC_xtystr(S, t));
    }
    if (f->op == RCC_N_VAR && t->kind == RCC_FUNC) return RCC_xcallptr(S, f, t, args, loc);
    f = RCC_xrval(S, f);
    if (!RCC_xisptr(f->ty) || f->ty->base->kind != RCC_FUNC) RCC_error(S, loc, "'%s' cannot be called", RCC_xtystr(S, t));
    return RCC_xcallptr(S, f->op == RCC_N_ADDR && f->a->op == RCC_N_VAR ? f->a : f, f->ty->base, args, loc);
}

/* f(args) or f[args] with the member operator y of a class; NULL if there is none. */
static RCC_Node *RCC_xcallmem(RCC_State *S, RCC_Node *f, RCC_Sym *y, RCC_Node *args, uint32_t loc) {
    RCC_CandIn *in;
    RCC_Decl *d;
    RCC_Look l;
    int n, cap, why;
    RCC_xlookin(S, RCC_xclsof(f->ty)->sc, y, &l);
    if (!RCC_xvc(f)) f = RCC_xtemp(S, f);
    if (!l.fn) return NULL;
    in = RCC_xcands(S, l.fn, l.cls, f, &n, &cap);
    d = RCC_xbest(S, in, n, NULL, 0, args, RCC_xcount(args), 0, loc, &why);
    if (!d) RCC_xnomatch(S, why, y->name, in, n, args, loc);
    return RCC_xcallfn(S, d, f, args, loc, 1);
}

/* ---- operators ---- */

/* A class object as the scalar that a conversion function makes of it. */
static RCC_Node *RCC_xtoscalar(RCC_State *S, RCC_Node *n, int ptrok) {
    RCC_Decl *v[64], *best = NULL;
    int i, m, score, bs = -1;
    if (!RCC_xisclass(n->ty)) return n;
    RCC_xcomplete(S, n->ty);
    m = RCC_xconvfns(S, RCC_xclsof(n->ty), v, 0, 64);
    for (i = 0; i < m; i++) {
        RCC_Type *t = v[i]->ty ? RCC_xnoref(v[i]->ty->base) : NULL;
        int c;
        if (!t || v[i]->tm || v[i]->expl) continue;
        c = RCC_xcat(t);
        if (c == RCC_C_CLASS || c == RCC_C_VOID || c == RCC_C_OTHER) continue;
        if (RCC_xcv(n->ty) & ~v[i]->ty->fq & 3) continue;
        score = 2 + ((v[i]->ty->fq & 3) == RCC_xcv(n->ty)) + ((c == RCC_C_PTR) == ptrok) * 4;
        if (score > bs) { bs = score; best = v[i]; }
    }
    if (!best) return n;
    if (RCC_xisclass(n->ty)) RCC_xaccess(S, RCC_xclsof(n->ty), best, n->ty, n->loc);
    return RCC_xcallfn(S, best, n, NULL, n->loc, 1);
}

/* A 128-bit integer that is added to a pointer */
static RCC_Node *RCC_xoffs(RCC_State *S, RCC_Node *n) { return RCC_xisint128(S, n->ty) ? RCC_xconvert(S, n, S->t_ptrdiff, RCC_I_DIRECT, "operand") : n; }

static int RCC_xoverloadable(const RCC_Type *t) { return RCC_xisclass(t) || t->isenum; }

/* Adds the operator functions y for the operands args to the candidates. */
static int RCC_xopcands(RCC_State *S, RCC_CandIn **in, int n, int *cap, RCC_Sym *y, RCC_Node *args, int how, int memonly) {
    RCC_Look l;
    RCC_Decl *d;
    RCC_Fl *f;
    RCC_Scp *s;
    int from = n, i, eq = how && y == RCC_xopname(S, RCC_T_EQ);
    if (RCC_xisclass(args->ty)) {
        RCC_xlookin(S, RCC_xclsof(args->ty)->sc, y, &l);
        for (f = l.fn; f; f = f->next) {
            if (n == *cap) *in = RCC_xmorecands(S, *in, cap);
            (*in)[n].d = f->d;
            (*in)[n].in = l.cls;
            (*in)[n++].obj = args;
        }
    }
    if (!memonly) {
        int m = n;
        memset(&l, 0, sizeof l);
        if (n == *cap) *in = RCC_xmorecands(S, *in, cap);
        if ((d = RCC_xlocal(S, y)) != NULL) { if (d->kind == RCC_D_SET) l = *(RCC_Look *)(void *)d->cbuf; else { (*in)[n].d = d; (*in)[n++].obj = NULL; } }
        else for (s = S->x->c.sc; s; s = s->up) {
            if (s->kind != RCC_S_NS) continue;
            RCC_xunqns(S, s, y, &l);
            if (RCC_xfound(&l)) break;
        }
        for (f = l.fn; f; f = f->next) {
            if (n == *cap) *in = RCC_xmorecands(S, *in, cap);
            (*in)[n].d = f->d;
            (*in)[n++].obj = NULL;
        }
        n = RCC_xadl(S, y, args, in, m, n, cap);
        for (i = m; i < n; i++) (*in)[i].in = NULL;
    }
    for (i = from; i < n; i++) {
        (*in)[i].how = how;
        if (eq && !RCC_xrewritable(S, (*in)[i].d)) (*in)[i--] = (*in)[--n];
    }
    return n;
}

/* Tries operator functions. unary: b is NULL. Returns NULL if none applies. */
static RCC_Node *RCC_xuserop(RCC_State *S, RCC_Sym *y, RCC_Node *a, RCC_Node *b, int memonly, uint32_t loc) {
    RCC_CandIn *in;
    RCC_Decl *d;
    RCC_Node *na = RCC_alloc(S, &S->tmp, sizeof *na), *nb = NULL, *n;
    int cnt, cap = 32, why = 0, asg = 0, i, op = 0, how;
    for (i = RCC_T_ADDA; i <= RCC_T_SHRA && b; i++) asg |= S->x->opsym[i] == y;
    in = RCC_alloc(S, &S->tmp, (size_t)cap * sizeof *in);
    *na = *a;
    na->next = NULL;
    if (b) { nb = RCC_alloc(S, &S->tmp, sizeof *nb); *nb = *b; nb->next = NULL; na->next = nb; }
    cnt = RCC_xopcands(S, &in, 0, &cap, y, na, 0, memonly);
    if (b && !memonly && S->std >= 2020 && (op = RCC_xcmpop(S, y)) != 0) { /* other operators that can do it */
        RCC_Node *ra = RCC_alloc(S, &S->tmp, sizeof *ra), *rb = RCC_alloc(S, &S->tmp, sizeof *rb);
        RCC_Sym *z = RCC_xopname(S, op == RCC_T_NE || op == RCC_T_EQ ? RCC_T_EQ : RCC_T_CMP3);
        *rb = *na;
        *ra = *nb;
        ra->next = rb;
        rb->next = NULL;
        if (z != y) cnt = RCC_xopcands(S, &in, cnt, &cap, z, na, 1, 0);
        cnt = RCC_xopcands(S, &in, cnt, &cap, z, ra, 2, 0);
    }
    if (!cnt) return NULL;
    d = RCC_xbest(S, in, cnt, NULL, 0, na, b ? 2 : 1, RCC_I_OPER | (memonly || RCC_xisclass(a->ty) || (b && RCC_xisclass(b->ty)) ? 0 : RCC_I_ENUMOP), loc, &why);
    if (!d) {
        if (why == 2 || memonly) RCC_xnomatch(S, why, y->name, in, cnt, memonly ? nb : na, loc);
        return NULL;
    }
    how = in[0].how;
    S->x->rhs1 = (uint8_t)asg;
    if (how == 2) { n = na; na = nb; nb = n; }
    na->next = nb;
    if (nb) nb->next = NULL;
    if (d->sc->cls && RCC_xisclass(na->ty)) RCC_xaccess(S, RCC_xclsof(na->ty), d, na->ty, loc);
    if (in[0].obj) { na->next = NULL; n = RCC_xcallfn(S, d, na, nb, loc, 1); }
    else n = RCC_xcallfn(S, d, NULL, na, loc, 0);
    if (!how) return n;
    if (op == RCC_T_EQ || op == RCC_T_NE) {
        if (n->ty->uq != S->x->t_bool) RCC_error(S, loc, "'%s' does not return 'bool'", RCC_xdeclstr(S, d));
        return op == RCC_T_EQ ? n : RCC_node(S, RCC_N_LNOT, S->x->t_bool, n, NULL);
    }
    return how == 2 ? RCC_xoper(S, op, RCC_xlit0(S), n, loc) : RCC_xoper(S, op, n, RCC_xlit0(S), loc);
}

static RCC_Node *RCC_xboolres(RCC_State *S, RCC_Node *n) {
    if (n->op == RCC_N_CONST) { n = RCC_num(S, S->x->t_bool, n->u.i != 0); return n; }
    n->ty = S->x->t_bool;
    return n;
}

/* Brings an operand to the form that rcc's operators accept. */
static RCC_Node *RCC_xoperand(RCC_State *S, RCC_Node *n) {
    RCC_Type *p;
    n = RCC_xrval(S, n);
    n = RCC_xconstvar(S, n);
    if (n->ty->isenum && !n->ty->scoped) return RCC_xscalar(S, n, RCC_xpromoted(S, n->ty));
    if (!n->ty->isenum && RCC_bfpromo(S, n)) return RCC_xscalar(S, n, RCC_bfpromo(S, n));
    if ((p = RCC_xpromoted(S, n->ty)) != NULL) return RCC_xscalar(S, n, p);
    if (n->ty->xk == RCC_XK_CHAR32 || n->ty->xk == RCC_XK_WCHAR) return RCC_xscalar(S, n, &S->types[n->ty->kind]);
    return n;
}

static void RCC_xbadops(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Tok t;
    const char *s;
    int n;
    t.k = (uint16_t)k;
    n = RCC_spell(&t, &s);
    if (b) RCC_error(S, loc, "no operator '%.*s' for '%s' and '%s'", n, s, RCC_xtystr(S, a->ty), RCC_xtystr(S, b->ty));
    RCC_error(S, loc, "no operator '%.*s' for '%s'", n, s, RCC_xtystr(S, a->ty));
}

/* The type to which two operands, at least one a pointer to member, are converted. */
static RCC_Type *RCC_xcommonmem(RCC_State *S, RCC_Type *a, RCC_Type *b) {
    RCC_Type *t = a->xk == RCC_XK_MEMPTR ? a->uq : b->uq;
    if (a->xk != RCC_XK_MEMPTR || b->xk != RCC_XK_MEMPTR) return t;
    if (a->cls != b->cls && RCC_xbase(S, b->cls, a->cls, NULL)) t = b->uq;
    return t->base->kind == RCC_FUNC ? t : RCC_xmemptr(S, t->cls, RCC_xqual(S, t->base, RCC_xcv(a->base) | RCC_xcv(b->base)));
}

/* The type two pointers have in common for comparisons and ?:. NULL if none. */
static RCC_Type *RCC_xcommonptr(RCC_State *S, RCC_Type *a, RCC_Type *b) {
    RCC_Type *x = a->base, *y = b->base, *t;
    int q;
    if (a->uq == b->uq) return a->uq;
    q = RCC_xcv(x) | RCC_xcv(y);
    if (RCC_xuq(S, x) == RCC_xuq(S, y)) t = x;
    else if (x->kind == RCC_VOID || y->kind == RCC_VOID) t = RCC_VOID_T(S);
    else if (RCC_xisclass(x) && RCC_xisclass(y) && RCC_xbase(S, x, y, NULL)) t = y;
    else if (RCC_xisclass(x) && RCC_xisclass(y) && RCC_xbase(S, y, x, NULL)) t = x;
    else if (x->kind == RCC_FUNC && y->kind == RCC_FUNC) return RCC_xqualconv(S, x, y) ? b->uq : RCC_xqualconv(S, y, x) ? a->uq : NULL;
    else if (RCC_xisptr(x) && RCC_xisptr(y)) { /* different qualifiers further down */
        t = RCC_xcommonptr(S, x, y);
        if (!t) return NULL;
        return RCC_xptr(S, RCC_xqual(S, t, q | RCC_CONST));
    } else if (RCC_xqualconv(S, x, y)) return b->uq;
    else if (RCC_xqualconv(S, y, x)) return a->uq;
    else return NULL;
    return RCC_xptr(S, RCC_xqual(S, t, q));
}

/* C++26 has no arithmetic between two enumerations, or one and a floating-point number. */
static int RCC_xmixed(RCC_State *S, const RCC_Type *a, const RCC_Type *b) {
    return S->std >= 2026 && ((a->isenum && (RCC_isflo(b) || (b->isenum && a->uq != b->uq))) || (b->isenum && RCC_isflo(a)));
}

/* Built-in binary operators on scalars. */
static RCC_Node *RCC_xbuiltinop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    int cmp = k == '<' || k == '>' || (k >= RCC_T_LE && k <= RCC_T_NE), eq = k == RCC_T_EQ || k == RCC_T_NE;
    RCC_Node *n;
    RCC_Type *t;
    if (k == RCC_T_CMP3) return RCC_xspaceship(S, a, b, loc);
    if (RCC_xisvec(a->ty) || RCC_xisvec(b->ty)) return RCC_xvecop(S, k, a, b, loc);
    if (k == RCC_T_LAND || k == RCC_T_LOR) {
        a = RCC_xbool(S, a);
        b = RCC_xbool(S, b);
        if (a->op == RCC_N_CONST) {
            if ((k == RCC_T_LAND) == !a->u.i) return RCC_num(S, S->x->t_bool, k == RCC_T_LOR);
            return b;
        }
        n = RCC_node(S, k == RCC_T_LAND ? RCC_N_LAND : RCC_N_LOR, S->x->t_bool, a, b);
        n->loc = loc;
        return n;
    }
    if (cmp && S->std >= 2026 && a->ty->kind == RCC_ARRAY && b->ty->kind == RCC_ARRAY) RCC_xbadops(S, k, a, b, loc);
    if (k != RCC_T_SHL && k != RCC_T_SHR && RCC_xmixed(S, a->ty, b->ty)) RCC_xbadops(S, k, a, b, loc);
    a = RCC_xoperand(S, a);
    b = RCC_xoperand(S, b);
    if (eq && a->ty->xk == RCC_XK_NULLPTR && RCC_xisnull0(b)) b = RCC_num(S, a->ty->uq, 0);
    if (eq && b->ty->xk == RCC_XK_NULLPTR && RCC_xisnull0(a)) a = RCC_num(S, b->ty->uq, 0);
    if (eq && a->ty->xk == RCC_XK_INFO && b->ty->xk == RCC_XK_INFO) {
        if (a->op == RCC_N_CONST && b->op == RCC_N_CONST) return RCC_num(S, S->x->t_bool, (a->u.i == b->u.i) == (k == RCC_T_EQ));
        return RCC_node(S, k == RCC_T_EQ ? RCC_EQ : RCC_NE, S->x->t_bool, a, b);
    }
    if (a->ty->xk == RCC_XK_INFO || b->ty->xk == RCC_XK_INFO) RCC_xbadops(S, k, a, b, loc);
    if (a->ty->xk == RCC_XK_NULLPTR && b->ty->xk == RCC_XK_NULLPTR && cmp) {
        RCC_Node *r = RCC_num(S, S->x->t_bool, k == RCC_T_EQ || k == RCC_T_LE || k == RCC_T_GE);
        if (b->op != RCC_N_CONST) r = RCC_node(S, RCC_N_COMMA, r->ty, b, r);
        return a->op != RCC_N_CONST ? RCC_node(S, RCC_N_COMMA, r->ty, a, r) : r;
    }
    if (a->ty->xk == RCC_XK_MEMPTR || b->ty->xk == RCC_XK_MEMPTR) {
        if (!eq) RCC_xbadops(S, k, a, b, loc);
        t = RCC_xcommonmem(S, a->ty, b->ty);
        a = RCC_xconvert(S, a, t, 0, "comparison");
        b = RCC_xconvert(S, b, t, 0, "comparison");
        if (t->kind != RCC_STRUCT) { n = RCC_node(S, k == RCC_T_EQ ? RCC_EQ : RCC_NE, S->x->t_bool, a, b); return n; }
        { /* equal if the functions are, and for non-null ones the adjustments */
            RCC_Type *w = S->t_ptrdiff, *pw = RCC_xptr(S, w);
            int s1 = S->f ? RCC_newslot(S, 16, 8) : 0, s2 = S->f ? RCC_newslot(S, 16, 8) : 0;
#define RCC_W(s, o) RCC_node(S, RCC_N_DEREF, w, RCC_xoffset(S, RCC_node(S, RCC_N_ADDR, pw, RCC_slotnode(S, t, s), NULL), o, pw), NULL)
            n = RCC_node(S, RCC_N_LOR, S->x->t_bool, RCC_node(S, RCC_EQ, S->x->t_bool, RCC_W(s1, 8), RCC_W(s2, 8)), RCC_node(S, RCC_EQ, S->x->t_bool, RCC_W(s1, 0), RCC_num(S, w, 0)));
            if (S->arch == RCC_ARM64) /* or both null: see RCC_xconvert */
                n->b = RCC_node(S, RCC_N_LAND, S->x->t_bool, n->b, RCC_node(S, RCC_EQ, S->x->t_bool, RCC_node(S, RCC_AND, w, RCC_node(S, RCC_OR, w, RCC_W(s1, 8), RCC_W(s2, 8)), RCC_num(S, w, 1)), RCC_num(S, w, 0)));
            n = RCC_node(S, RCC_N_LAND, S->x->t_bool, RCC_node(S, RCC_EQ, S->x->t_bool, RCC_W(s1, 0), RCC_W(s2, 0)), n);
#undef RCC_W
            if (k == RCC_T_NE) n = RCC_node(S, RCC_N_LNOT, S->x->t_bool, n, NULL);
            n = RCC_node(S, RCC_N_XLET, S->x->t_bool, b, n);
            n->u.i = s2;
            n = RCC_node(S, RCC_N_XLET, S->x->t_bool, a, n);
            n->u.i = s1;
            return n;
        }
    }
    if (cmp && (RCC_xisptr(a->ty) || RCC_xisptr(b->ty))) {
        if (RCC_xisptr(a->ty) && RCC_xisptr(b->ty)) {
            t = RCC_xcommonptr(S, a->ty, b->ty);
            if (!t) RCC_xbadops(S, k, a, b, loc);
        } else {
            t = RCC_xisptr(a->ty) ? a->ty->uq : b->ty->uq;
            if (!RCC_xisnull0(RCC_xisptr(a->ty) ? b : a) && (RCC_xisptr(a->ty) ? b : a)->ty->xk != RCC_XK_NULLPTR) RCC_xbadops(S, k, a, b, loc);
        }
        a = RCC_xscalar(S, a, t);
        b = RCC_xscalar(S, b, t);
        a = RCC_cast(S, a, S->t_size);
        b = RCC_cast(S, b, S->t_size);
        n = RCC_xboolres(S, RCC_binary(S, k, a, b, loc));
        n->loc = loc;
        return n;
    }
    if (a->ty->scoped && a->ty->isenum && a->ty->uq == b->ty->uq && cmp) {
        t = a->ty->under ? a->ty->under : RCC_INT_T(S);
        a = RCC_xscalar(S, a, t);
        b = RCC_xscalar(S, b, t);
    }
    if (RCC_xisclass(a->ty) || RCC_xisclass(b->ty) || a->ty->kind == RCC_VOID || b->ty->kind == RCC_VOID || (a->ty->isenum && a->ty->scoped) || (b->ty->isenum && b->ty->scoped) ||
        a->ty->xk == RCC_XK_NULLPTR || b->ty->xk == RCC_XK_NULLPTR) RCC_xbadops(S, k, a, b, loc);
    if (RCC_xisptr(a->ty) || RCC_xisptr(b->ty)) {
        int pp = RCC_xisptr(a->ty) && RCC_xisptr(b->ty);
        if (pp ? k != '-' || RCC_xuq(S, a->ty->base) != RCC_xuq(S, b->ty->base) : (k != '+' && !(k == '-' && RCC_xisptr(a->ty))) || !RCC_isint(RCC_xisptr(a->ty) ? b->ty : a->ty)) RCC_xbadops(S, k, a, b, loc);
        t = RCC_xisptr(a->ty) ? a->ty->base : b->ty->base;
        if (RCC_xisclass(t) && !RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
        if (S->x->soft && (t->kind == RCC_VOID || t->kind == RCC_FUNC)) RCC_xbadops(S, k, a, b, loc); /* only an extension */
        n = RCC_binary(S, k, a, b, loc);
        n->loc = loc;
        return n;
    }
    if ((RCC_isflo(a->ty) || RCC_isflo(b->ty)) && (k == '%' || k == '&' || k == '|' || k == '^' || k == RCC_T_SHL || k == RCC_T_SHR)) RCC_xbadops(S, k, a, b, loc);
    if ((k == '/' || k == '%') && b->op == RCC_N_CONST && !b->u.i && S->x->soft) RCC_error(S, loc, "division by zero");
    n = RCC_binary(S, k, a, b, loc);
    if (cmp) n = RCC_xboolres(S, n);
    n->loc = loc;
    return n;
}

/* The target of an assignment, in a form that is evaluated once. */
static RCC_Node *RCC_xlval(RCC_State *S, RCC_Node *a, uint32_t loc) {
    if (RCC_xvc(a) != 1 || a->ty->kind == RCC_FUNC || a->ty->kind == RCC_ARRAY || a->op == RCC_N_XOVL) RCC_error(S, loc, "expression is not assignable");
    if (RCC_xcv(a->ty) & RCC_CONST) RCC_error(S, loc, "assignment of a read-only location");
    if (a->op != RCC_N_VAR && a->op != RCC_N_DEREF && a->op != RCC_N_MEMBER && a->op != RCC_N_SLOT) a = RCC_node(S, RCC_N_DEREF, a->ty, RCC_xaddr(S, a, NULL), NULL);
    return a;
}

/* a op= b, ++a, a++ on scalars */
static RCC_Node *RCC_xopassign(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, int post, uint32_t loc) {
    RCC_Node *t, *n, *v = NULL;
    a = RCC_xlval(S, a, loc);
    if (RCC_xisvec(a->ty) || RCC_xisvec(b->ty)) return RCC_xvecassign(S, k, a, b, post, loc);
    if (a->ty->isenum || a->ty->xk == RCC_XK_NULLPTR || a->ty->kind == RCC_VOID) RCC_xbadops(S, k, a, b, loc);
    if (RCC_xisptr(a->ty) && RCC_xisclass(a->ty->base) && !RCC_xcomplete(S, a->ty->base)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, a->ty->base));
    t = RCC_node(S, RCC_N_TMP, a->ty->uq, NULL, NULL);
    n = t;
    if (RCC_bfpromo(S, a)) n = RCC_node(S, RCC_N_CAST, RCC_bfpromo(S, a), t, NULL);
    b = RCC_xoperand(S, b);
    if (RCC_xisptr(a->ty) ? !RCC_isint(b->ty) || (k != '+' && k != '-') : !RCC_xisarith(b->ty)) RCC_xbadops(S, k, a, b, loc);
    if (!post && !(RCC_xpure(a) && RCC_xpure(b)) && a->op != RCC_N_VAR && b->op != RCC_N_CONST) { /* the right side comes first */
        v = RCC_node(S, RCC_N_XLET, a->ty, b, NULL);
        v->u.i = S->f ? RCC_newslot(S, RCC_sizeof(S, b->ty), RCC_alignof(S, b->ty)) : 0;
        b = RCC_slotnode(S, b->ty, (int)v->u.i);
    }
    n = RCC_node(S, post ? RCC_N_POSTOP : RCC_N_ASGOP, post ? a->ty->uq : a->ty, a, RCC_cast(S, RCC_binary(S, k, n, b, loc), a->ty->uq));
    n->c = t;
    n->loc = loc;
    if (v) { v->b = n; n = v; }
    return n;
}

static RCC_Node *RCC_xassignto(RCC_State *S, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Node *n;
    if (RCC_xisclass(a->ty)) {
        RCC_Cls *c = RCC_xclsof(a->ty);
        RCC_xcomplete(S, a->ty);
        RCC_xdeclimplicit(S, c);
        n = NULL;
        if (b->op == RCC_N_XBRACE) {
            RCC_Look l;
            RCC_CandIn *in;
            int m, cap, why;
            RCC_Decl *d;
            RCC_xlookin(S, c->sc, S->x->y_asg, &l);
            in = RCC_xcands(S, l.fn, l.cls, a, &m, &cap);
            d = RCC_xbest(S, in, m, NULL, 0, b, 1, 0, loc, &why);
            if (!d) RCC_xnomatch(S, why, "operator=", in, m, b, loc);
            if ((d->ck == 10 || d->ck == 11) && (d->implicit || d->dflt) && !(d->ck == 10 ? c->ntcasg : c->ntmasg) && !d->del) goto plain;
            S->x->rhs1 = 1;
            return RCC_xcallfn(S, d, a, b, loc, 1);
        }
        {
            RCC_Look l;
            RCC_CandIn *in;
            int m, cap, why;
            RCC_Decl *d;
            RCC_xlookin(S, c->sc, S->x->y_asg, &l);
            in = RCC_xcands(S, l.fn, l.cls, a, &m, &cap);
            d = RCC_xbest(S, in, m, NULL, 0, b, 1, 0, loc, &why);
            if (!d) RCC_xnomatch(S, why, "operator=", in, m, b, loc);
            if (d->del) RCC_xdeleted(S, d, loc);
            if (d->sc->cls == c) RCC_xaccess(S, c, d, a->ty, loc);
            if ((d->ck == 10 || d->ck == 11) && (d->implicit || d->dflt) && !(d->ck == 10 ? c->ntcasg : c->ntmasg)) goto plain;
            S->x->rhs1 = 1;
            return RCC_xcallfn(S, d, a, b, loc, 1);
        }
    plain: /* copies the bytes */
        b = RCC_xconvert(S, b, RCC_xref(S, RCC_xqual(S, a->ty->uq, RCC_CONST), 1), 0, "assignment");
        if (c->empty) { n = RCC_node(S, RCC_N_COMMA, a->ty, RCC_xaddr(S, b, NULL), a); return n; }
        if (a->op != RCC_N_VAR && a->op != RCC_N_DEREF && a->op != RCC_N_MEMBER && a->op != RCC_N_SLOT) a = RCC_node(S, RCC_N_DEREF, a->ty, RCC_xaddr(S, a, NULL), NULL);
        n = RCC_node(S, RCC_N_ASSIGN, a->ty, a, b);
        n->loc = loc;
        return n;
    }
    a = RCC_xlval(S, a, loc);
    b = b->op == RCC_N_XBRACE ? RCC_xbraceinit(S, a->ty->uq, b, 0, loc) : RCC_xconvert(S, b, a->ty->uq, 0, "assignment");
    n = RCC_node(S, RCC_N_ASSIGN, a->ty, a, b);
    n->loc = loc;
    return n;
}

/* Any binary operator, except assignment. */
static RCC_Node *RCC_xoper(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Node *n;
    if (RCC_xisdep(a) || RCC_xisdep(b)) {
        if ((a->op == RCC_N_XDEP || a->ty->dep) || (b->op == RCC_N_XDEP || b->ty->dep)) { n = RCC_xdepnode(S); n->loc = loc; return n; }
    }
    if (RCC_xoverloadable(a->ty) || RCC_xoverloadable(b->ty)) {
        n = RCC_xuserop(S, RCC_xopname(S, k), a, b, 0, loc);
        if (n) return n;
        if (k != ',') { if (k != RCC_T_LAND && k != RCC_T_LOR) { a = RCC_xtoscalar(S, a, RCC_xisptr(b->ty)); b = RCC_xtoscalar(S, b, RCC_xisptr(a->ty)); if (RCC_xisptr(a->ty) || a->ty->kind == RCC_ARRAY) b = RCC_xoffs(S, b); else if (RCC_xisptr(b->ty) || b->ty->kind == RCC_ARRAY) a = RCC_xoffs(S, a); } }
    }
    return RCC_xbuiltinop(S, k, a, b, loc);
}

/* a op= b in general; k is the plain operator. */
static RCC_Node *RCC_xcompound(RCC_State *S, int k, int ak, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Node *n;
    if (RCC_xisdep(a) || RCC_xisdep(b)) return RCC_xdepnode(S);
    if (RCC_xoverloadable(a->ty) || RCC_xoverloadable(b->ty)) {
        n = RCC_xuserop(S, RCC_xopname(S, ak), a, b, 0, loc);
        if (n) return n;
        b = RCC_xoffs(S, RCC_xtoscalar(S, b, 0));
    }
    return RCC_xopassign(S, k, a, b, 0, loc);
}

/* ---- casts ---- */


static RCC_Node *RCC_xprval(RCC_State *S, RCC_Node *n, RCC_Type *t) { /* a value even if n is a variable */
    if (n->ty == t && !RCC_xvc(n)) return n;
    return RCC_node(S, RCC_N_CAST, t, n, NULL);
}

static RCC_Node *RCC_xreinterpret(RCC_State *S, RCC_Node *n, RCC_Type *t, uint32_t loc) {
    int fc, tc;
    if (t->ref) {
        if (n->op == RCC_N_XOVL) n = RCC_xrval(S, n)->a;
        if (!RCC_xvc(n)) RCC_error(S, loc, "invalid cast of a value to '%s'", RCC_xtystr(S, t));
        return RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, t->base)), t->base, t->ref == 2 && t->base->kind != RCC_FUNC ? 2 : 1);
    }
    if (n->op == RCC_N_XOVL) { RCC_Decl *d = RCC_xaddrofovl(S, n, NULL); if (!d) RCC_xbadconv(S, n, t, "cast"); }
    n = RCC_xrval(S, n);
    fc = RCC_xcat(n->ty);
    tc = RCC_xcat(t);
    if (n->ty->uq == t->uq) return RCC_xprval(S, n, t->uq);
    if ((RCC_xisvec(n->ty) || RCC_xisvec(t)) && !RCC_xisclass(n->ty) && !RCC_xisclass(t) && n->ty->kind != RCC_VOID && RCC_sizeof(S, n->ty) == RCC_sizeof(S, t)) return RCC_xvecbits(S, n, t);
    if ((fc == RCC_C_PTR || fc == RCC_C_NULL) && ((tc == RCC_C_INT || tc == RCC_C_ENUM) && RCC_sizeof(S, t) == 8)) return RCC_cast(S, n, t->uq);
    if ((fc == RCC_C_INT || fc == RCC_C_ENUM || fc == RCC_C_PTR) && tc == RCC_C_PTR) return RCC_cast(S, n, t->uq);
    if (fc == RCC_C_MEMPTR && tc == RCC_C_MEMPTR && n->ty->kind == t->kind) return RCC_node(S, RCC_N_CAST, t->uq, n, NULL);
    RCC_error(S, loc, "invalid cast from '%s' to '%s'", RCC_xtystr(S, n->ty), RCC_xtystr(S, t));
    return n;
}

/* Are two types equal except for qualifiers at any level? */
static int RCC_xsimilar(RCC_State *S, RCC_Type *a, RCC_Type *b) {
    for (;;) {
        a = RCC_xuq(S, a);
        b = RCC_xuq(S, b);
        if (a == b) return 1;
        if (RCC_xisptr(a) && RCC_xisptr(b)) { a = a->base; b = b->base; }
        else if (a->xk == RCC_XK_MEMPTR && b->xk == RCC_XK_MEMPTR && a->cls == b->cls) { a = a->base; b = b->base; }
        else if (a->kind == RCC_ARRAY && b->kind == RCC_ARRAY && a->len == b->len) { a = a->base; b = b->base; }
        else return 0;
    }
}

static RCC_Node *RCC_xconstcast(RCC_State *S, RCC_Node *n, RCC_Type *t, uint32_t loc) {
    if (t->ref) {
        if (!RCC_xsimilar(S, n->ty, t->base) || (t->ref == 1 && RCC_xvc(n) != 1)) RCC_error(S, loc, "invalid const_cast from '%s' to '%s'", RCC_xtystr(S, n->ty), RCC_xtystr(S, t));
        if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
        return RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, t->base)), t->base, t->ref);
    }
    n = RCC_xrval(S, n);
    if (!RCC_xsimilar(S, n->ty, t) || !(RCC_xisptr(t) || t->xk == RCC_XK_MEMPTR || RCC_xisnull0(n))) RCC_error(S, loc, "invalid const_cast from '%s' to '%s'", RCC_xtystr(S, n->ty), RCC_xtystr(S, t));
    return RCC_cast(S, n, t->uq);
}

/* Can static_cast do it? If not and cstyle is set, returns NULL. */
static RCC_Node *RCC_xstaticcast(RCC_State *S, RCC_Node *n, RCC_Type *t, uint32_t loc, int cstyle) {
    RCC_Type *f = n->ty, *u;
    RCC_Path w;
    RCC_Ics c;
    int fc, tc;
    if (RCC_xisdep(n) || t->dep) { n = RCC_xdepnode(S); n->ty = t; n->sub2 = t->ref; if (t->ref) n->ty = t->base; return n; }
    if (n->op == RCC_N_XBRACE) return RCC_xbraceinit(S, t, n, RCC_I_DIRECT | RCC_I_CAST, loc);
    if (t->kind == RCC_ARRAY && t->len < 0 && S->std >= 2020) return RCC_xconstruct(S, t, n, RCC_I_DIRECT, loc);
    if (t->kind == RCC_VOID) {
        if (n->op == RCC_N_XOVL) n = RCC_xrval(S, n);
        return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_xisclass(n->ty) || n->ty->kind == RCC_ARRAY ? RCC_xvc(n) ? RCC_xaddr(S, n, NULL) : RCC_xaddr(S, RCC_xtemp(S, n), NULL) : n, NULL);
    }
    if (n->op == RCC_N_XOVL && t->xk == RCC_XK_MEMPTR) { /* maybe a function of another class */
        RCC_Decl *d = RCC_xaddrofovl(S, n, t);
        if (d && d->meth && !d->stat) { n = RCC_xmfnode(S, d); f = n->ty; }
    }
    if (t->ref) {
        u = t->base;
        if (RCC_xisclass(u) && RCC_xisclass(f) && RCC_xbase(S, u, f, &w) && RCC_xvc(n)) { /* down to a derived class */
            RCC_Node *p;
            if (w.virt) RCC_error(S, loc, "cannot cast from virtual base '%s'", RCC_xtystr(S, f));
            if (RCC_xcv(f) & ~RCC_xcv(u) && !cstyle) RCC_error(S, loc, "static_cast drops qualifiers");
            if (!cstyle) RCC_xaccbase(S, u, f, loc);
            p = RCC_xoffset(S, RCC_xaddr(S, n, NULL), -w.off, RCC_xptr(S, u));
            return RCC_xderef(S, p, u, t->ref);
        }
        if (n->op != RCC_N_XOVL && t->ref == 2 && RCC_xvc(n) && f->kind != RCC_FUNC) {
            int dist;
            if (RCC_xrelated(S, f, u, &dist) && !(RCC_xcv(f) & ~RCC_xcv(u))) {
                if (dist) n = RCC_xbaselv(S, n, u, loc);
                return RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, u)), u, 2);
            }
        }
        if (cstyle) { memset(&c, 0, sizeof c); RCC_xics(S, n, t, RCC_I_DIRECT, &c); if (c.rank == RCC_CV_NO) return NULL; }
        return RCC_xconvert(S, n, t, RCC_I_DIRECT, "static_cast");
    }
    if (n->op != RCC_N_XOVL && !RCC_xisclass(t) && !RCC_xisclass(f)) {
        n = RCC_xrval(S, n);
        f = n->ty;
        fc = RCC_xcat(f);
        tc = RCC_xcat(t);
        if ((tc == RCC_C_ENUM && (fc == RCC_C_INT || fc == RCC_C_FLOAT || fc == RCC_C_ENUM)) || (fc == RCC_C_ENUM && (tc == RCC_C_INT || tc == RCC_C_FLOAT))) return RCC_xprval(S, RCC_xscalar(S, n, t), t->uq);
        if (fc == RCC_C_PTR && tc == RCC_C_PTR) {
            if (f->base->kind == RCC_VOID && t->base->kind != RCC_FUNC && !(RCC_xcv(f->base) & ~RCC_xcv(t->base))) return RCC_cast(S, RCC_xprval(S, n, f->uq), t->uq);
            if (RCC_xisclass(t->base) && RCC_xisclass(f->base) && RCC_xbase(S, t->base, f->base, &w)) {
                RCC_Node *q, *r;
                int s;
                if (w.virt) RCC_error(S, loc, "cannot cast from virtual base '%s'", RCC_xtystr(S, f->base));
                if (!cstyle) RCC_xaccbase(S, t->base, f->base, loc);
                if (RCC_xcv(f->base) & ~RCC_xcv(t->base) && !cstyle) RCC_error(S, loc, "static_cast drops qualifiers");
                if (!w.off) return RCC_node(S, RCC_N_CAST, t->uq, n, NULL);
                if (n->op == RCC_N_VAR && n->u.d->sp == 100) return RCC_xoffset(S, n, -w.off, t->uq);
                s = S->f ? RCC_newslot(S, 8, 8) : 0;
                q = RCC_slotnode(S, f->uq, s);
                r = RCC_node(S, RCC_N_COND, t->uq, RCC_node(S, RCC_N_CAST, S->x->t_bool, q, NULL), RCC_xoffset(S, q, -w.off, t->uq));
                r->c = RCC_num(S, t->uq, 0);
                r = RCC_node(S, RCC_N_XLET, t->uq, n, r);
                r->u.i = s;
                return r;
            }
        }
        if (fc == RCC_C_MEMPTR && tc == RCC_C_MEMPTR && RCC_xbase(S, f->cls, t->cls, &w)) return RCC_xscalar(S, n, t);
    }
    if (cstyle) {
        memset(&c, 0, sizeof c);
        RCC_xics(S, n, t, RCC_I_DIRECT, &c);
        if (c.rank == RCC_CV_NO && !RCC_xisclass(t)) return NULL;
    }
    n = RCC_xconstruct(S, t, n, RCC_I_DIRECT, loc);
    return RCC_xisclass(t) ? n : RCC_xprval(S, n, t->uq);
}

/* (T)x and T(x) */
static RCC_Node *RCC_xcast(RCC_State *S, RCC_Node *n, RCC_Type *t, uint32_t loc) {
    RCC_Node *r;
    if (RCC_xisdep(n) || t->dep) return RCC_xstaticcast(S, n, t, loc, 1);
    if (n->op != RCC_N_XBRACE && n->op != RCC_N_XOVL && t->ref && RCC_xvc(n) && RCC_xsimilar(S, n->ty, t->base) && !(t->ref == 1 && RCC_xvc(n) != 1)) return RCC_xconstcast(S, n, t, loc);
    if (n->op != RCC_N_XBRACE && n->op != RCC_N_XOVL && RCC_xisptr(t) && RCC_xisptr(RCC_xdecayty(S, n->ty)) && RCC_xsimilar(S, RCC_xdecayty(S, n->ty), t)) return RCC_xconstcast(S, n, t, loc);
    if (RCC_xisptr(t) && RCC_xisptr(n->ty) && RCC_xcv(n->ty->base) & ~RCC_xcv(t->base)) /* a const_cast first */
        n = RCC_cast(S, RCC_xprval(S, n, n->ty->uq), RCC_xptr(S, RCC_xqual(S, n->ty->base, 0) == n->ty->base ? RCC_xqualto(S, n->ty->base, RCC_xcv(t->base)) : n->ty->base));
    if (t->ref && RCC_xvc(n) && RCC_xcv(n->ty) & ~RCC_xcv(t->base)) n = RCC_xderef(S, RCC_xaddr(S, n, RCC_xptr(S, RCC_xqualto(S, n->ty, RCC_xcv(t->base)))), RCC_xqualto(S, n->ty, RCC_xcv(t->base)), RCC_xvc(n));
    S->x->anybase = 1;
    r = RCC_xstaticcast(S, n, t, loc, 1);
    S->x->anybase = 0;
    return r ? r : RCC_xreinterpret(S, n, t, loc);
}

static RCC_Node *RCC_xdyncast(RCC_State *S, RCC_Node *n, RCC_Type *t, uint32_t loc) {
    RCC_Type *to = t->base, *from;
    RCC_Node *p, *c, *a, *q;
    RCC_Path w;
    int s;
    if (RCC_xisdep(n) || t->dep) return RCC_xstaticcast(S, n, t, loc, 0);
    if (t->ref) { from = n->ty; if (!RCC_xvc(n)) n = RCC_xtemp(S, n); p = RCC_xaddr(S, n, NULL); }
    else { n = RCC_xrval(S, n); if (!RCC_xisptr(t) || !RCC_xisptr(n->ty)) RCC_error(S, loc, "invalid dynamic_cast"); from = n->ty->base; p = n; }
    if (!RCC_xisclass(from) || (to->kind != RCC_VOID && !RCC_xisclass(to))) RCC_error(S, loc, "dynamic_cast needs classes");
    RCC_xcomplete(S, from);
    if (to->kind != RCC_VOID) RCC_xcomplete(S, to);
    if (from->uq == to->uq || (to->kind != RCC_VOID && RCC_xbase(S, from, to, &w))) return RCC_xconvert(S, n, t, 0, "dynamic_cast");
    if (!RCC_xclsof(from)->dyn) RCC_error(S, loc, "'%s' has no virtual functions", RCC_xtystr(S, from));
    s = S->f ? RCC_newslot(S, 8, 8) : 0;
    q = RCC_slotnode(S, S->t_voidp, s);
    if (to->kind == RCC_VOID) { /* the whole object: offset-to-top in the vtable */
        a = RCC_node(S, RCC_N_DEREF, RCC_xptr(S, S->t_ptrdiff), q, NULL);
        a->a = RCC_node(S, RCC_N_CAST, RCC_xptr(S, RCC_xptr(S, S->t_ptrdiff)), q, NULL);
        a = RCC_node(S, RCC_N_DEREF, S->t_ptrdiff, RCC_node(S, RCC_ADD, RCC_xptr(S, S->t_ptrdiff), a, RCC_num(S, S->t_ptrdiff, -16)), NULL);
        c = RCC_node(S, RCC_ADD, t->uq, q, a);
    } else {
        int64_t hint = !RCC_xpublic(RCC_xclsof(to), RCC_xclsof(from)) ? -2 : RCC_xbase(S, to, from, &w) ? w.n > 1 ? -3 : w.virt ? -1 : w.off : -2;
        RCC_Decl *f = RCC_xruntime(S, "__dynamic_cast", "ppppl");
        RCC_Node *v1 = RCC_xvarnode(S, RCC_xtypeinfo(S, from->uq, loc), loc), *v2 = RCC_xvarnode(S, RCC_xtypeinfo(S, to->uq, loc), loc), *h = RCC_num(S, S->t_ptrdiff, hint);
        a = RCC_node(S, RCC_N_CAST, S->t_voidp, q, NULL);
        a->next = RCC_node(S, RCC_N_CAST, S->t_voidp, RCC_node(S, RCC_N_ADDR, S->t_voidp, v1, NULL), NULL);
        a->next->next = RCC_node(S, RCC_N_CAST, S->t_voidp, RCC_node(S, RCC_N_ADDR, S->t_voidp, v2, NULL), NULL);
        a->next->next->next = h;
        c = RCC_xcallfn(S, f, NULL, a, loc, 0);
        c = RCC_node(S, RCC_N_CAST, RCC_xptr(S, to), c, NULL);
        if (t->ref) { /* a failed cast throws */
            int s2 = S->f ? RCC_newslot(S, 8, 8) : 0;
            RCC_Node *r = RCC_slotnode(S, RCC_xptr(S, to), s2), *bad = RCC_xcallfn(S, RCC_xruntime(S, "__cxa_bad_cast", "n"), NULL, NULL, loc, 0), *k;
            S->x->c.throws = 1;
            k = RCC_node(S, RCC_N_COND, RCC_VOID_T(S), RCC_node(S, RCC_N_CAST, S->x->t_bool, r, NULL), RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL));
            k->c = bad;
            k = RCC_node(S, RCC_N_COMMA, RCC_xptr(S, to), k, r);
            c = RCC_node(S, RCC_N_XLET, RCC_xptr(S, to), c, k);
            c->u.i = s2;
        }
    }
    if (!t->ref) {
        RCC_Node *z = RCC_num(S, c->ty, 0);
        c = RCC_node(S, RCC_N_COND, t->uq, RCC_node(S, RCC_N_CAST, S->x->t_bool, q, NULL), c);
        c->c = z;
    }
    p = RCC_node(S, RCC_N_CAST, S->t_voidp, p, NULL);
    c = RCC_node(S, RCC_N_XLET, c->ty, p, c);
    c->u.i = s;
    return t->ref ? RCC_xderef(S, c, to, t->ref) : c;
}

/* ---- new and delete ---- */

/* *al: the second argument is an alignment. It is taken away if no function wants it. */
static RCC_Decl *RCC_xfindnew(RCC_State *S, RCC_Sym *y, RCC_Type *t, int global, RCC_Node *args, int *al, uint32_t loc) {
    RCC_Look l;
    RCC_CandIn *in;
    RCC_Decl *d;
    int n, cap, why;
    memset(&l, 0, sizeof l);
    if (!global && RCC_xisclass(t)) RCC_xlookin(S, RCC_xclsof(t)->sc, y, &l);
    if (!l.fn) RCC_xlookin(S, S->x->glob, y, &l);
    in = RCC_xcands(S, l.fn, NULL, NULL, &n, &cap);
    d = RCC_xbest(S, in, n, NULL, 0, args, RCC_xcount(args), 0, loc, &why);
    if (!d && *al) {
        args->next = args->next->next;
        *al = 0;
        d = RCC_xbest(S, in, n, NULL, 0, args, RCC_xcount(args), 0, loc, &why);
    }
    if (!d) RCC_xnomatch(S, why, y->name, in, n, args, loc);
    return d;
}

/* The matching operator delete, by number of parameters; prefers (void *). */
/* Is d operator delete(T *, std::destroying_delete_t), which also calls the destructor? */
static int RCC_xdestroying(RCC_State *S, const RCC_Decl *d) {
    RCC_Field *q = d->ty->params ? d->ty->params->next : NULL;
    return S->std >= 2020 && q && RCC_xisclass(q->ty) && !strcmp(RCC_xclsof(q->ty)->d->name ? RCC_xclsof(q->ty)->d->name->name : "", "destroying_delete_t");
}

static RCC_Decl *RCC_xfinddelete(RCC_State *S, RCC_Sym *y, RCC_Type *t, int global, int al, uint32_t loc) {
    RCC_Look l;
    RCC_Fl *f;
    RCC_Decl *best = NULL;
    memset(&l, 0, sizeof l);
    if (!global && RCC_xisclass(t)) { RCC_xcomplete(S, t); RCC_xlookin(S, RCC_xclsof(t)->sc, y, &l); }
    if (!l.fn) RCC_xlookin(S, S->x->glob, y, &l);
    for (f = l.fn; f; f = f->next) {
        RCC_Field *p = f->d->ty->params, *q = p ? p->next : NULL;
        int sized = q && q->ty == S->t_size, kills = RCC_xdestroying(S, f->d), aligned = q && (sized ? q->next && q->next->ty->isenum : q->ty->isenum);
        if (kills) return f->d;
        if (q && !sized && !aligned) continue;
        if (q && q->next && !aligned) continue;
        if (al != aligned) continue;
        if (!best || (l.cls ? !sized : sized)) best = f->d;
    }
    if (!best) RCC_error(S, loc, "no suitable '%s'", y->name);
    return best;
}

static RCC_Node *RCC_xdelcall(RCC_State *S, RCC_Decl *d, RCC_Node *p, RCC_Node *size, int64_t al, uint32_t loc) {
    RCC_Field *q = d->ty->params->next;
    RCC_Node *a = RCC_node(S, RCC_N_CAST, S->t_voidp, p, NULL), **t = &a->next;
    if (RCC_xdestroying(S, d)) { a->ty = d->ty->params->ty; *t = RCC_xvalueinit(S, q->ty, loc); t = &(*t)->next; q = q->next; }
    if (q && q->ty == S->t_size) { *t = size; size->next = NULL; t = &size->next; q = q->next; }
    if (q && q->ty->isenum) *t = RCC_num(S, q->ty, al);
    return RCC_xcallfn(S, d, NULL, a, loc, 0);
}

static int RCC_xoveraligned(RCC_State *S, RCC_Type *t) { return !t->dep && RCC_xcat(t) != RCC_C_VOID && RCC_alignof(S, t) > 16; }

/* The operator delete that takes back what the placement operator new nw gave. */
static RCC_Decl *RCC_xplacedelete(RCC_State *S, RCC_Sym *y, RCC_Type *t, int global, RCC_Decl *nw) {
    RCC_Look l;
    RCC_Fl *f;
    memset(&l, 0, sizeof l);
    if (!global && RCC_xisclass(t)) RCC_xlookin(S, RCC_xclsof(t)->sc, y, &l);
    if (!l.fn) RCC_xlookin(S, S->x->glob, y, &l);
    for (f = l.fn; f; f = f->next) {
        RCC_Decl *d = f->d;
        RCC_Field *p, *q;
        if (d->tm) { if (!nw->from || nw->from->np != d->tm->np) continue; d = RCC_xapplyargs(S, d, nw->targs, nw->ntargs); if (!d) continue; }
        for (p = d->ty->params ? d->ty->params->next : NULL, q = nw->ty->params->next; p && q && p->ty == q->ty; p = p->next, q = q->next) {}
        if (!p && !q && d->ty->variadic == nw->ty->variadic) return d;
    }
    return NULL;
}

/* The bytes in front of an array on the heap that hold its length; Apple also
   keeps the size of an element there. */
static int RCC_xcookie(RCC_State *S, RCC_Type *el) {
    RCC_Look l;
    RCC_Decl *d = RCC_xisclass(el) && RCC_xhasdtor(S, el) ? RCC_xdtorof(S, el) : NULL;
    int al, min = S->os == RCC_MACOS ? 16 : 8;
    if (!RCC_xisclass(el) || RCC_xclsof(el)->laid != 1) return 0;
    al = RCC_alignof(S, el);
    if (al < min) al = min;
    if (d && d->del) { /* only what it would have to call counts */
        RCC_Field *f;
        for (f = el->rec->fields; f && !RCC_xhasdtor(S, f->ty); f = f->next) {}
        if (!f) d = NULL;
    }
    if (d) return al;
    RCC_xlookin(S, RCC_xclsof(el)->sc, S->x->y_deletea, &l); /* also if operator delete[] wants the size */
    return l.fn && !l.fn->next && l.fn->d->ty->params->next && l.fn->d->ty->params->next->ty == S->t_size && !l.fn->d->ty->params->next->next ? al : 0;
}

static RCC_Node *RCC_xnew(RCC_State *S, int global) {
    uint32_t loc = S->tok.loc;
    RCC_Node *place = NULL, *cnt = NULL, *init = NULL, *args = NULL, *n, *p, *size, *call, *del = NULL, *value = NULL;
    RCC_Type *t, *el, *pt;
    RCC_Decl *d;
    RCC_Node *pwrap = NULL, **pl = &pwrap, *pargs = NULL;
    RCC_Decl *pdel = NULL;
    int hasinit = 0, isarr = 0, cookie = 0, slot, nslot = 0, al, maynull;
    int64_t atleast = 0;
    RCC_Tok *pos;
    RCC_next(S);
    if (S->tok.k == '(') { /* placement arguments, or a type in parentheses */
        int ty;
        pos = RCC_POS(S);
        RCC_next(S);
        ty = RCC_xistype(S);
        RCC_xseek(S, pos);
        if (ty) { /* new (T) or new (T(a), b) T: a type if nothing usable follows */
            RCC_Tok *e = pos + pos->len + 1;
            if (e->k == RCC_T_ID || e->k == RCC_T_SCOPE || (e->k >= RCC_T_KW && e->k != RCC_K___attribute__)) ty = 0;
        }
        if (!ty) { RCC_next(S); place = RCC_xarglist(S, ')'); }
    }
    if (S->tok.k == '(') { RCC_next(S); t = RCC_xtypeid(S); RCC_expect(S, ')'); }
    else t = RCC_xnewtypeid(S, &cnt);
    if (S->tok.k == '(') { RCC_next(S); args = RCC_xarglist(S, ')'); hasinit = 1; }
    else if (S->tok.k == '{') { RCC_XSINCE(S->tok.loc, 2011, "braces around an initial value"); init = RCC_xbraces(S); hasinit = 2; }
    if (t->xk == RCC_XK_AUTO || t->xk == RCC_XK_DECLAUTO || t->xk == RCC_XK_CTAD) {
        if (t->xk == RCC_XK_CTAD) t = RCC_xctad(S, t->td, init ? init->b : args, init != NULL, RCC_I_DIRECT, loc);
        else { if (!args && init) args = init->b, init = NULL, hasinit = 1; if (!args) RCC_error(S, loc, "'new auto' needs an initializer"); if (RCC_xisdep(args)) return RCC_xdepnode(S); t = RCC_xdecayty(S, RCC_xrval(S, args)->ty); }
    }
    if (t->dep || RCC_xanydep(args) || RCC_xanydep(place) || (init && RCC_xanydep(init)) || (cnt && RCC_xisdep(cnt))) { n = RCC_xdepnode(S); if (!t->dep) n->ty = RCC_xptr(S, t); return n; }
    if (cnt) isarr = 1;
    else if (t->kind == RCC_ARRAY) {
        isarr = 1;
        if (t->base->xk == RCC_XK_CTAD) RCC_error(S, loc, "an array of a class template without its arguments");
        if (t->len < 0) { /* new T[]{...} */
            if (!hasinit) RCC_error(S, loc, "the array size is missing");
            if (!init) RCC_XSINCE(loc, 2020, "an array with its values in parentheses");
            value = init ? RCC_xbraceinit(S, t, init, RCC_I_DIRECT, loc) : args ? RCC_xconstruct(S, t, args, RCC_I_DIRECT, loc) : NULL;
            t = RCC_xarray(S, t->base, value ? value->ty->len : 0, NULL);
        }
        cnt = RCC_num(S, S->t_size, t->len);
        t = t->base;
    }
    el = t;
    while (el->kind == RCC_ARRAY) el = el->base;
    if (RCC_xisclass(el) && !RCC_xcomplete(S, el)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, el));
    if (el->ref || el->kind == RCC_VOID || el->kind == RCC_FUNC) RCC_error(S, loc, "'new' cannot make a '%s'", RCC_xtystr(S, el));
    pt = RCC_xptr(S, t);
    al = RCC_xoveraligned(S, t);
    size = RCC_num(S, S->t_size, RCC_sizeof(S, t));
    slot = S->f ? RCC_newslot(S, 8, 8) : 0;
    if (isarr) {
        int neg = cnt->op == RCC_N_CONST && !RCC_isunsigned(S, cnt->ty) && cnt->u.i < 0;
        cnt = RCC_xconvert(S, cnt, S->t_size, RCC_I_DIRECT, "array size");
        if (neg) RCC_error(S, loc, "array size is negative");
        cookie = RCC_xcookie(S, el);
        nslot = S->f ? RCC_newslot(S, 8, 8) : 0;
        size = RCC_binary(S, '*', cnt->op == RCC_N_CONST ? RCC_num(S, S->t_size, cnt->u.i) : RCC_slotnode(S, S->t_size, nslot), size, loc);
        if (cookie) size = RCC_binary(S, '+', size, RCC_num(S, S->t_size, cookie), loc);
    }
    size->next = al ? RCC_num(S, RCC_xalignty(S), RCC_alignof(S, t)) : NULL;
    if (size->next) size->next->next = place; else size->next = place;
    d = RCC_xfindnew(S, isarr ? S->x->y_newa : S->x->y_new, el, global, size, &al, loc);
    if (d->sc->cls && RCC_xisclass(el)) RCC_xaccess(S, RCC_xclsof(el), d, NULL, loc);
    if (cookie && d->ty->params->next && d->ty->params->next->ty == S->t_voidp && !d->ty->params->next->next && d->sc == S->x->glob) { /* placement new[] has no cookie */
        cookie = 0;
        size = RCC_binary(S, '*', cnt->op == RCC_N_CONST ? RCC_num(S, S->t_size, cnt->u.i) : RCC_slotnode(S, S->t_size, nslot), RCC_num(S, S->t_size, RCC_sizeof(S, t)), loc);
        size->next = place;
    }
    if (place && !(d->sc == S->x->glob && d->ty->params->next && d->ty->params->next->ty == S->t_voidp)) { /* if the constructor throws */
        RCC_Decl *dd = RCC_xplacedelete(S, isarr ? S->x->y_deletea : S->x->y_delete, el, global, d);
        RCC_Field *pr = RCC_xparms(d)->next;
        RCC_Node *a, *next, **pa = &size->next, **pd = &pargs;
        if (al) { pr = pr->next; pa = &size->next->next; pargs = RCC_num(S, RCC_xalignty(S), RCC_alignof(S, t)); pd = &pargs->next; }
        if (dd) for (a = place; a; a = next) { /* the arguments are needed twice */
            RCC_Type *ty = pr ? pr->ty : NULL;
            RCC_Node *v, *u;
            int s;
            next = a->next;
            a->next = NULL;
            if (ty && ty->ref) a = RCC_xaddr(S, RCC_xconvert(S, a, ty, 0, "argument"), ty);
            else if (ty) a = RCC_xconvert(S, a, ty->uq, 0, "argument");
            else a = RCC_xrval(S, a);
            s = S->f ? RCC_newslot(S, RCC_sizeof(S, a->ty), RCC_alignof(S, a->ty)) : 0;
            v = RCC_node(S, RCC_N_XLET, NULL, a, NULL);
            v->u.i = s;
            *pl = v;
            pl = &v->b;
            u = RCC_slotnode(S, a->ty, s);
            *pa = ty && ty->ref ? RCC_xderef(S, u, ty->base, ty->ref) : u;
            pa = &(*pa)->next;
            u = RCC_slotnode(S, a->ty, s);
            *pd = ty && ty->ref ? RCC_xderef(S, u, ty->base, ty->ref) : u;
            pd = &(*pd)->next;
            if (pr) pr = pr->next;
        }
        pdel = dd;
    }
    call = RCC_node(S, RCC_N_CAST, S->t_charp, RCC_xcallfn(S, d, NULL, size, loc, 0), NULL);
    p = RCC_slotnode(S, pt, slot);
    /* the value */
    if (isarr) {
        RCC_Type *at = RCC_xarray(S, t, cnt->op == RCC_N_CONST ? cnt->u.i : 0, NULL);
        if (!value && args) { /* new T[n](a, b) */
            RCC_XSINCE(loc, 2020, "an array with its values in parentheses");
            if (cnt->op == RCC_N_CONST) value = RCC_xconstruct(S, at, args, RCC_I_DIRECT, loc);
            else { init = RCC_node(S, RCC_N_XBRACE, S->x->t_brace, NULL, args); hasinit = 2; }
        }
        if (!value && hasinit == 2 && cnt->op == RCC_N_CONST) value = RCC_xbraceinit(S, at, init, RCC_I_DIRECT, loc);
        else if (!value) {
            value = hasinit ? RCC_xvalueinit(S, t, loc) : RCC_xdefaultinit(S, t, loc);
            if (value && !(cnt->op == RCC_N_CONST && !cnt->u.i)) {
                value = RCC_node(S, RCC_N_XVEC, RCC_VOID_T(S), hasinit == 2 && (init->b || init->op != RCC_N_XBRACE) ? RCC_xbraceinit(S, RCC_xarray(S, t, -1, NULL), init, RCC_I_DIRECT, loc) : NULL, value);
                if (value->a) atleast = value->a->ty->len;
                value->c = cnt->op == RCC_N_CONST ? RCC_num(S, S->t_size, cnt->u.i) : RCC_slotnode(S, S->t_size, nslot);
            } else value = NULL;
        }
    } else if (hasinit == 2) value = RCC_xbraceinit(S, t, init, RCC_I_DIRECT | RCC_I_LIST, loc);
    else if (hasinit) value = RCC_xconstruct(S, t, args, RCC_I_DIRECT, loc);
    else value = RCC_xdefaultinit(S, t, loc);
    if (value && pdel) {
        RCC_Node *q = RCC_slotnode(S, S->t_charp, slot);
        int th = S->x->c.throws;
        if (cookie) q = RCC_xoffset(S, q, -cookie, S->t_charp);
        q = RCC_node(S, RCC_N_CAST, S->t_voidp, q, NULL);
        q->next = pargs;
        del = RCC_xcallfn(S, pdel, NULL, q, loc, 0);
        S->x->c.throws = th;
    }
    if (value && !place) {
        RCC_Decl *dd = RCC_xfinddelete(S, isarr ? S->x->y_deletea : S->x->y_delete, el, global, al, loc);
        RCC_Node *q = RCC_slotnode(S, S->t_charp, slot), *sz = RCC_num(S, S->t_size, RCC_sizeof(S, t));
        int th = S->x->c.throws;
        if (cookie) q = RCC_xoffset(S, q, -cookie, S->t_charp);
        if (isarr) { sz = RCC_binary(S, '*', cnt->op == RCC_N_CONST ? RCC_num(S, S->t_size, cnt->u.i) : RCC_slotnode(S, S->t_size, nslot), sz, loc); if (cookie) sz = RCC_binary(S, '+', sz, RCC_num(S, S->t_size, cookie), loc); }
        if (!RCC_xdestroying(S, dd)) del = RCC_xdelcall(S, dd, q, sz, RCC_alignof(S, t), loc);
        S->x->c.throws = th;
    }
    n = RCC_node(S, RCC_N_CAST, pt, p, NULL);
    if (value) {
        n = RCC_node(S, RCC_N_XNEW, pt, p, value);
        n->c = del;
    }
    maynull = RCC_xnothrowfn(S, d) && (value || cookie) && !(d->ty->params->next && d->ty->params->next->ty == S->t_voidp && d->sc == S->x->glob);
    if (cookie) { /* the number of elements goes in front */
        RCC_Node *lv = RCC_node(S, RCC_N_DEREF, S->t_size, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), -8, RCC_xptr(S, S->t_size)), NULL);
        RCC_Node *all = RCC_binary(S, '*', cnt->op == RCC_N_CONST ? RCC_num(S, S->t_size, cnt->u.i) : RCC_slotnode(S, S->t_size, nslot), RCC_num(S, S->t_size, RCC_sizeof(S, t) / (RCC_sizeof(S, el) + !RCC_sizeof(S, el))), loc);
        n = RCC_node(S, RCC_N_COMMA, pt, RCC_node(S, RCC_N_ASSIGN, S->t_size, lv, all), n);
        if (S->os == RCC_MACOS) {
            lv = RCC_node(S, RCC_N_DEREF, S->t_size, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), -16, RCC_xptr(S, S->t_size)), NULL);
            n = RCC_node(S, RCC_N_COMMA, pt, RCC_node(S, RCC_N_ASSIGN, S->t_size, lv, RCC_num(S, S->t_size, RCC_sizeof(S, el))), n);
        }
        if (!maynull) call = RCC_xoffset(S, call, cookie, S->t_charp);
        else n = RCC_node(S, RCC_N_COMMA, pt, RCC_node(S, RCC_N_ASSIGN, S->t_charp, RCC_slotnode(S, S->t_charp, slot), RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), cookie, S->t_charp)), n);
    }
    if (maynull) {
        RCC_Node *z = RCC_node(S, RCC_N_COND, pt, RCC_node(S, RCC_N_CAST, S->x->t_bool, p, NULL), n);
        z->c = RCC_num(S, pt, 0);
        n = z;
    }
    n = RCC_node(S, RCC_N_XLET, pt, RCC_node(S, RCC_N_CAST, pt, call, NULL), n);
    n->u.i = slot;
    if (isarr && cnt->op != RCC_N_CONST) {
        RCC_Node *big = RCC_binary(S, '>', RCC_slotnode(S, S->t_size, nslot), RCC_num(S, S->t_size, (INT64_MAX - cookie) / (RCC_sizeof(S, t) + !RCC_sizeof(S, t))), loc);
        if (atleast) big = RCC_binary(S, RCC_T_LOR, big, RCC_binary(S, '<', RCC_slotnode(S, S->t_size, nslot), RCC_num(S, S->t_size, atleast), loc), loc);
        big = RCC_node(S, RCC_N_COND, RCC_VOID_T(S), big, RCC_xcallfn(S, RCC_xruntime(S, "__cxa_throw_bad_array_new_length", "n"), NULL, NULL, loc, 0));
        big->c = RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL);
        n = RCC_node(S, RCC_N_XLET, pt, cnt, RCC_node(S, RCC_N_COMMA, pt, big, n));
        n->u.i = nslot;
    }
    if (pwrap) { RCC_Node *w; for (w = pwrap; w; w = w->b) w->ty = pt; *pl = n; n = pwrap; }
    n->loc = loc;
    return n;
}

static RCC_Node *RCC_xdelete(RCC_State *S, int global) {
    uint32_t loc = S->tok.loc;
    RCC_Node *p, *q, *n, *f;
    RCC_Type *t, *el;
    RCC_Decl *d, *dt = NULL;
    int arr = 0, slot, al;
    RCC_next(S);
    if (S->tok.k == '[' && RCC_LA(S, 1) == ']') { RCC_next(S); RCC_next(S); arr = 1; }
    p = RCC_xunary(S);
    if (RCC_xisdep(p)) { n = RCC_xdepnode(S); return n; }
    if (RCC_xisclass(p->ty)) p = RCC_xtoscalar(S, p, 1);
    p = RCC_xrval(S, p);
    if (!RCC_xisptr(p->ty)) RCC_error(S, loc, "cannot delete a '%s'", RCC_xtystr(S, p->ty));
    t = p->ty->base->uq;
    if (t->kind == RCC_ARRAY) arr = 1;
    el = t;
    while (el->kind == RCC_ARRAY) el = el->base;
    if (RCC_xisclass(el) && !RCC_xcomplete(S, el) && S->std >= 2026) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, el));
    slot = S->f ? RCC_newslot(S, 8, 8) : 0;
    q = RCC_slotnode(S, RCC_xptr(S, t), slot);
    al = t->kind != RCC_VOID && RCC_complete(t) && RCC_xoveraligned(S, t);
    d = RCC_xfinddelete(S, arr ? S->x->y_deletea : S->x->y_delete, el, global, al, loc);
    if (RCC_xisclass(el) && RCC_xclsof(el)->laid && RCC_xhasdtor(S, el)) dt = RCC_xdtorof(S, el);
    if (dt && dt->del) RCC_xdeleted(S, dt, loc);
    if (dt && dt->sc->cls) RCC_xaccess(S, dt->sc->cls, dt, el, loc);
    if (d->sc->cls && RCC_xisclass(el)) RCC_xaccess(S, RCC_xclsof(el), d, NULL, loc);
    if (dt && !RCC_xnothrowfn(S, dt)) S->x->c.throws = 1;
    if (arr) {
        int cookie = RCC_xcookie(S, el);
        RCC_Node *cnt = cookie ? RCC_node(S, RCC_N_DEREF, S->t_size, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), -8, RCC_xptr(S, S->t_size)), NULL) : NULL, *size;
        size = cookie ? RCC_binary(S, '+', RCC_binary(S, '*', cnt, RCC_num(S, S->t_size, RCC_sizeof(S, el)), loc), RCC_num(S, S->t_size, cookie), loc) : RCC_num(S, S->t_size, t->kind == RCC_VOID ? 1 : RCC_sizeof(S, t));
        if (!cookie && d->ty->params->next) { /* the size is not known */
            RCC_Look l;
            RCC_Fl *g;
            RCC_xlookin(S, d->sc->cls ? d->sc : S->x->glob, S->x->y_deletea, &l);
            for (g = l.fn; g; g = g->next) if (!g->d->ty->params->next) d = g->d;
        }
        f = RCC_xdelcall(S, d, cookie ? RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), -cookie, S->t_charp) : q, size, al ? RCC_alignof(S, t) : 0, loc);
        if (dt) {
            n = RCC_node(S, RCC_N_XDTOR, RCC_VOID_T(S), RCC_node(S, RCC_N_CAST, RCC_xptr(S, el), q, NULL), RCC_node(S, RCC_N_DEREF, S->t_size, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, slot), -8, RCC_xptr(S, S->t_size)), NULL));
            if (!RCC_xnothrowfn(S, dt)) n->c = f;
            f = RCC_node(S, RCC_N_COMMA, RCC_VOID_T(S), n, f);
        }
    } else if (dt && dt->virt) { /* the deleting destructor */
        RCC_Node *v = RCC_node(S, RCC_N_XVCALL, RCC_xptr(S, RCC_xabitype(S, dt)), q, NULL);
        v->u.d = dt;
        v->sub = (uint8_t)!global;
        f = RCC_node(S, RCC_N_CALL, RCC_VOID_T(S), v, RCC_slotnode(S, RCC_xptr(S, t), slot));
        if (global) { /* ::delete: the memory of the whole object, which the vtable knows */
            RCC_Type *pd = RCC_xptr(S, S->t_ptrdiff);
            int s2 = S->f ? RCC_newslot(S, 8, 8) : 0;
            v = RCC_node(S, RCC_N_DEREF, pd, RCC_node(S, RCC_N_CAST, RCC_xptr(S, pd), q, NULL), NULL);
            v = RCC_node(S, RCC_N_DEREF, S->t_ptrdiff, RCC_node(S, RCC_ADD, pd, v, RCC_num(S, S->t_ptrdiff, -16)), NULL);
            v = RCC_node(S, RCC_ADD, S->t_charp, RCC_slotnode(S, S->t_charp, slot), v);
            f = RCC_node(S, RCC_N_COMMA, RCC_VOID_T(S), f, RCC_xdelcall(S, d, RCC_slotnode(S, S->t_charp, s2), RCC_num(S, S->t_size, RCC_sizeof(S, t)), al ? RCC_alignof(S, t) : 0, loc));
            f = RCC_node(S, RCC_N_XLET, RCC_VOID_T(S), v, f);
            f->u.i = s2;
        }
    } else {
        f = RCC_xdelcall(S, d, q, RCC_num(S, S->t_size, t->kind == RCC_VOID ? 1 : RCC_sizeof(S, t)), al ? RCC_alignof(S, t) : 0, loc);
        if (dt && !RCC_xdestroying(S, d)) {
            n = RCC_node(S, RCC_N_XDTOR, RCC_VOID_T(S), q, NULL);
            if (!RCC_xnothrowfn(S, dt)) n->c = f;
            f = RCC_node(S, RCC_N_COMMA, RCC_VOID_T(S), n, f);
        }
    }
    if (S->f) S->f->hascall = 1;
    n = RCC_node(S, RCC_N_COND, RCC_VOID_T(S), RCC_node(S, RCC_N_CAST, S->x->t_bool, q, NULL), f);
    n->c = RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL);
    n = RCC_node(S, RCC_N_XLET, RCC_VOID_T(S), RCC_node(S, RCC_N_CAST, RCC_xptr(S, t), p, NULL), n);
    n->u.i = slot;
    n->loc = loc;
    return n;
}

/* ---- primary expressions ---- */

static RCC_Node *RCC_xnumber(RCC_State *S) {
    RCC_Tok t = S->tok;
    const char *s = t.u.s;
    int i, hex = t.len > 1 && s[0] == '0' && (s[1] | 32) == 'x', bin = t.len > 1 && s[0] == '0' && (s[1] | 32) == 'b', isf = 0;
    RCC_Node *n;
    /* where do the digits end? */
    for (i = hex || bin ? 2 : 0; i < t.len; i++) {
        int c = s[i] | 32;
        if ((s[i] >= '0' && s[i] <= '9') || (hex && c >= 'a' && c <= 'f')) continue;
        if (s[i] == '.') { isf = 1; continue; }
        if ((hex ? c == 'p' : c == 'e' && !bin) && i + 1 < t.len && ((s[i + 1] >= '0' && s[i + 1] <= '9') || s[i + 1] == '+' || s[i + 1] == '-')) { isf = 1; i++; continue; }
        break;
    }
    if (i < t.len) {
        int l = t.len - i, ok;
        char u[8] = {0};
        int j;
        for (j = 0; j < l && j < 7; j++) u[j] = (char)(s[i + j] | 32);
        ok = isf ? !strcmp(u, "f") || !strcmp(u, "l") : !strcmp(u, "u") || !strcmp(u, "l") || !strcmp(u, "ul") || !strcmp(u, "lu") || !strcmp(u, "ll") || !strcmp(u, "ull") || !strcmp(u, "llu") || !strcmp(u, "z") || !strcmp(u, "uz") || !strcmp(u, "zu");
        if (isf && (!strcmp(u, "f64") || !strcmp(u, "f32") || !strcmp(u, "f128") || !strcmp(u, "q") || !strcmp(u, "f32x") || !strcmp(u, "f64x"))) { S->tok.len = i; ok = 1; }
        if (!ok) return RCC_xudl(S, RCC_strn(S, s + i, (size_t)l), i, isf);
        if (strchr(u, 'z')) { RCC_XSINCE(S->tok.loc, 2023, "the suffix 'z'"); S->tok.len = i; n = RCC_number(S); n = RCC_num(S, u[0] == 'z' && !u[1] ? S->t_ptrdiff : S->t_size, n->u.i); S->tok.len = t.len; RCC_next(S); return n; }
    }
    n = RCC_number(S);
    if (n->op == RCC_N_CONST) n->sub = 7; /* a literal: 0 is a null pointer */
    RCC_next(S);
    return n;
}

static RCC_Node *RCC_xstring(RCC_State *S) {
    RCC_Type *t;
    int64_t len;
    RCC_Tok *p = RCC_POS(S);
    char *s;
    int kind = 0;
    RCC_Sym *suf = NULL;
    RCC_Node *n;
    for (; p->k == RCC_T_STR || p->fl & RCC_F_GLUE; p++) { /* look for a prefix or suffix on any part */
        if (p->k == RCC_T_STR) { int k = RCC_litprefix(p); if (k) kind = k; }
        else if (p->k == RCC_T_ID && p[-1].k == RCC_T_STR) suf = p->u.id;
        else break;
    }
    if (suf) { /* join the parts by hand */
        RCC_Tok *q = RCC_POS(S), v[32];
        int n1 = 0;
        for (; q < p; q++) if (q->k == RCC_T_STR && n1 < 31) v[n1++] = *q;
        v[n1] = *p;
        v[n1].k = ';';
        v[n1].fl = 0;
        RCC_xseek(S, v);
        s = RCC_strlit(S, &t, &len);
        RCC_xseek(S, p);
    } else s = RCC_strlit(S, &t, &len);
    if (kind == 'u') t = S->x->t_c16;
    if (kind == 'U') t = S->x->t_c32;
    if (kind == 'L') t = S->t_wchar;
    if (kind == '8' && S->std >= 2020) t = S->x->t_c8;
    n = RCC_strnode(S, s, t, len);
    n->ty = RCC_xarray(S, RCC_xqual(S, t, RCC_CONST), len, NULL);
    n->u.d->ty = n->ty;
    if (suf) {
        RCC_Node *l = RCC_num(S, S->t_size, len - 1);
        RCC_Id id;
        memset(&id, 0, sizeof id);
        id.y = RCC_intern(S, RCC_fmt(S, "operator\"\"%s", suf->name));
        id.loc = n->loc;
        if (!RCC_xlookup(S, id.y, &id.l)) RCC_error(S, n->loc, "unknown literal suffix '%s'", suf->name);
        { RCC_Fl *f; /* template<A a>: the string becomes an A */
          for (f = id.l.fn; f; f = f->next) if (f->d->tm && f->d->tm->np == 1 && f->d->tm->p[0].k == RCC_A_VAL && !f->d->ty->params && (RCC_xisclass(f->d->tm->p[0].ty) || f->d->tm->p[0].ty->xk == RCC_XK_CTAD)) {
              RCC_Targ *g = RCC_alloc(S, &S->perm, sizeof *g);
              RCC_Type *w = f->d->tm->p[0].ty;
              RCC_xpushfn(S);
              RCC_xevalfn(S);
              if (w->xk == RCC_XK_CTAD) w = RCC_xctad(S, w->td, n, 0, 0, n->loc);
              if (!RCC_xconstant(S, n, w, g)) RCC_error(S, n->loc, "template argument is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
              RCC_xdropfn(S);
              RCC_xpopfn(S);
              id.args = g;
              id.nargs = id.hasargs = 1;
              return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), NULL, n->loc);
          } }
        n->next = l;
        return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), n, n->loc);
    }
    return n;
}

/* A number with a user-defined suffix. */
static RCC_Node *RCC_xudl(RCC_State *S, const char *suf, int digits, int isf) {
    RCC_Id id;
    RCC_Node *a;
    RCC_Fl *f;
    RCC_Tok t = S->tok;
    memset(&id, 0, sizeof id);
    id.loc = t.loc;
    id.y = RCC_intern(S, RCC_fmt(S, "operator\"\"%s", suf));
    if (!RCC_xlookup(S, id.y, &id.l)) RCC_error(S, t.loc, "invalid number '%.*s'", t.len, t.u.s);
    for (f = id.l.fn; f; f = f->next) {
        RCC_Type *pt = !f->d->tm && f->d->ty->params ? f->d->ty->params->ty : NULL;
        if (pt && (isf ? pt->kind == RCC_LDOUBLE : pt->kind == RCC_ULLONG)) {
            S->tok.len = digits;
            a = RCC_number(S);
            if (isf) a = RCC_flt(S, pt, strtold(RCC_strn(S, t.u.s, (size_t)digits), NULL));
            else a = RCC_num(S, pt, a->u.i);
            RCC_next(S);
            return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), a, t.loc);
        }
    }
    for (f = id.l.fn; f; f = f->next)
        if (f->d->tm) { /* template<char...> */
            int i;
            RCC_Targ *v = RCC_alloc(S, &S->perm, (size_t)(digits + 1) * sizeof *v);
            for (i = 0; i < digits; i++) { v[i].k = RCC_A_VAL; v[i].ty = S->x->t_char; v[i].v = t.u.s[i]; }
            id.args = v;
            id.nargs = digits;
            id.hasargs = 1;
            RCC_next(S);
            return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), NULL, t.loc);
        }
    if (id.l.fn && !id.l.fn->d->tm) { /* the spelling as a string */
        char *s = RCC_strn(S, t.u.s, (size_t)digits);
        a = RCC_strnode(S, s, S->x->t_char, digits + 1);
        a->ty = RCC_xarray(S, RCC_xqual(S, S->x->t_char, RCC_CONST), digits + 1, NULL);
        RCC_next(S);
        return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), a, t.loc);
    }
    RCC_error(S, t.loc, "invalid number '%.*s'", t.len, t.u.s);
    return NULL;
}

/* Fold expressions: the current token is after '('. Returns NULL if it is none. */
static RCC_Tok *RCC_xfolddots(RCC_Tok *open) { /* the '...' if this is one */
    RCC_Tok *close = open + open->len, *q, *dots = NULL;
    for (q = open + 1; q < close; q++) {
        if (q->k == '(' || q->k == '[' || q->k == '{') { q += q->len; continue; }
        if (q->k == RCC_T_ELLIPSIS && q[-1].k != RCC_K_sizeof && !RCC_xispackidx(q)) { if (dots) return NULL; dots = q; }
        if (q->k == '<' && q[-1].k == RCC_T_ID) { RCC_Tok *e = RCC_xangle(q); if (e && e <= close) q = e - 1; }
    }
    return dots;
}

static RCC_Node *RCC_xfold(RCC_State *S, RCC_Tok *open) {
    RCC_Tok *p = open + 1, *close = open + open->len, *dots = RCC_xfolddots(open), *pat, *patend, *ini = NULL;
    RCC_Node *acc = NULL, *v;
    int left, n, i, op, old = S->x->c.pidx;
    if (!dots) return NULL;
    RCC_XSINCE(dots->loc, 2017, "a fold expression");
#define RCC_FOP(t) ((t)->k == '>' && (t)[1].k == '>' && (t)[1].fl & RCC_F_GLUE ? RCC_T_SHR : (t)->k)
    if (dots == p) { left = 1; op = RCC_FOP(p + 1); pat = p + (op == RCC_T_SHR ? 3 : 2); patend = close; } /* (... op pack) */
    else {
        int back = dots[-1].k == '>' && dots[-1].fl & RCC_F_GLUE ? 2 : 1;
        op = back == 2 ? RCC_T_SHR : dots[-1].k;
        if (dots + 1 == close) { left = 0; pat = p; patend = dots - back; } /* (pack op ...) */
        else {
            RCC_Tok *r = dots + 1 + back;
            if (RCC_xpackn(S, p, dots - back) >= 0 || (S->x->c.dep && !(RCC_xpackn(S, r, close) >= 0))) { left = 0; pat = p; patend = dots - back; ini = r; }
            else { left = 1; ini = p; pat = r; patend = close; }
        }
    }
#undef RCC_FOP
    n = RCC_xpackn(S, pat, patend);
    if (n < 0) { RCC_xseek(S, close); return RCC_xdepnode(S); }
    for (i = 0; i < n + (ini != NULL); i++) {
        int isini = ini && (left ? i == 0 : i == 0), k;
        k = left ? i - (ini != NULL) : n - 1 - (i - (ini != NULL));
        RCC_xseek(S, isini ? ini : pat);
        if (!isini) S->x->c.pidx = k;
        v = RCC_xcastexpr(S);
        S->x->c.pidx = old;
        if (!acc) acc = v;
        else if (left) acc = RCC_xanyop(S, op, acc, v, open->loc);
        else acc = RCC_xanyop(S, op, v, acc, open->loc);
    }
    RCC_xseek(S, close);
    if (!acc) {
        if (op == RCC_T_LAND || op == RCC_T_LOR) return RCC_num(S, S->x->t_bool, op == RCC_T_LAND);
        if (op == ',') return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL);
        RCC_error(S, open->loc, "fold over an empty pack");
    }
    return acc;
}

/* Where no code is made: an object of type t needs a destructor all the same. */
static void RCC_xunevaldtor(RCC_State *S, RCC_Type *t, uint32_t loc) {
    const RCC_Decl *d;
    if (!S->x->c.uneval) return;
    while (t->kind == RCC_ARRAY) t = t->base;
    if (!t->ref && RCC_xisclass(t) && (d = RCC_xdtorof(S, t)) != NULL) RCC_xusedtor(S, d, loc);
}

/* T(args) or T{args}; the current token is the bracket. */
static RCC_Node *RCC_xfuncast(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Node *a, *n;
    if (S->tok.k == '{') {
        a = RCC_xbraces(S);
        if (t->xk == RCC_XK_AUTO) { RCC_XSINCE(loc, 2023, "'auto{x}'"); if (!a->b || a->b->next) RCC_error(S, loc, "'auto' needs one value"); if (a->b->op == RCC_N_XOVL) a->b = RCC_xrval(S, a->b); if (RCC_xanydep(a)) return RCC_xdepnode(S); t = RCC_xdecayty(S, a->b->ty); }
        if (t->xk == RCC_XK_CTAD) { if (RCC_xanydep(a)) return RCC_xdepnode(S); t = RCC_xctad(S, t->td, a->b, 1, RCC_I_DIRECT, loc); }
        if (t->dep) { n = RCC_xdepnode(S); n->ty = t; return n; }
        n = RCC_xbraceinit(S, t, a, RCC_I_DIRECT | RCC_I_LIST, loc);
        RCC_xunevaldtor(S, t, loc);
        return RCC_xvc(n) || RCC_xisclass(t) || t->ref ? n : RCC_xprval(S, n, t->kind == RCC_ARRAY ? n->ty->uq : t->uq);
    }
    if (S->tok.k != '(') RCC_error(S, loc, "expected '(' after a type");
    RCC_next(S);
    a = RCC_xarglist(S, ')');
    if (t->xk == RCC_XK_CTAD) { if (RCC_xanydep(a)) return RCC_xdepnode(S); t = RCC_xctad(S, t->td, a, 0, RCC_I_DIRECT, loc); }
    if (t->xk == RCC_XK_AUTO) { RCC_XSINCE(loc, 2023, "'auto(x)'"); if (!a || a->next) RCC_error(S, loc, "'auto' needs one value"); if (a->op == RCC_N_XOVL) a = RCC_xrval(S, a); t = RCC_xdecayty(S, a->ty); }
    if (t->dep || RCC_xanydep(a)) { n = RCC_xdepnode(S); n->ty = t->dep ? t : t->ref ? S->x->t_dep : t; if (!t->dep) n->op = RCC_N_XDEP; return n; }
    if (a && !a->next && !(a->op == RCC_N_XBRACE && RCC_xisclass(t))) return RCC_xcast(S, a, t, loc);
    if (!a && t->kind == RCC_VOID) return RCC_node(S, RCC_N_CAST, t, RCC_num(S, RCC_INT_T(S), 0), NULL);
    if (t->kind == RCC_FUNC || (t->kind == RCC_ARRAY && !a)) RCC_error(S, loc, "cannot make a value of type '%s'", RCC_xtystr(S, t));
    if (!t->ref && RCC_xisclass(t) && RCC_xcomplete(S, t) && RCC_xclsof(t)->abstract) RCC_error(S, loc, "'%s' is an abstract class", RCC_xtystr(S, t));
    n = RCC_xconstruct(S, t, a, RCC_I_DIRECT, loc);
    RCC_xunevaldtor(S, t, loc);
    return n;
}

/* What follows a parsed name. */
static RCC_Node *RCC_xidexpr(RCC_State *S, RCC_Id *id) {
    RCC_Node *n;
    if (id->ty) return RCC_xfuncast(S, id->ty, id->loc);
    if (id->dep) {
        n = RCC_xdepnode(S);
        n->loc = id->loc;
        return n;
    }
    if (id->sp == RCC_SP_CONV && id->conv && !id->conv->dep && !id->qual && S->tok.k == '(' && S->x->c.thisty && !S->x->c.uneval && RCC_xisclass(S->x->c.thisty)) return RCC_xcallconv(S, RCC_xderef(S, RCC_xthis(S, id->loc), S->x->c.thisty, 1), id, id->loc);
    if (id->l.fn && !(id->l.d && !id->hasargs)) {
        RCC_Node *obj = NULL;
        n = RCC_xovlnode(S, id, obj);
        if (id->l.local && !id->l.fn->d->tm) RCC_OVL(n)->noadl = 1;
        return n;
    }
    if (id->l.d) {
        if (id->q && id->l.d->kind == RCC_D_FIELD && RCC_xisclass(id->q) && id->q->uq != id->l.d->sc->cls->ty && (n = RCC_xthisobj(S, RCC_xclsof(id->q), id->loc)) != NULL)
            return RCC_xfieldof(S, RCC_xbaselv(S, n, id->q, id->loc), id->l.d, id->loc);
        return RCC_xuse(S, id->l.d, id->loc);
    }
    return NULL;
}

static RCC_Node *RCC_xprimary(RCC_State *S) {
    RCC_Node *n;
    RCC_Id id;
    uint32_t loc = S->tok.loc;
    char b[80];
    int k = S->tok.k, v, gt;
    if (k == RCC_T_SCOPE && RCC_LA(S, 1) == RCC_T_ID && !strncmp(S->replay->u.id->name, "__builtin_", 10)) { RCC_next(S); k = RCC_T_ID; }
    switch (k) {
    case RCC_T_NUM: return RCC_xnumber(S);
    case RCC_T_CHR: {
        int64_t c = RCC_charconst(S, &S->tok, &v);
        n = RCC_num(S, v == 'L' ? S->t_wchar : v == 'u' ? S->x->t_c16 : v == 'U' ? S->x->t_c32 : v == '8' && S->std >= 2020 ? S->x->t_c8 : S->tok.len > 4 && S->tok.u.s[1] != '\\' && !v ? RCC_INT_T(S) : S->x->t_char, c);
        RCC_next(S);
        if (S->tok.k == RCC_T_ID && S->tok.fl & RCC_F_GLUE) {
            memset(&id, 0, sizeof id);
            id.loc = loc;
            id.y = RCC_intern(S, RCC_fmt(S, "operator\"\"%s", S->tok.u.id->name));
            RCC_next(S);
            if (!RCC_xlookup(S, id.y, &id.l)) RCC_error(S, loc, "unknown literal suffix");
            return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), n, loc);
        }
        return n;
    }
    case RCC_T_STR: return RCC_xstring(S);
    case RCC_K_true: case RCC_K_false: RCC_next(S); return RCC_num(S, S->x->t_bool, k == RCC_K_true);
    case RCC_K_nullptr: RCC_next(S); return RCC_num(S, S->x->t_null, 0);
    case RCC_K_this:
        RCC_next(S);
        if (!S->x->c.thisty) RCC_error(S, loc, "'this' outside of a member function");
        n = RCC_xthis(S, loc);
        return RCC_xvc(n) ? RCC_node(S, RCC_N_CAST, n->ty->uq, n, NULL) : n;
    case RCC_K___func__: case RCC_K___FUNCTION__: case RCC_K___PRETTY_FUNCTION__: RCC_next(S); return RCC_xfnlit(S, k == RCC_K___PRETTY_FUNCTION__);
    case '[': if (RCC_LA(S, 1) == ':') break; return RCC_xlambda(S);
    case '(': {
        RCC_Tok *open = RCC_POS(S);
        gt = S->x->c.nogt;
        if (RCC_LA(S, 1) == '{') return RCC_xstmtexpr(S);
        S->x->c.nogt = 0;
        n = RCC_xfold(S, open);
        if (!n) { RCC_next(S); n = RCC_xexpr(S); }
        S->x->c.nogt = (uint8_t)gt;
        RCC_expect(S, ')');
        n->paren = n->op == RCC_N_XTEMP ? n->paren : 1;
        return n;
    }
    case RCC_K_typename: {
        RCC_Type *t = RCC_xtypespec(S);
        return RCC_xfuncast(S, t, loc);
    }
    case RCC_K_static_cast: case RCC_K_dynamic_cast: case RCC_K_const_cast: case RCC_K_reinterpret_cast: {
        RCC_Type *t;
        RCC_next(S);
        RCC_expect(S, '<');
        gt = S->x->c.nogt;
        S->x->c.nogt = 1;
        t = RCC_xtypeid(S);
        RCC_expect(S, '>');
        S->x->c.nogt = 0;
        RCC_expect(S, '(');
        n = RCC_xexpr(S);
        RCC_expect(S, ')');
        S->x->c.nogt = (uint8_t)gt;
        if (RCC_xisdep(n) || t->dep) return RCC_xstaticcast(S, n, t, loc, 0);
        if (k == RCC_K_static_cast) return RCC_xstaticcast(S, n, t, loc, 0);
        if (k == RCC_K_dynamic_cast) return RCC_xdyncast(S, n, t, loc);
        if (k == RCC_K_const_cast) return RCC_xconstcast(S, n, t, loc);
        return RCC_xreinterpret(S, n, t, loc);
    }
    case RCC_K_typeid: return RCC_xtypeidexpr(S);
    case RCC_K_requires: return RCC_xrequires(S);
    case RCC_K__Generic: break;
    }
    if (k == RCC_T_ID && S->tok.u.id->name[0] == '_' && S->tok.u.id->name[1] == '_') { /* builtins */
        RCC_Sym *y = S->tok.u.id;
        int known = 0;
        if (!y->decl && RCC_LA(S, 1) == '(') {
            n = RCC_xtrait(S, y, loc, &known);
            if (known) return n;
        }
        if (RCC_LA(S, 1) == '(' && (v = RCC_find_builtin(y)) != 0 && v != RCC_B_atomic /* one that is declared, see RCC_xtrait */) { RCC_next(S); return RCC_xbuiltin(S, v, loc); }
        if (!strncmp(y->name, "__builtin_", 10) && RCC_LA(S, 1) == '(') { /* the library function behind it */
            RCC_Decl *d = RCC_xcplxfn(S, y->name + 10);
            if (!d) d = RCC_xlibdecl(S, y->name + 10);
            RCC_Fl *f;
            if (!d) RCC_error(S, loc, "unknown builtin '%s'", y->name);
            RCC_next(S);
            memset(&id, 0, sizeof id);
            id.y = y;
            id.loc = loc;
            id.qual = 1;
            f = RCC_alloc(S, &S->tmp, sizeof *f);
            f->d = d;
            id.l.fn = f;
            return RCC_xovlnode(S, &id, NULL);
        }
    }
    if (k == RCC_T_ID || k == RCC_T_SCOPE || k == RCC_K_operator || k == RCC_K_decltype || k == '~' || k == '[' || k == RCC_K_template) {
        if (RCC_xid(S, &id, 0, NULL, NULL)) {
            n = RCC_xidexpr(S, &id);
            if (n) return n;
            if (S->tok.k == '(' && !id.qual) return RCC_xovlnode(S, &id, NULL); /* maybe found through its arguments */
            if (S->tok.k == '<' && !id.qual && RCC_xangle(RCC_POS(S)) && RCC_xangle(RCC_POS(S))->k == '(') {
                RCC_xtargs(S, NULL, &id.args, &id.nargs);
                id.hasargs = 1;
                return RCC_xovlnode(S, &id, NULL);
            }
            if (id.q) RCC_error(S, loc, "'%s' has no member '%s'", RCC_xtystr(S, id.q), id.y->name);
            RCC_error(S, loc, "'%s' is not declared", id.y->name);
        }
    }
    if ((k >= RCC_K_void && k <= RCC_K_unsigned) || k == RCC_K_bool || k == RCC_K__Bool || k == RCC_K_wchar_t || k == RCC_K_char16_t || k == RCC_K_char32_t || k == RCC_K_char8_t || k == RCC_K_auto || k == RCC_K___float128) {
        RCC_Type *t = RCC_xtypespec(S);
        if (k == RCC_K_auto) RCC_XSINCE(loc, 2023, "'auto' as a cast");
        return RCC_xfuncast(S, t, loc);
    }
    RCC_error(S, loc, "expected an expression before %s", RCC_tokname(S, b));
    return NULL;
}

/* n.name; the current token is after the '.' */
/* n.operator T(); the current token is the '('. */
static RCC_Node *RCC_xcallconv(RCC_State *S, RCC_Node *n, const RCC_Id *id, uint32_t loc) {
    RCC_Decl *v[64];
    int i, m = RCC_xconvfns(S, RCC_xclsof(n->ty), v, 0, 64);
    for (i = 0; i < m; i++) {
        RCC_Decl *d = v[i];
        if (d->tm) d = RCC_xdeduce(S, d, NULL, 0, NULL, 0, n, id->conv, 1);
        if (d && d->ty->base->uq == id->conv->uq) { RCC_expect(S, '('); RCC_expect(S, ')'); return RCC_xcallfn(S, d, n, NULL, loc, !id->qual); }
    }
    RCC_error(S, loc, "no conversion function to '%s'", RCC_xtystr(S, id->conv));
    return NULL;
}

static RCC_Node *RCC_xmemberexpr(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Id id;
    RCC_Type *t = n->ty;
    if (RCC_xisdep(n) || (S->x->c.dep && RCC_xisclass(t) && !RCC_xcomplete(S, t))) { /* also in a template in a class that is not finished */
        RCC_Look l;
        int known = S->tok.k == RCC_T_ID && RCC_LA(S, 1) == '<' && RCC_xisclass(t) && RCC_xlookin(S, RCC_xclsof(t)->sc, S->tok.u.id, &l) && l.fn && l.fn->d->tm;
        if (!RCC_xid(S, &id, RCC_ID_MEMBER | RCC_ID_NOTYPE | (known ? RCC_ID_TMPL : 0), NULL, S->x->t_dep)) RCC_error(S, loc, "expected a member name");
        n = RCC_xdepnode(S);
        n->paren = 0;
        return n;
    }
    if (!RCC_xisclass(t)) { /* p->~T() for scalars */
        RCC_Tok *p = RCC_POS(S);
        while (p->k != '~' && (p->k == RCC_T_ID || p->k == RCC_T_SCOPE || p->k == '<')) { if (p->k == '<') p = RCC_xangle(p); else p++; }
        if (p->k == '~') {
            RCC_xseek(S, p + 1);
            if (S->tok.k == RCC_T_ID && RCC_xispackidx(RCC_POS(S) + 1)) RCC_xtypeid(S);
            else if (S->tok.k >= RCC_T_KW && S->tok.k != RCC_K_decltype) RCC_next(S);
            else if (S->tok.k == RCC_K_decltype) RCC_xdecltypespec(S);
            else { RCC_next(S); if (S->tok.k == '<' && RCC_xangle(RCC_POS(S))) RCC_xseek(S, RCC_xangle(RCC_POS(S))); }
            RCC_expect(S, '(');
            RCC_expect(S, ')');
            return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), n, NULL);
        }
        RCC_error(S, loc, "member of something that is not a class: '%s'", RCC_xtystr(S, t));
    }
    if (!RCC_xcomplete(S, t) && !(S->x->c.thisty && t->uq == S->x->c.thisty->uq)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
    if (!RCC_xid(S, &id, RCC_ID_MEMBER | RCC_ID_NOTYPE, RCC_xclsof(t)->sc, NULL)) RCC_error(S, loc, "expected a member name");
    if (id.splice && id.ty) { RCC_Node *b = RCC_xbasespl(S, n, id.splice, loc); if (b) return b; }
    if (id.sp == RCC_SP_DTOR) {
        RCC_Decl *d = RCC_xdtorof(S, id.q ? id.q : t);
        if (d && d->sc->cls) RCC_xaccess(S, d->sc->cls, d, t, loc);
        if (d && d->del) RCC_xdeleted(S, d, loc);
        RCC_expect(S, '(');
        RCC_expect(S, ')');
        if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
        if (!d || !RCC_xhasdtor(S, t)) return RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_xaddr(S, n, NULL), NULL);
        if (d->virt && !id.qual) return RCC_xcallfn(S, d, n, NULL, loc, 1);
        if (!RCC_xnothrowfn(S, d)) S->x->c.throws = 1;
        n = RCC_node(S, RCC_N_XDTOR, RCC_VOID_T(S), RCC_xaddr(S, RCC_xbaselv(S, n, id.q && !id.q->dep ? id.q : t, loc), NULL), NULL);
        n->u.d = d;
        return n;
    }
    if (id.sp == RCC_SP_CONV) return RCC_xcallconv(S, n, &id, loc);
    if (id.dep) return RCC_xdepnode(S);
    if (id.l.fn && !(id.l.d && !id.hasargs)) return RCC_xovlnode(S, &id, n);
    if (id.l.d) {
        RCC_Decl *d = id.l.d;
        if (id.l.in) RCC_xaccess(S, id.l.in, d, t, loc);
        if (d->kind == RCC_D_FIELD) {
            if (id.q && RCC_xisclass(id.q) && RCC_xbase(S, t, id.q, NULL) == 1) n = RCC_xbaselv(S, n, id.q, loc);
            return RCC_xfieldof(S, n, d, loc);
        }
        if (d->kind == RCC_D_VAR || d->kind == RCC_D_ENUM) {
            RCC_Node *v = RCC_xuse(S, d, loc);
            return RCC_xsimple(n) ? v : RCC_node(S, RCC_N_COMMA, v->ty, n, v);
        }
    }
    RCC_error(S, loc, "'%s' has no member '%s'", RCC_xtystr(S, t), id.y->name);
    return NULL;
}

static RCC_Node *RCC_xarrow(RCC_State *S, RCC_Node *n, uint32_t loc) {
    int k = 0;
    while (RCC_xisclass(n->ty) && !RCC_xisdep(n)) {
        n = RCC_xuserop(S, S->x->y_arrow, n, NULL, 1, loc);
        if (!n || ++k > 100) RCC_error(S, loc, "'->' needs a pointer");
    }
    if (RCC_xisdep(n)) return n;
    n = RCC_xrval(S, n);
    if (!RCC_xisptr(n->ty)) RCC_error(S, loc, "'->' needs a pointer, not '%s'", RCC_xtystr(S, n->ty));
    return RCC_xderef(S, n, n->ty->base, 1);
}

static RCC_Node *RCC_xincdec(RCC_State *S, RCC_Node *n, int k, int post, uint32_t loc) {
    RCC_Node *r;
    if (n->ty->kind == RCC_BOOL) RCC_xuntil(S, loc, 2014, 0, "'++' on a bool");
    if (RCC_xisdep(n)) return RCC_xdepnode(S);
    if (RCC_xoverloadable(n->ty)) {
        r = RCC_xuserop(S, RCC_xopname(S, k), n, post ? RCC_num(S, RCC_INT_T(S), 0) : NULL, 0, loc);
        if (r) return r;
        if (RCC_xisclass(n->ty)) RCC_xbadops(S, k, n, NULL, loc);
    }
    return RCC_xopassign(S, k == RCC_T_INC ? '+' : '-', n, RCC_num(S, RCC_INT_T(S), 1), post, loc);
}

static RCC_Node *RCC_xderefop(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Node *r;
    if (RCC_xisdep(n)) return RCC_xdepnode(S);
    if (RCC_xoverloadable(n->ty)) {
        r = RCC_xuserop(S, S->x->y_deref, n, NULL, 0, loc);
        if (r) return r;
        n = RCC_xtoscalar(S, n, 1);
    }
    n = RCC_xrval(S, n);
    if (!RCC_xisptr(n->ty) || n->ty->base->kind == RCC_VOID) RCC_error(S, loc, "cannot dereference a '%s'", RCC_xtystr(S, n->ty));
    r = RCC_xderef(S, n, n->ty->base, 1);
    if (r->loc != loc && r->op == RCC_N_DEREF) r->loc = loc;
    return r;
}

static RCC_Node *RCC_xsubscript(RCC_State *S, RCC_Node *n, RCC_Node *i, uint32_t loc) {
    if (RCC_xisdep(n) || RCC_xisdep(i)) return RCC_xdepnode(S);
    if (RCC_xisclass(n->ty)) {
        RCC_Look l;
        RCC_xlookin(S, RCC_xclsof(n->ty)->sc, S->x->y_index, &l);
        if (l.fn) return RCC_xuserop(S, S->x->y_index, n, i, 1, loc);
        n = RCC_xtoscalar(S, n, 1);
    }
    if (i->op == RCC_N_XBRACE) RCC_error(S, loc, "invalid subscript");
    i = RCC_xoffs(S, RCC_xtoscalar(S, i, 0));
    if (RCC_xisvec(n->ty)) { /* an element, by way of the address of the first */
        int vc = RCC_xvc(n);
        RCC_Type *p = RCC_xptr(S, RCC_xqual(S, n->ty->base, RCC_xcv(n->ty)));
        n = RCC_xbuiltinop(S, '+', RCC_xaddr(S, vc ? n : RCC_xtemp(S, n), p), i, loc);
        return vc ? RCC_xderef(S, n, p->base, vc) : RCC_xprval(S, RCC_xderef(S, n, p->base, 1), p->base->uq);
    }
    if (RCC_xisint(n->ty) && !RCC_xpure(n)) { /* i[p]: still from left to right */
        RCC_Node *v = RCC_node(S, RCC_N_XLET, NULL, RCC_xrval(S, n), NULL);
        v->u.i = S->f ? RCC_newslot(S, 8, 8) : 0;
        v->b = RCC_xderefop(S, RCC_xbuiltinop(S, '+', RCC_slotnode(S, v->a->ty, (int)v->u.i), i, loc), loc);
        v->ty = v->b->ty;
        return v;
    }
    if (i->ty->kind == RCC_ARRAY && RCC_xisint(n->ty)) { RCC_Node *k = n; n = i; i = k; }
    if (n->ty->kind == RCC_ARRAY && RCC_xvc(n) != 1) {
        n = RCC_xbuiltinop(S, '+', n, i, loc);
        return RCC_xderef(S, n, n->ty->base, 2);
    }
    return RCC_xderefop(S, RCC_xbuiltinop(S, '+', n, i, loc), loc);
}

static RCC_Node *RCC_xpostfix(RCC_State *S, RCC_Node *n) {
    for (;;) {
        uint32_t loc = S->tok.loc;
        int gt = S->x->c.nogt;
        switch (S->tok.k) {
        case '[': {
            RCC_Node *i;
            if (RCC_LA(S, 1) == '[') return n; /* an attribute */
            RCC_next(S);
            if (S->std >= 2023) {
                i = RCC_xarglist(S, ']');
                if (RCC_xisdep(n) || RCC_xanydep(i)) { n = RCC_xdepnode(S); break; }
                if (!i || i->next) {
                    if (!RCC_xisclass(n->ty) || (n = RCC_xcallmem(S, n, S->x->y_index, i, loc)) == NULL) RCC_error(S, loc, "a subscript needs one value");
                    break;
                }
                n = RCC_xsubscript(S, n, i, loc);
                break;
            }
            S->x->c.nogt = 0;
            i = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xexpr(S);
            S->x->c.nogt = (uint8_t)gt;
            RCC_expect(S, ']');
            n = RCC_xsubscript(S, n, i, loc);
            break;
        }
        case '(': {
            RCC_Node *a;
            uint32_t at = S->tok.loc;
            RCC_next(S);
            a = RCC_xarglist(S, ')');
            S->x->ploc = at;
            n = RCC_xcall(S, n, a, loc);
            S->x->ploc = 0;
            break;
        }
        case '.': RCC_next(S); n = RCC_xmemberexpr(S, n, loc); break;
        case RCC_T_ARROW: RCC_next(S); n = RCC_xmemberexpr(S, RCC_xarrow(S, n, loc), loc); break;
        case RCC_T_INC: case RCC_T_DEC: n = RCC_xincdec(S, n, S->tok.k, 1, loc); RCC_next(S); break;
        default: return n;
        }
    }
}

static RCC_Node *RCC_xaddrofop(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Node *r;
    if (RCC_xisdep(n)) return RCC_xdepnode(S);
    if (n->op == RCC_N_XOVL) {
        if (RCC_OVL(n)->l.cls && RCC_OVL(n)->qual) n->sub = 1; /* &X::f: maybe a member pointer */
        n->paren = 2;
        return n;
    }
    if (RCC_xoverloadable(n->ty)) {
        r = RCC_xuserop(S, RCC_xopname(S, '&'), n, NULL, 0, loc);
        if (r) return r;
    }
    if (RCC_xvc(n) != 1) RCC_error(S, loc, "cannot take the address of a temporary");
    if (n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0) RCC_error(S, loc, "cannot take the address of a bit-field");
    n = RCC_xaddr(S, n, NULL);
    return RCC_xvc(n) ? RCC_node(S, RCC_N_CAST, n->ty->uq, n, NULL) : n;
}

static int64_t RCC_xsizeofty(RCC_State *S, RCC_Type *t, uint32_t loc) {
    t = RCC_xnoref(t);
    if (t->kind == RCC_VOID || t->kind == RCC_FUNC) { if (S->x->soft) RCC_error(S, loc, "'%s' has no size", RCC_xtystr(S, t)); return 1; }
    if (!RCC_xcompletety(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
    return RCC_sizeof(S, t);
}

static RCC_Node *RCC_xunary(RCC_State *S) {
    RCC_Node *n, *a;
    RCC_Type *t;
    uint32_t loc = S->tok.loc;
    int k = S->tok.k, old;
    switch (k) {
    case RCC_T_INC: case RCC_T_DEC:
        RCC_next(S);
        return RCC_xincdec(S, RCC_xcastexpr(S), k, 0, loc);
    case '&': {
        RCC_Tok *p;
        RCC_Id id;
        RCC_next(S);
        p = RCC_POS(S);
        if ((S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE || S->tok.k == RCC_K_decltype || (S->tok.k == '[' && RCC_LA(S, 1) == ':')) && RCC_xid(S, &id, 0, NULL, NULL)) { /* &X::m */
            if (id.qual && !id.ty && !id.dep && id.l.d && id.l.d->kind == RCC_D_FIELD) {
                RCC_Decl *d = id.l.d;
                if (d->fld->ty->ref) RCC_error(S, loc, "pointer to a reference member");
                RCC_xcomplete(S, d->sc->cls->ty);
                n = RCC_num(S, RCC_xmemptr(S, d->sc->cls->ty, d->fld->ty), d->fld->off);
                while (d->alt) { d = d->alt; n->u.i += d->fld->off; }
                if (d != id.l.d) n->ty = RCC_xmemptr(S, d->sc->cls->ty, id.l.d->fld->ty);
                n->loc = loc;
                return n;
            }
            RCC_xseek(S, p);
        }
        S->x->amp = RCC_POS(S);
        return RCC_xaddrofop(S, RCC_xcastexpr(S), loc);
    }
    case RCC_T_ID:
        if (S->tok.u.id != S->x->y_real && S->tok.u.id != S->x->y_imag) break;
        { int im = S->tok.u.id == S->x->y_imag; RCC_next(S); return RCC_xcplxpart(S, RCC_xcastexpr(S), im, loc); }
    case RCC_T_LAND: /* GNU: the address of a label */
        RCC_next(S);
        if (S->tok.k != RCC_T_ID || !S->f) RCC_error(S, loc, "expected a label after '&&'");
        if (S->x->fn.inceval) { /* only the function itself knows: not a constant */
            RCC_next(S);
            return RCC_node(S, RCC_N_DEREF, S->t_voidp, RCC_num(S, RCC_xptr(S, S->t_voidp), 0), NULL);
        }
        n = RCC_node(S, RCC_N_LABEL, S->t_voidp, NULL, NULL);
        n->u.i = RCC_labeladdr(S, S->tok.u.id);
        RCC_next(S);
        return n;
    case '^': if (RCC_LA(S, 1) != '^') break; return RCC_xreflect(S);
    case '*': RCC_next(S); return RCC_xderefop(S, RCC_xcastexpr(S), loc);
    case '+': case '-': case '~': case '!':
        RCC_next(S);
        n = RCC_xcastexpr(S);
        if (RCC_xisdep(n)) return RCC_xdepnode(S);
        if (RCC_xoverloadable(n->ty)) {
            a = RCC_xuserop(S, RCC_xopname(S, k), n, NULL, 0, loc);
            if (a) return a;
            if (k != '!') n = RCC_xtoscalar(S, n, 0);
        }
        if (RCC_xisvec(n->ty)) return k == '+' ? RCC_xprval(S, n, n->ty->uq) : RCC_xvecop(S, k, n, NULL, loc);
        if (k == '!') {
            n = RCC_xconstvar(S, RCC_xbool(S, n));
            if (n->op == RCC_N_CONST) return RCC_num(S, S->x->t_bool, !n->u.i);
            return RCC_node(S, RCC_N_LNOT, S->x->t_bool, n, NULL);
        }
        n = RCC_xoperand(S, n);
        if (k == '+' && RCC_xisptr(n->ty)) return RCC_xprval(S, n, n->ty->uq);
        if (!RCC_xisarith(n->ty) || (k == '~' && !RCC_isint(n->ty))) RCC_xbadops(S, k, n, NULL, loc);
        t = n->ty->uq;
        if (n->op == RCC_N_CONST) return RCC_num(S, t, RCC_wrap(S, t, k == '-' ? (int64_t)(0 - (uint64_t)n->u.i) : k == '~' ? ~n->u.i : n->u.i));
        if (k == '+') return n->op == RCC_N_FCONST ? n : RCC_node(S, RCC_N_CAST, t, n, NULL);
        if (n->op == RCC_N_FCONST) return RCC_flt(S, t, -*n->u.f);
        return RCC_node(S, k == '~' ? RCC_NOT : RCC_isflo(t) ? RCC_FNEG : RCC_NEG, t, n, NULL);
    case RCC_K___extension__: RCC_next(S); return RCC_xcastexpr(S);
    case RCC_K_sizeof: case RCC_K__Alignof:
        RCC_next(S);
        if (k == RCC_K_sizeof && S->tok.k == RCC_T_ELLIPSIS) {
            RCC_Decl *d;
            RCC_next(S);
            RCC_expect(S, '(');
            d = S->tok.k == RCC_T_ID ? RCC_xlocal(S, S->tok.u.id) : NULL;
            if (!d) RCC_error(S, loc, "sizeof... needs a parameter pack");
            RCC_next(S);
            RCC_expect(S, ')');
            if (d->kind != RCC_D_PACK) return RCC_xdepnode(S);
            return RCC_num(S, S->t_size, d->nelem);
        }
        old = S->x->c.uneval;
        S->x->c.uneval = 1;
        t = NULL;
        if (S->tok.k == '(') {
            RCC_Tok *p = RCC_POS(S);
            RCC_next(S);
            if (RCC_xistype(S) && RCC_xtrytype(S, ')', &t)) RCC_next(S);
            else { t = NULL; RCC_xseek(S, p); }
        }
        if (!t) {
            int th = S->x->c.throws;
            const RCC_Tok *st = RCC_POS(S);
            n = RCC_xunary(S);
            S->x->c.throws = th;
            if (RCC_xisdep(n)) { S->x->c.uneval = (uint8_t)old; return RCC_xdepnode(S); }
            if (n->op == RCC_N_MEMBER && n->u.fld->bitw >= 0 && k == RCC_K_sizeof) RCC_error(S, loc, "sizeof a bit-field");
            if (n->op == RCC_N_XOVL) {
                const RCC_Tok *q = st;
                while (q->k == '(') q++;
                if (q->k != '&') RCC_error(S, loc, "sizeof a function");
                n = RCC_xrval(S, n);
            }
            if (k == RCC_K__Alignof && n->op == RCC_N_VAR && n->u.d->align) { S->x->c.uneval = (uint8_t)old; return RCC_num(S, S->t_size, n->u.d->align); }
            t = n->ty;
        }
        S->x->c.uneval = (uint8_t)old;
        if (t->dep) return RCC_xdepnode(S);
        if (k == RCC_K__Alignof) { t = RCC_xnoref(t); while (t->kind == RCC_ARRAY) t = t->base; RCC_xsizeofty(S, t, loc); return RCC_num(S, S->t_size, RCC_alignof(S, t)); }
        return RCC_num(S, S->t_size, RCC_xsizeofty(S, t, loc));
    case RCC_K_noexcept: {
        int th = S->x->c.throws, r;
        old = S->x->c.uneval;
        RCC_next(S);
        RCC_expect(S, '(');
        S->x->c.throws = 0;
        S->x->c.uneval = 1;
        n = RCC_xexpr(S);
        RCC_xdies(S, n);
        RCC_expect(S, ')');
        r = !S->x->c.throws;
        S->x->c.throws = th;
        S->x->c.uneval = (uint8_t)old;
        if (RCC_xisdep(n)) return RCC_xdepnode(S);
        return RCC_num(S, S->x->t_bool, r);
    }
    case RCC_K_co_await: return RCC_xcoexpr(S);
    case RCC_K_new: return RCC_xnew(S, 0);
    case RCC_K_delete: return RCC_xdelete(S, 0);
    case RCC_T_SCOPE:
        if (RCC_LA(S, 1) == RCC_K_new) { RCC_next(S); return RCC_xnew(S, 1); }
        if (RCC_LA(S, 1) == RCC_K_delete) { RCC_next(S); return RCC_xdelete(S, 1); }
        break;
    case RCC_K_throw:
        RCC_next(S);
        n = NULL;
        if (S->tok.k != ';' && S->tok.k != ')' && S->tok.k != ':' && S->tok.k != ',') n = RCC_xassign(S);
        return RCC_xthrow(S, n, loc);
    }
    return RCC_xpostfix(S, RCC_xprimary(S));
}

/* Tries to parse a type that is followed by token end. */
static int RCC_xtrytype(RCC_State *S, int end, RCC_Type **t) {
    RCC_Soft s;
    RCC_Type *volatile r = NULL;
    RCC_Tok *p = RCC_POS(S);
    if (RCC_TRY(S, s)) { r = RCC_xtypeid(S); if (S->tok.k != end && !(end == '>' && S->tok.k == '>')) r = NULL; RCC_xsoftout(S, &s, 0); }
    else { RCC_xsoftout(S, &s, 1); r = NULL; }
    if (!r) { RCC_xseek(S, p); return 0; }
    *t = r;
    return 1;
}

static RCC_Node *RCC_xcastexpr(RCC_State *S) {
    if (S->tok.k == '(' && !(S->x->c.npack && RCC_xfolddots(RCC_POS(S)))) {
        RCC_Tok *p = RCC_POS(S), *after = p + p->len + 1;
        RCC_Type *t;
        uint32_t loc = S->tok.loc;
        RCC_next(S);
        if (RCC_xistype(S)) {
            int k = after->k, gt = S->x->c.nogt, ok;
            S->x->c.nogt = 0;
            ok = RCC_xtrytype(S, ')', &t);
            S->x->c.nogt = (uint8_t)gt;
            if (ok && !(t->kind == RCC_FUNC)) {
                /* "(T)" followed by an operand; "(T) - x" is a cast since T is a type */
                if (k == '{' ) { RCC_next(S); return RCC_xpostfix(S, RCC_xfuncast(S, t, loc)); }
                if (k != ')' && k != ',' && k != ';' && k != '.' && k != RCC_T_ELLIPSIS && k != '}' && k != ']') {
                    RCC_Node *n;
                    RCC_next(S);
                    n = RCC_xcastexpr(S);
                    if (t->xk == RCC_XK_CTAD) t = RCC_xctad(S, t->td, n, 0, RCC_I_DIRECT, loc);
                    n = RCC_xcast(S, n, t, loc);
                    n->loc = loc;
                    return n;
                }
            }
        }
        RCC_xseek(S, p);
    }
    return RCC_xunary(S);
}

/* obj.*p and p->*q */
static RCC_Node *RCC_xptrmem(RCC_State *S, RCC_Node *a, RCC_Node *b, int arrow, uint32_t loc) {
    RCC_Type *t = b->ty, *m, *ct;
    RCC_Node *n, *o;
    int vc;
    if (RCC_xisdep(a) || RCC_xisdep(b)) return RCC_xdepnode(S);
    if (arrow) {
        if (RCC_xoverloadable(a->ty)) { n = RCC_xuserop(S, RCC_xopname(S, RCC_T_ARROWSTAR), a, b, 0, loc); if (n) return n; a = RCC_xtoscalar(S, a, 1); }
        a = RCC_xrval(S, a);
        if (!RCC_xisptr(a->ty)) RCC_error(S, loc, "'->*' needs a pointer");
        a = RCC_xderef(S, a, a->ty->base, 1);
    }
    b = RCC_xrval(S, RCC_xisclass(b->ty) ? RCC_xtoscalar(S, b, 0) : b);
    t = b->ty;
    if (t->xk != RCC_XK_MEMPTR || !RCC_xisclass(a->ty)) RCC_error(S, loc, "invalid operands of a pointer to member");
    vc = RCC_xvc(a);
    ct = RCC_xqualto(S, t->cls, RCC_xcv(a->ty));
    if (RCC_xcomplete(S, a->ty)) RCC_xaccbase(S, a->ty, t->cls, loc);
    a = RCC_xbaselv(S, a, ct, loc);
    if (!RCC_xvc(a)) a = RCC_xtemp(S, a);
    m = t->base;
    o = RCC_xaddr(S, a, NULL);
    if (m->kind == RCC_FUNC) {
        int q = RCC_xcv(ct) & ~m->fq & 3;
        if (q) RCC_error(S, loc, "calling this member function would drop qualifiers");
        if (m->fq & 4 ? vc != 1 && !((m->fq & 3) == RCC_CONST && S->std >= 2020) : m->fq & 8 && vc == 1) RCC_error(S, loc, "this member function cannot be called on an %s", vc == 1 ? "lvalue" : "rvalue");
        n = RCC_node(S, RCC_N_XMCALL, m, RCC_node(S, RCC_N_CAST, S->t_charp, o, NULL), RCC_node(S, RCC_N_CAST, S->t_charp, RCC_xaddr(S, RCC_xvc(b) ? b : RCC_xtemp(S, b), S->t_charp), NULL));
        n->u.i = S->f ? RCC_newslot(S, 8, 8) : 0;
        n->loc = loc;
        return n;
    }
    m = RCC_xqual(S, m, RCC_xcv(ct));
    n = RCC_node(S, RCC_ADD, RCC_xptr(S, m), o, b->op == RCC_N_CONST ? RCC_num(S, S->t_ptrdiff, b->u.i) : RCC_node(S, RCC_N_CAST, S->t_ptrdiff, b, NULL));
    return RCC_xderef(S, n, m, vc == 1 ? 1 : 2);
}

static RCC_Node *RCC_xpmexpr(RCC_State *S) {
    RCC_Node *a = RCC_xcastexpr(S);
    while (S->tok.k == RCC_T_DOTSTAR || S->tok.k == RCC_T_ARROWSTAR) {
        int k = S->tok.k;
        uint32_t loc = S->tok.loc;
        RCC_next(S);
        a = RCC_xptrmem(S, a, RCC_xcastexpr(S), k == RCC_T_ARROWSTAR, loc);
    }
    return a;
}

/* The binary operator at the current position; >> arrives as two tokens. */
static int RCC_xbinop(RCC_State *S, int *len) {
    int k = S->tok.k;
    *len = 1;
    if (k == '>') {
        if (S->x->c.nogt) return 0;
        if (S->replay->k == '>' && S->replay->fl & RCC_F_GLUE) { *len = 2; return RCC_T_SHR; }
        if (S->replay->k == RCC_T_GE && S->replay->fl & RCC_F_GLUE) return 0; /* >>= */
    }
    return k;
}

/* Parses the right operand of && || ?:, which may not be evaluated. */
static RCC_Node *RCC_xarm(RCC_State *S, RCC_Node *n) {
    RCC_Node *r;
    if (n->op == RCC_N_CONST || n->op == RCC_N_VAR || RCC_xisdep(n) || n->op == RCC_N_XOVL || n->op == RCC_N_XBRACE) return n;
    r = RCC_node(S, RCC_N_XARM, n->ty, n, NULL);
    r->sub2 = (uint8_t)RCC_xvc(n);
    return r;
}

static int RCC_xhastemp(const RCC_Node *n) { /* does it contain a temporary that must be destroyed? */
    const RCC_Node *a;
    int depth = 0;
    for (; n; n = n->a) {
        if (++depth > 1000) return 1;
        if (n->op == RCC_N_XTEMP || n->op == RCC_N_XCTOR || n->op == RCC_N_XAGG) return 1;
        if (n->op == RCC_N_VAR || n->op == RCC_N_CONST || n->op == RCC_N_FCONST || n->op == RCC_N_SLOT || n->op == RCC_N_TMP || n->op == RCC_N_XOVL || n->op == RCC_N_XDEP) return 0;
        if (n->op == RCC_N_CALL) for (a = n->b; a; a = a->next) if (RCC_xhastemp(a)) return 1;
        if (n->op != RCC_N_CALL && n->b && n->op != RCC_N_MEMBER && RCC_xhastemp(n->b)) return 1;
        if (n->op == RCC_N_COND && RCC_xhastemp(n->c)) return 1;
        if (n->op == RCC_N_ASGOP || n->op == RCC_N_POSTOP) { n = n->a; if (!n) return 0; }
    }
    return 0;
}

static RCC_Node *RCC_xanyop(RCC_State *S, int k, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    static const uint8_t ops[] = {'+', '-', '*', '/', '%', '&', '|', '^', RCC_T_SHL, RCC_T_SHR};
    if (k == ',') return RCC_xcomma(S, a, b, loc);
    if (k == RCC_T_LAND || k == RCC_T_LOR) if (RCC_xhastemp(b)) b = RCC_xarm(S, b);
    if (k == '=') { if (RCC_xisdep(a) || RCC_xisdep(b)) return RCC_xdepnode(S); return RCC_xassignto(S, a, b, loc); }
    if (k == RCC_T_DOTSTAR || k == RCC_T_ARROWSTAR) return RCC_xptrmem(S, a, b, k == RCC_T_ARROWSTAR, loc);
    if (k >= RCC_T_ADDA && k <= RCC_T_SHRA) return RCC_xcompound(S, ops[k - RCC_T_ADDA], k, a, b, loc);
    return RCC_xoper(S, k, a, b, loc);
}

static RCC_Node *RCC_xbinexpr(RCC_State *S, int prec) {
    RCC_Node *a = RCC_xpmexpr(S), *b;
    int p, k, len;
    while ((p = RCC_binprec(k = RCC_xbinop(S, &len))) > prec) {
        uint32_t loc = S->tok.loc;
        int un = S->x->c.uneval;
        RCC_next(S);
        if (len == 2) RCC_next(S);
        b = RCC_xbinexpr(S, p);
        S->x->c.uneval = (uint8_t)un;
        a = RCC_xanyop(S, k, a, b, loc);
    }
    return a;
}

static RCC_Node *RCC_xcondexpr(RCC_State *S, RCC_Node *c) { /* after c, at the '?' */
    RCC_Node *a, *b, *n;
    RCC_Type *t, *x, *y;
    uint32_t loc = S->tok.loc;
    int gt = S->x->c.nogt, va, vb;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    RCC_next(S);
    S->x->c.nogt = 0;
    if (S->tok.k == ':') { /* GNU a ?: b */
        int s = S->f ? RCC_newslot(S, 16, 16) : 0;
        c = RCC_xrval(S, c);
        a = RCC_slotnode(S, c->ty->uq, s);
        n = RCC_node(S, RCC_N_ASSIGN, a->ty, a, c);
        c = n;
        a = RCC_xprval(S, RCC_slotnode(S, a->ty, s), a->ty);
    } else a = RCC_xexpr(S);
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ':');
    b = RCC_xassign(S);
    if (RCC_xisdep(c) || (a->op != RCC_N_XOVL && RCC_xisdep(a)) || (b->op != RCC_N_XOVL && RCC_xisdep(b))) return RCC_xdepnode(S);
    if (RCC_xisvec(c->ty)) return RCC_xveccond(S, c, a, b, loc);
    c = RCC_xconstvar(S, RCC_xbool(S, c));
    if (a->op == RCC_N_XOVL && b->op != RCC_N_XOVL && (RCC_xisint(b->ty) || b->ty->xk == RCC_XK_NULLPTR || b->ty->kind == RCC_VOID)) a = RCC_xrval(S, a);
    if (a->op == RCC_N_XOVL && b->op != RCC_N_XOVL) a = RCC_xconvert(S, a, RCC_xdecayty(S, b->ty), 0, "conditional expression");
    if (b->op == RCC_N_XOVL && a->op != RCC_N_XOVL && (RCC_xisint(a->ty) || a->ty->xk == RCC_XK_NULLPTR || a->ty->kind == RCC_VOID)) b = RCC_xrval(S, b);
    if (b->op == RCC_N_XOVL && a->op != RCC_N_XOVL) b = RCC_xconvert(S, b, RCC_xdecayty(S, a->ty), 0, "conditional expression");
    if (a->op == RCC_N_XOVL) { a = RCC_xrval(S, a); b = RCC_xrval(S, b); }
    x = a->ty;
    y = b->ty;
    if (x->uq != y->uq && (RCC_xisint128(S, x) || RCC_xisint128(S, y)) && (RCC_isarith(x) || RCC_isarith(y) || RCC_xisint128(S, x) == RCC_xisint128(S, y))) { /* the usual conversions */
        t = RCC_isarith(y) ? x->uq : RCC_isarith(x) ? y->uq : RCC_xint128(S, 0);
        if (RCC_isflo(x) || RCC_isflo(y)) t = RCC_isflo(x) ? x->uq : y->uq;
        a = RCC_xconvert(S, a, t, 0, "conditional expression");
        b = RCC_xconvert(S, b, t, 0, "conditional expression");
        x = a->ty;
        y = b->ty;
    }
    va = RCC_xvc(a);
    vb = RCC_xvc(b);
    if (x->kind == RCC_VOID || y->kind == RCC_VOID) {
        if (x->kind != y->kind) { /* one arm is a throw */
            RCC_Node *z = x->kind == RCC_VOID ? a : b, *w = z == a ? b : a;
            RCC_Node *r = z;
            while (r->op == RCC_N_CAST && r->a) r = r->a;
            if (r->op == RCC_N_XTHROW) {
                {
                    if (RCC_xvc(w) && !RCC_xisclass(w->ty)) w = RCC_xrval(S, w);
                    if ((va = RCC_xvc(w)) != 0) { /* choose the address */
                        w = RCC_xaddr(S, w, NULL);
                        n = RCC_node(S, RCC_N_COND, w->ty, c, z == a ? a : w);
                        n->c = z == a ? w : b;
                        return RCC_xderef(S, n, w->ty->base, va);
                    }
                    t = w->ty;
                    n = RCC_node(S, RCC_N_COND, t, c, z == a ? a : w);
                    n->c = z == a ? w : b;
                    n->sub2 = (uint8_t)RCC_xvc(w);
                    if (!n->sub2) n->ty = RCC_xuq(S, t);
                    n->loc = loc;
                    return n;
                }
            }
            RCC_error(S, loc, "'void' in one arm of '?:'");
        }
        t = RCC_VOID_T(S);
        goto make;
    }
    if (va && va == vb && x == y) { /* a glvalue */
        n = RCC_node(S, RCC_N_COND, x, c, RCC_xhastemp(a) ? RCC_xarm(S, a) : a);
        n->c = RCC_xhastemp(b) ? RCC_xarm(S, b) : b;
        n->sub2 = (uint8_t)va;
        n->loc = loc;
        if (c->op == RCC_N_CONST) { *n = c->u.i ? *a : *b; n->paren = 1; } /* no longer just a name */
        return n;
    }
    if (x->uq != y->uq && (RCC_xisclass(x) || RCC_xisclass(y))) { /* convert one to the other */
        RCC_Ics p, q;
        RCC_Type *ty = vb == 1 ? RCC_xref(S, y, 1) : vb == 2 ? RCC_xref(S, y, 2) : y, *tx = va == 1 ? RCC_xref(S, x, 1) : va == 2 ? RCC_xref(S, x, 2) : x;
        memset(&p, 0, sizeof p);
        memset(&q, 0, sizeof q);
        RCC_xics(S, a, ty, 0, &p);
        if (ty->ref && (p.rank == RCC_CV_NO || (p.rank == RCC_CV_USER && !(p.fn && p.fn->sp == RCC_SP_CONV && p.fn->ty->base->ref)))) { /* it must bind directly */
            ty = RCC_xdecayty(S, y); memset(&p, 0, sizeof p); RCC_xics(S, a, ty, 0, &p); }
        RCC_xics(S, b, tx, 0, &q);
        if (tx->ref && (q.rank == RCC_CV_NO || (q.rank == RCC_CV_USER && !(q.fn && q.fn->sp == RCC_SP_CONV && q.fn->ty->base->ref)))) { /* it must bind directly */
            tx = RCC_xdecayty(S, x); memset(&q, 0, sizeof q); RCC_xics(S, b, tx, 0, &q); }
        if (p.rank == RCC_CV_NO && q.rank == RCC_CV_NO) {
            RCC_Node *ua = RCC_xtoscalar(S, a, 0), *ub = RCC_xtoscalar(S, b, 0);
            if (ua == a && ub == b) RCC_error(S, loc, "'%s' and '%s' in the arms of '?:'", RCC_xtystr(S, x), RCC_xtystr(S, y));
            a = ua;
            b = ub;
        } else if (p.rank != RCC_CV_NO && q.rank != RCC_CV_NO && !(RCC_xisclass(x) && RCC_xisclass(y) && x->uq == y->uq)) {
            if (RCC_xisclass(x) && !RCC_xisclass(y)) a = RCC_xconvert(S, a, ty, 0, "conditional expression");
            else if (p.rank <= q.rank) a = RCC_xconvert(S, a, ty, 0, "conditional expression");
            else b = RCC_xconvert(S, b, tx, 0, "conditional expression");
        } else if (p.rank != RCC_CV_NO) a = RCC_xconvert(S, a, ty, 0, "conditional expression");
        else b = RCC_xconvert(S, b, tx, 0, "conditional expression");
        x = a->ty;
        y = b->ty;
        if (RCC_xvc(a) && RCC_xvc(a) == RCC_xvc(b) && x == y) {
            n = RCC_node(S, RCC_N_COND, x, c, RCC_xhastemp(a) ? RCC_xarm(S, a) : a);
            n->c = RCC_xhastemp(b) ? RCC_xarm(S, b) : b;
            n->sub2 = (uint8_t)RCC_xvc(a);
            return n;
        }
    } else if (va && va == vb && RCC_xuq(S, x) == RCC_xuq(S, y)) { /* only the qualifiers differ */
        t = RCC_xqual(S, x, RCC_xcv(y));
        n = RCC_node(S, RCC_N_COND, t, c, RCC_xarm(S, a));
        n->c = RCC_xarm(S, b);
        n->sub2 = (uint8_t)va;
        return n;
    }
    if (RCC_xisclass(x) || RCC_xisclass(y)) {
        if (x->uq != y->uq) RCC_error(S, loc, "'%s' and '%s' in the arms of '?:'", RCC_xtystr(S, x), RCC_xtystr(S, y));
        t = x->uq;
        a = RCC_xconvert(S, a, t, 0, "conditional expression");
        b = RCC_xconvert(S, b, t, 0, "conditional expression");
        goto make;
    }
    a = RCC_xrval(S, a);
    b = RCC_xrval(S, b);
    x = a->ty->uq;
    y = b->ty->uq;
    if (x == y) t = x;
    else if ((RCC_xisarith(x) || x->isenum) && (RCC_xisarith(y) || y->isenum)) {
        if ((x->isenum && x->scoped) || (y->isenum && y->scoped) || RCC_xmixed(S, x, y)) RCC_error(S, loc, "'%s' and '%s' in the arms of '?:'", RCC_xtystr(S, x), RCC_xtystr(S, y));
        t = RCC_common(S, RCC_xpromoted(S, x) ? RCC_xpromoted(S, x) : x, RCC_xpromoted(S, y) ? RCC_xpromoted(S, y) : y);
    } else if (RCC_xisptr(x) && RCC_xisptr(y)) {
        t = RCC_xcommonptr(S, x, y);
        if (!t) RCC_error(S, loc, "'%s' and '%s' in the arms of '?:'", RCC_xtystr(S, x), RCC_xtystr(S, y));
    } else if (x->xk == RCC_XK_MEMPTR && y->xk == RCC_XK_MEMPTR) t = RCC_xcommonmem(S, x, y);
    else if ((RCC_xisptr(x) || x->xk == RCC_XK_MEMPTR) && (RCC_xisnull0(b) || y->xk == RCC_XK_NULLPTR)) t = x;
    else if ((RCC_xisptr(y) || y->xk == RCC_XK_MEMPTR) && (RCC_xisnull0(a) || x->xk == RCC_XK_NULLPTR)) t = y;
    else if (x->xk == RCC_XK_NULLPTR && RCC_xisnull0(b)) t = x;
    else if (y->xk == RCC_XK_NULLPTR && RCC_xisnull0(a)) t = y;
    else { RCC_error(S, loc, "'%s' and '%s' in the arms of '?:'", RCC_xtystr(S, x), RCC_xtystr(S, y)); t = NULL; }
    a = RCC_xscalar(S, a, t);
    b = RCC_xscalar(S, b, t);
make:
    if (c->op == RCC_N_CONST) { n = c->u.i ? a : b; if (t->kind == RCC_VOID && n->ty->kind != RCC_VOID) n = RCC_node(S, RCC_N_CAST, t, n, NULL); return RCC_xisclass(t) ? n : RCC_xprval(S, n, t); }
    n = RCC_node(S, RCC_N_COND, t, c, RCC_xhastemp(a) ? RCC_xarm(S, a) : a);
    n->c = RCC_xhastemp(b) ? RCC_xarm(S, b) : b;
    n->loc = loc;
    return n;
}

static RCC_Node *RCC_xassign(RCC_State *S) {
    static const uint8_t ops[] = {'+', '-', '*', '/', '%', '&', '|', '^', RCC_T_SHL, RCC_T_SHR};
    RCC_Node *a, *b;
    uint32_t loc;
    int k;
    if (S->x->instdepth > 900 || RCC_deep(S)) RCC_error(S, S->tok.loc, "too deeply nested");
    if (S->tok.k == RCC_K_co_yield) return RCC_xcoexpr(S);
    a = RCC_xbinexpr(S, 0);
    k = S->tok.k;
    loc = S->tok.loc;
    if (k == '?') return RCC_xcondexpr(S, a);
    if (k == '=') {
        RCC_next(S);
        b = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
        if (RCC_xisdep(a) || (b->op != RCC_N_XBRACE && b->op != RCC_N_XOVL && RCC_xisdep(b))) return RCC_xdepnode(S);
        return RCC_xassignto(S, a, b, loc);
    }
    if (k >= RCC_T_ADDA && k <= RCC_T_SHRA) {
        RCC_next(S);
        b = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
        return RCC_xcompound(S, ops[k - RCC_T_ADDA], k, a, b, loc);
    }
    if (k == '>' && !S->x->c.nogt && S->replay->k == RCC_T_GE && S->replay->fl & RCC_F_GLUE) {
        RCC_next(S);
        RCC_next(S);
        return RCC_xcompound(S, RCC_T_SHR, RCC_T_SHRA, a, RCC_xassign(S), loc);
    }
    return a;
}

/* A value that is not used: must still be destroyed. */
static RCC_Node *RCC_xdiscard(RCC_State *S, RCC_Node *n) {
    if (RCC_xisdep(n)) return n;
    if (n->op == RCC_N_XOVL) { RCC_xrval(S, n); return RCC_num(S, RCC_INT_T(S), 0); }
    if (RCC_xisclass(n->ty)) return RCC_xaddr(S, RCC_xvc(n) ? n : RCC_xtemp(S, n), NULL);
    if (n->ty->kind == RCC_ARRAY && !RCC_xvc(n)) return RCC_xaddr(S, RCC_xtemp(S, n), NULL);
    if (n->ty->kind == RCC_ARRAY || n->ty->kind == RCC_FUNC) return RCC_xaddr(S, n, NULL);
    return n;
}

static RCC_Node *RCC_xcomma(RCC_State *S, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Node *n;
    if (RCC_xisdep(a) || RCC_xisdep(b)) return RCC_xdepnode(S);
    if (a->op != RCC_N_XOVL && b->op != RCC_N_XOVL && (RCC_xoverloadable(a->ty) || RCC_xoverloadable(b->ty))) {
        n = RCC_xuserop(S, S->x->y_comma, a, b, 0, loc);
        if (n) return n;
    }
    if (b->op == RCC_N_XOVL) b = RCC_xrval(S, b);
    n = RCC_node(S, RCC_N_COMMA, b->ty, RCC_xdiscard(S, a), b);
    n->loc = loc;
    return n;
}

static RCC_Node *RCC_xexpr(RCC_State *S) {
    RCC_Node *n = RCC_xassign(S);
    while (S->tok.k == ',') {
        uint32_t loc = S->tok.loc;
        RCC_next(S);
        n = RCC_xcomma(S, n, RCC_xassign(S), loc);
    }
    return n;
}
