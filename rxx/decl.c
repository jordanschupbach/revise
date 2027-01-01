/* Declarations: specifiers, declarators, namespaces, functions, variables. */



/* ---- attributes ---- */

/* Whose attributes follow: 1 those of GCC and similar compilers, 2 others. */
static int RCC_xattrns(RCC_State *S) {
    const char *s = S->tok.k == RCC_T_ID ? S->tok.u.id->name : "";
    RCC_next(S);
    return !strcmp(s, "gnu") || !strcmp(s, "__gnu__") || !strcmp(s, "clang") || !strcmp(s, "_Clang") || !strcmp(s, "msvc") ? 1 : 2;
}

static int RCC_xknownattr(RCC_State *S, int ns) {
    static const char *const v[] = {"noreturn", "deprecated", "nodiscard", "maybe_unused", "fallthrough", "likely", "unlikely", "no_unique_address", "assume", "carries_dependency", "indeterminate"};
    int i;
    if (S->tok.k != RCC_T_ID) return ns == 1 && S->tok.k >= RCC_T_KW;
    for (i = ns ? (int)(sizeof v / sizeof *v) : 0; i < (int)(sizeof v / sizeof *v); i++) if (strstr(S->tok.u.id->name, v[i])) return 1;
    return ns == 1;
}

static int RCC_xattrs(RCC_State *S, RCC_Decl *a) {
    RCC_Decl none;
    int fl = 0, use = 0;
    if (!a) { memset(&none, 0, sizeof none); a = &none; }
    for (;;) {
        switch (S->tok.k) {
        case '[':
            if (RCC_LA(S, 1) != '[') return fl;
            { RCC_Tok *e = RCC_POS(S) + RCC_POS(S)->len + 1;
              RCC_XSINCE(S->tok.loc, 2011, "an attribute");
              RCC_next(S);
              RCC_next(S);
              if (S->tok.k == RCC_K_using) RCC_XSINCE(S->tok.loc, 2017, "'using' in an attribute");
              while (S->tok.k != ']') {
                  int ns = use;
                  if (RCC_accept(S, ',') || RCC_accept(S, RCC_T_ELLIPSIS)) continue;
                  if (S->tok.k == '=') { /* an annotation: read again when it is asked for */
                      RCC_XSINCE(S->tok.loc, 2026, "an annotation");
                      RCC_next(S);
                      RCC_xpushfn(S);
                      RCC_xevalfn(S);
                      { RCC_Targ g; RCC_Node *n = RCC_xassigncond(S);
                        if (!RCC_xisdep(n) && !RCC_xconstant(S, n, NULL, &g)) RCC_error(S, n->loc, "an annotation needs a constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : ""); }
                      RCC_xdropfn(S);
                      RCC_xpopfn(S);
                      continue;
                  }
                  if (RCC_accept(S, RCC_K_using)) { use = RCC_xattrns(S); RCC_expect(S, ':'); continue; }
                  if (RCC_LA(S, 1) == RCC_T_SCOPE) { ns = RCC_xattrns(S); RCC_next(S); }
                  if (!RCC_xknownattr(S, ns)) { /* ignored */
                      RCC_next(S);
                      if (S->tok.k == '(') RCC_xskip(S);
                      if (S->tok.k != ',' && S->tok.k != ']' && S->tok.k != RCC_T_ELLIPSIS) RCC_error(S, S->tok.loc, "invalid attribute");
                      continue;
                  }
                  if (S->tok.k == RCC_T_ID && strstr(S->tok.u.id->name, "no_unique_address")) a->nua = 1;
                  fl |= RCC_attr1(S, a);
              }
              RCC_xseek(S, e); }
            break;
        case RCC_K___attribute__: case RCC_K___declspec: case RCC_K_asm: fl |= RCC_attrs(S, a); break;
        case RCC_K__Alignas: {
            int al, i = 0, m, old = S->x->c.pidx;
            RCC_Tok *st, *e;
            RCC_next(S);
            RCC_expect(S, '(');
            st = RCC_POS(S);
            m = RCC_xexpand(S, &e);
            for (; i < (m < 0 ? 1 : m); i++) {
                if (m >= 0) { RCC_xseek(S, st); S->x->c.pidx = i; }
                if (RCC_xistype(S)) { RCC_Type *t = RCC_xtypeid(S); al = t->dep || !RCC_xcompletety(S, t) ? 1 : RCC_alignof(S, t); }
                else al = (int)RCC_xconstexpr(S);
                if (al > a->align) a->align = al;
            }
            if (m >= 0) { S->x->c.pidx = old; RCC_xseek(S, e); }
            RCC_accept(S, RCC_T_ELLIPSIS);
            RCC_expect(S, ')');
            break;
        }
        default: return fl;
        }
    }
}

/* ---- specifiers ---- */

/* Adds a declaration to the block or scope being parsed. */
static void RCC_xdeclname1(RCC_State *S, RCC_Decl *d) {
    if (S->x->c.local) RCC_xbindlocal(S, d);
    else { d->sc = S->x->c.sc; RCC_xaddname(S, d->sc, d, d->name); }
}

/* Picks the type under an enumeration whose values go from lo to hi. */
static void RCC_xenumtype(RCC_State *S, RCC_Type *t, int64_t lo, int64_t hi) {
    int q, k = lo < 0 ? RCC_INT : RCC_UINT;
    t->idx = RCC_INT;
    if (hi > 0x7fffffff) t->idx = RCC_UINT;
    if (hi > 0xffffffff || lo < INT32_MIN || (lo < 0 && hi > 0x7fffffff)) { t->idx = S->longsize == 8 ? RCC_LONG : RCC_LLONG; k = t->idx + (lo >= 0); }
    t->kind = (uint8_t)k;
    t->under = &S->types[k];
    for (q = 1; q < 4; q++) if (t->cv[q]) { t->cv[q]->kind = t->kind; t->cv[q]->under = t->under; t->cv[q]->idx = t->idx; }
}

static RCC_Type *RCC_xenumspec(RCC_State *S) {
    RCC_Decl a, *d = NULL, *e;
    RCC_Type *t = NULL, *under = NULL, *vt;
    RCC_Id id;
    RCC_Scp *es = NULL, *in = S->x->c.sc;
    int scoped = 0, def, acc = 0;
    int64_t v = 0, lo = 0, hi = 0;
    RCC_Decl *list = NULL;
    uint32_t loc;
    int fl;
    memset(&a, 0, sizeof a);
    memset(&id, 0, sizeof id);
    RCC_next(S);
    if (S->tok.k == RCC_K_class || S->tok.k == RCC_K_struct) { scoped = 1; RCC_XSINCE(S->tok.loc, 2011, "an 'enum class'"); RCC_next(S); }
    fl = RCC_xattrs(S, &a);
    loc = S->tok.loc;
    if (S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE) {
        if (RCC_LA(S, 1) != RCC_T_SCOPE && S->tok.k == RCC_T_ID) { id.y = S->tok.u.id; RCC_next(S); }
        else RCC_xid(S, &id, RCC_ID_DECL, NULL, NULL);
    }
    if (S->tok.k == ':' && (RCC_LA(S, 1) != ':')) { RCC_XSINCE(S->tok.loc, 2011, "the type of an enumeration"); RCC_next(S); under = RCC_xdeclspec(S, NULL)->uq; if (under->isenum) under = under->under; }
    else if (scoped) under = RCC_INT_T(S);
    def = S->tok.k == '{';
    if (id.dep) return RCC_xdepname(S, id.q, id.y, id.args, id.nargs);
    if (id.qual) { d = id.l.tag; if (!d || !d->ty->isenum) RCC_error(S, loc, "'%s' is not an enumeration", id.y->name); t = d->ty; }
    else if (id.y) {
        RCC_Look l;
        memset(&l, 0, sizeof l);
        if (def || under) { /* only the current scope counts */
            if (S->x->c.local) { l.tag = RCC_xlocal(S, id.y); if (l.tag && l.tag->scope != S->level) l.tag = NULL; }
            else { RCC_Name *n = RCC_xentry(S, S->x->c.sc, id.y, 0); if (n) l.tag = n->tag; }
        } else { RCC_xlookup(S, id.y, &l); if (!l.tag) l.tag = l.d; }
        if (l.tag && l.tag->kind == RCC_D_TYPEDEF && l.tag->ty->isenum) { d = l.tag; t = d->ty; }
        else if (!def && !under) RCC_error(S, loc, "enumeration '%s' is not declared", id.y->name);
    }
    if (!t) {
        t = RCC_xnewtype(S, under ? under->kind : RCC_INT);
        t->isenum = 1;
        t->scoped = (uint8_t)scoped;
        t->fixed = under != NULL;
        t->under = under;
        d = RCC_xnewdecl(S, RCC_D_TYPEDEF, id.y, t);
        d->loc = loc;
        t->td = d;
        if (!id.y) RCC_xordinal(S, d);
        if (id.y) RCC_xdeclname1(S, d);
        if (S->x->c.local) d->ns = NULL;
        d->ns = RCC_xnewscope(S, RCC_S_ENUM, S->x->c.sc, id.y);
        d->ns->d = d;
    }
    if (!def) return t;
    if (d->defined) RCC_xredef(S, loc, id.y ? id.y->name : "enum");
    es = d->ns;
    vt = under ? under : RCC_INT_T(S);
    if (id.qual) S->x->c.sc = d->sc;
    if (id.qual && d->sc->cls) { acc = d->sc->cls->curacc; d->sc->cls->curacc = d->acc; }
    RCC_next(S);
    while (S->tok.k != '}') {
        if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected an enumerator name");
        e = RCC_xnewdecl(S, RCC_D_ENUM, S->tok.u.id, vt); /* of the type t only after the '}' */
        RCC_next(S);
        RCC_xattrs(S, NULL);
        if (RCC_accept(S, '=')) {
            RCC_Scp *old = S->x->c.sc;
            RCC_Targ g;
            RCC_Node *n;
            S->x->c.sc = scoped ? es : old;
            RCC_xpushfn(S);
            RCC_xevalfn(S);
            n = RCC_xassigncond(S);
            if (!RCC_xconstant(S, n, NULL, &g)) RCC_error(S, e->loc, "enumerator value is not constant");
            RCC_xdropfn(S);
            RCC_xpopfn(S);
            v = g.v;
            if (!under) e->ty = vt = g.ty->isenum ? g.ty->under : g.ty;
            S->x->c.sc = old;
        }
        e->val = v;
        e->alt = d;
        e->next = list;
        list = e;
        RCC_xaddname(S, es, e, e->name);
        if (!scoped) RCC_xdeclname1(S, e);
        else e->sc = es;
        if (v < lo) lo = v;
        if (v > hi) hi = v;
        v = (int64_t)((uint64_t)v + 1);
        if (!RCC_accept(S, ',')) break;
        if (S->tok.k == '}') RCC_since(S, S->tok.loc, 9999, 2011, 1, "a comma after the last enumerator");
    }
    for (e = list; e; e = e->next) { e->ty = t; e->alt = NULL; }
    S->x->c.sc = in;
    if (id.qual && d->sc->cls) d->sc->cls->curacc = acc;
    RCC_expect(S, '}');
    d->defined = 1;
    if ((fl | RCC_xattrs(S, NULL)) & RCC_A_PACKED && !t->fixed) { /* the smallest type that fits */
        int k = lo >= 0 ? hi < 256 ? RCC_UCHAR : hi < 65536 ? RCC_USHORT : 0 : lo >= -128 && hi < 128 ? RCC_SCHAR : lo >= -32768 && hi < 32768 ? RCC_SHORT : 0;
        if (k) { int q; t->kind = (uint8_t)k; t->under = &S->types[k]; t->idx = RCC_INT; for (q = 1; q < 4; q++) if (t->cv[q]) { t->cv[q]->kind = t->kind; t->cv[q]->under = t->under; t->cv[q]->idx = t->idx; } }
        else RCC_xenumtype(S, t, lo, hi);
    } else if (!t->fixed) RCC_xenumtype(S, t, lo, hi);
    S->x->serial++;
    return t;
}

/* decltype(...); the current token is the keyword */
static RCC_Type *RCC_xdecltypespec(RCC_State *S) {
    RCC_Node *n;
    RCC_Type *t;
    int un = S->x->c.uneval, th = S->x->c.throws, vc, gt = S->x->c.nogt;
    RCC_Tok *p;
    const RCC_Tok *dend;
    const RCC_Decl *var = NULL;
    RCC_next(S);
    RCC_expect(S, '(');
    if (S->tok.k == RCC_K_auto && RCC_LA(S, 1) == ')') { RCC_XSINCE(S->tok.loc, 2014, "decltype(auto)"); RCC_next(S); RCC_expect(S, ')'); return S->x->t_dauto; }
    p = RCC_POS(S);
    dend = S->x->dend;
    S->x->dend = p + p[-1].len - 1; /* the result of a call just before it may have an incomplete type */
    S->x->c.uneval = 1;
    S->x->c.nogt = 0;
    if ((p->k == RCC_T_ID || p->k == RCC_T_SCOPE || (p->k == '[' && p[1].k == ':') || (p->k == RCC_K_template && p[1].k == '[')) && !S->x->c.dep) { /* a name alone: its declared type */
        RCC_Id id;
        if (RCC_xid(S, &id, 0, NULL, NULL) && S->tok.k == ')' && !id.ty && !id.dep && id.l.d && (id.l.d->kind == RCC_D_LOCAL || id.l.d->kind == RCC_D_VAR || id.l.d->kind == RCC_D_FIELD || id.l.d->kind == RCC_D_BIND) && id.l.d->ty && id.l.d->ty->xk != RCC_XK_AUTO) {
            t = id.l.d->ty;
            goto done;
        }
        if (S->tok.k == ')' && !id.ty && !id.dep && id.l.d && id.l.d->kind == RCC_D_VAL && !id.l.d->building && RCC_xisclass(id.l.d->ty)) { /* a template parameter is not const */
            t = id.l.d->ty;
            goto done;
        }
        if (S->tok.k == ')' && !id.ty && !id.dep && id.l.d && id.l.d->kind == RCC_D_VAR) var = id.l.d; /* of type auto: known soon */
        RCC_xseek(S, p);
    }
    n = RCC_xexpr(S);
    S->x->dend = dend;
    if (!var && p->k == RCC_T_ID && RCC_POS(S) == p + 1 && n->op == RCC_N_VAR && n->u.d->kind == RCC_D_VAR) var = n->u.d;
    if (var && var->ty && !RCC_xhasauto(var->ty) && !RCC_xisdep(n)) { t = var->ty; goto done; }
    if (n->op == RCC_N_XOVL ? RCC_OVL(n)->hasargs && RCC_xdepargs(RCC_OVL(n)->args, RCC_OVL(n)->nargs) : RCC_xisdep(n)) {
        RCC_Type k = RCC_xkey(RCC_DEPENDENT);
        k.xk = RCC_XK_DEP;
        k.dep = 1;
        k.nm = RCC_xspellkey(S, p, RCC_POS(S));
        t = RCC_xintern(S, &k);
        goto done;
    }
    if (p->k == '(' && n->op != RCC_N_XOVL) n = RCC_xascaptured(S, n);
    if (n->op == RCC_N_XOVL) { int amp = n->paren == 2; n = RCC_xrval(S, n); if (!amp && n->op == RCC_N_ADDR) n = n->a; }
    t = n->ty;
    if (RCC_POS(S)[-1].k == RCC_T_ID && (RCC_POS(S)[-2].k == '.' || RCC_POS(S)[-2].k == RCC_T_ARROW)) { /* a static member, by way of an object */
        const RCC_Node *q = n;
        while (q->op == RCC_N_COMMA && !q->paren) q = q->b;
        if (q->op == RCC_N_VAR && !q->paren && q->u.d->kind == RCC_D_VAR && q->u.d->sc && q->u.d->sc->kind == RCC_S_CLASS) {
            RCC_Tok *e = p;
            while (e && e < RCC_POS(S) - 1 && (e->k == RCC_T_ID || e->k == '.' || e->k == RCC_T_ARROW || e->k == RCC_T_SCOPE || e->k == '(' || e->k == '<')) e = e->k == '<' ? RCC_xangle(e) : e + (e->k == '(' ? e->len + 1 : 1);
            if (e == RCC_POS(S) - 1) { t = q->u.d->ty; goto done; }
        }
    }
    if (p->k != '(' && n->op == RCC_N_MEMBER && !n->paren) { t = n->u.fld->ty; goto done; }
    if (p->k != '(' && n->op == RCC_N_DEREF && n->a->op == RCC_N_MEMBER && n->a->u.fld->ty->ref && !n->paren) { t = n->a->u.fld->ty; goto done; }
    vc = RCC_xvc(n);
    if (t->kind == RCC_FUNC) t = n->op == RCC_N_VAR && p->k != '(' ? t : RCC_xref(S, t, 1);
    else if (vc) t = RCC_xref(S, t, vc);
    else if (!RCC_xisclass(t)) t = t->uq;
done:
    S->x->dend = dend;
    S->x->c.uneval = (uint8_t)un;
    S->x->c.throws = th;
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ')');
    return t;
}

/* Does the declaration here have no type: a constructor, destructor,
   conversion function or deduction guide? */
static int RCC_xisctor(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S), *q, *last;
    RCC_Scp *s = S->x->c.sc;
    while (s->kind == RCC_S_TPARM && !s->infn && s->up) s = s->up; /* a template in a class */
    if (p->k == '~' || p->k == RCC_K_operator) return 1;
    if (p->k == RCC_T_ID && s->kind == RCC_S_CLASS && s->cls->d->name == p->u.id) {
        q = p + 1;
        if (q->k == '(' && q[1].k != '*' && q[1].k != '&') return 1;
    }
    if (p->k == RCC_T_ID && p[1].k == '(') { /* X(...) -> X<...>; */
        q = p + 1 + p[1].len + 1;
        return q->k == RCC_T_ARROW;
    }
    if (p->k == RCC_T_SCOPE) p++;
    while (p->k == RCC_T_ID) {
        last = p++;
        if (p->k == '<') { q = RCC_xangle(p); if (!q) return 0; p = q; }
        if (p->k != RCC_T_SCOPE) return 0;
        p++;
        if (p->k == '~' || p->k == RCC_K_operator) return 1;
        if (p->k == RCC_T_ID && p->u.id == last->u.id && p[1].k == '(') return 1;
        if (p->k == RCC_K_template) p++;
    }
    return 0;
}

/* Before C++11, 'auto' says where a variable lives: is a type next to it? */
static int RCC_autostorage(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S);
    if (p[1].k == RCC_T_ID || p[1].k == RCC_T_SCOPE) { while (p[1].k == RCC_T_ID || p[1].k == RCC_T_SCOPE) p++; if (p[0].k == RCC_T_ID && p[-1].k != RCC_T_ID && p[1].k != '*' && p[1].k != '&' && p[1].k != '<') RCC_XSINCE(S->tok.loc, 2011, "'auto' as a type"); }
    else if (!(p[1].k >= RCC_K_void && p[1].k <= RCC_K___int64) && !(p > S->x->toks && p[-1].k >= RCC_K_void && p[-1].k <= RCC_K___int64)) RCC_XSINCE(S->tok.loc, 2011, "'auto' as a type");
    return !RCC_insys(S, S->tok.loc);
}

static RCC_Type *RCC_xdeclspec(RCC_State *S, RCC_Decl *a) {
    RCC_Type *t = NULL;
    int quals = 0, sign = 0, lng = 0, shrt = 0, k, cplx = 0;
    uint32_t loc = S->tok.loc;
    RCC_Id id;
    RCC_Tok *p;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    for (;;) {
        k = S->tok.k;
        switch (k) {
        case RCC_K_void: case RCC_K_char: case RCC_K_int: case RCC_K_float: case RCC_K_double: case RCC_K__Bool:
        case RCC_K_wchar_t: case RCC_K_char16_t: case RCC_K_char32_t: case RCC_K_char8_t: case RCC_K___float128:
            if (t) RCC_error(S, S->tok.loc, "two or more types in a declaration");
            t = k == RCC_K_wchar_t ? S->t_wchar : k == RCC_K_char16_t ? S->x->t_c16 : k == RCC_K_char32_t ? S->x->t_c32 : k == RCC_K_char8_t ? S->x->t_c8 : k == RCC_K___float128 ? S->x->t_f128 :
                &S->types[k == RCC_K_void ? RCC_VOID : k == RCC_K_char ? RCC_CHAR : k == RCC_K_int ? RCC_INT : k == RCC_K_float ? RCC_FLOAT
                          : k == RCC_K_double ? RCC_DOUBLE : RCC_BOOL];
            break;
        case RCC_K_short: shrt = 1; break;
        case RCC_K_long: lng++; break;
        case RCC_K___int64: lng = 2; break;
        case RCC_K_signed: sign = 1; break;
        case RCC_K_unsigned: sign = 2; break;
        case RCC_K_auto: if (S->std < 2011 && RCC_autostorage(S)) break; if (!t && !lng && !sign && !shrt) t = S->x->t_auto; break;
        case RCC_K_decltype:
            if (t) goto done;
            if (RCC_POS(S)[RCC_POS(S)[1].len + 2].k == RCC_T_SCOPE) goto name;
            t = RCC_xdecltypespec(S);
            continue;
        case RCC_K_typeof: {
            int un = S->x->c.uneval;
            RCC_next(S);
            RCC_expect(S, '(');
            S->x->c.uneval = 1;
            t = NULL;
            if (!(RCC_xistype(S) && RCC_xtrytype(S, ')', &t))) { RCC_Node *n = RCC_xexpr(S); t = n->op == RCC_N_XOVL ? RCC_xrval(S, n)->ty->base : n->ty; }
            S->x->c.uneval = (uint8_t)un;
            RCC_expect(S, ')');
            continue;
        }
        case RCC_K_struct: case RCC_K_class: case RCC_K_union: if (t) goto done; t = RCC_xclassspec(S, a); continue;
        case RCC_K_enum: if (t) goto done; t = RCC_xenumspec(S); continue;
        case RCC_K_const: quals |= RCC_CONST; break;
        case RCC_K_volatile: quals |= RCC_VOLATILE; break;
        case RCC_K_register: RCC_xuntil(S, S->tok.loc, 2014, 1, "'register'"); break;
        case RCC_K_restrict: case RCC_K___extension__: break;
        case RCC_K__Complex: cplx = 1; break;
        case RCC_K_typedef: if (!a) goto done; a->kind = RCC_D_TYPEDEF + 100; break;
        case RCC_K_extern: if (!a) goto done; a->is_extern = 1; break;
        case RCC_K_static: if (!a) goto done; a->is_static = 1; break;
        case RCC_K__Thread_local: if (!a) goto done; a->tls = 1; break;
        case RCC_K_inline: if (!a) goto done; a->is_inline = 1; break;
        case RCC_K_virtual: if (!a) goto done; a->virt = 1; break;
        case RCC_K_explicit: if (!a) goto done; a->expl = 1; if (RCC_LA(S, 1) == '(') { RCC_XSINCE(S->tok.loc, 2020, "'explicit' with a condition"); RCC_next(S); RCC_next(S); a->expl = RCC_xconstcond(S) && !S->x->cdep; if (S->tok.k != ')') RCC_expect(S, ')'); } break;
        case RCC_K_friend: if (!a) goto done; a->isfriend = 1; break;
        case RCC_K_mutable: if (!a) goto done; a->mut = 1; break;
        case RCC_K_constexpr: if (!a) goto done; a->cexpr = 1; break;
        case RCC_K_consteval: if (!a) goto done; a->cexpr = a->imm = 1; break;
        case RCC_K_constinit: if (!a) goto done; a->imm = 1; break;
        case RCC_K___builtin_va_list: t = S->t_valist; break;
        case RCC_K___attribute__: case RCC_K___declspec: case RCC_K__Alignas: RCC_xattrs(S, a); continue;
        case RCC_K_template: if (RCC_LA(S, 1) != '[') goto done; /* fall through */
        case '[': if (RCC_LA(S, 1) == ':' || k != '[') { if (t || sign || lng || shrt) goto done; goto name; } if (RCC_LA(S, 1) != '[' || t) goto done; RCC_xattrs(S, a); continue;
        case RCC_K_typename:
            if (t) goto done;
            RCC_next(S);
            if (!RCC_xid(S, &id, RCC_ID_TYPENAME, NULL, NULL)) RCC_error(S, loc, "expected a name after 'typename'");
            if (id.dep) { t = RCC_xdepname(S, id.q, id.y, id.args, id.nargs); continue; }
            if (id.l.d && id.l.tag && !RCC_xdecltype(S, id.l.d)) id.ty = RCC_xdecltype(S, id.l.tag);
            if (!id.ty) RCC_error(S, loc, id.q ? "no type named '%s' in '%s'" : "'%s' is not a type", id.y->name, id.q ? RCC_xtystr(S, id.q) : "");
            t = id.ty;
            continue;
        case RCC_T_ID: case RCC_T_SCOPE:
            if (k == RCC_T_ID && sign && !t && !lng && !shrt && S->tok.u.id == S->x->y_int128) { t = RCC_xint128(S, 1); break; }
            if (t || sign || lng || shrt || (a && RCC_xisctor(S))) goto done;
            if ((p = RCC_xconauto(S)) != NULL) { /* C auto */
                RCC_Type key;
                int at = (int)(RCC_POS(S) - S->x->toks) + 1;
                RCC_xseek(S, p);
                if (S->tok.k == RCC_K_auto) { key = *S->x->t_auto; RCC_next(S); } else key = *RCC_xdecltypespec(S);
                key.idx = at;
                t = RCC_xintern(S, &key);
                continue;
            }
            if (k == RCC_T_ID && S->tok.u.id->name[0] == '_' && RCC_LA(S, 1) == '(' && (t = RCC_xtypetrait(S, S->tok.u.id)) != NULL) continue;
        name:
            p = RCC_POS(S);
            if (!RCC_xid(S, &id, 0, NULL, NULL)) goto done;
            if (id.ty && k == RCC_T_ID && p[1].k == RCC_T_SCOPE && S->std < 2020 && !(p > S->x->toks && (p[-1].k == RCC_K_class || p[-1].k == RCC_K_struct))) {
                const RCC_Decl *d = RCC_xlocal(S, p->u.id);
                if (d && d->tmplt && d->kind == RCC_D_TYPEDEF) RCC_XSINCE(loc, 2020, "a type in a template parameter without 'typename'");
            }
            if (!id.ty) {
                if (id.dep && (!a || (S->std >= 2020 && !S->x->c.local && id.q && S->tok.k != '('))) { t = RCC_xdepname(S, id.q, id.y, id.args, id.nargs); continue; }
                RCC_xseek(S, p);
                goto done;
            }
            t = id.ty;
            if (a && id.l.d && id.l.d->kind == RCC_D_TYPEDEF && id.l.d->align > a->align) a->align = id.l.d->align;
            continue;
        default: goto done;
        }
        RCC_next(S);
    }
done:
    if (sign && !lng && !shrt && t && RCC_xisint128(S, t)) t = RCC_xint128(S, sign == 1);
    else if (sign || lng || shrt) {
        int b = t ? t->kind : RCC_INT;
        if (b == RCC_DOUBLE && lng == 1) b = RCC_LDOUBLE;
        else if (b == RCC_CHAR && sign && !lng && !shrt) b = sign == 1 ? RCC_SCHAR : RCC_UCHAR;
        else if (b == RCC_INT && lng < 3 && lng == 2 && (RCC_since(S, loc, 9999, 2011, 1, "'long long'"), 0)) {}
        else if (b == RCC_INT && lng < 3) b = (shrt ? RCC_SHORT : lng == 1 ? RCC_LONG : lng ? RCC_LLONG : RCC_INT) + (sign == 2);
        else RCC_error(S, loc, "invalid combination of type specifiers");
        t = &S->types[b];
    }
    if (cplx) t = RCC_xcomplex(S, t ? t : &S->types[RCC_DOUBLE]);
    if (!t) {
        char b[80];
        if (a && RCC_xisctor(S)) return NULL;
        if (S->tok.k == RCC_T_ID && RCC_LA(S, 1) == '(' && !strcmp(S->tok.u.id->name, "main")) return RCC_INT_T(S); /* old code */
        if (S->std < 2020 && S->tok.k == RCC_T_ID && (S->tok.u.id == S->x->y_import || S->tok.u.id == S->x->y_module)) RCC_error(S, S->tok.loc, "modules need -std=c++20 or later");
        if (S->tok.k == RCC_T_ID) RCC_error(S, S->tok.loc, "unknown type name '%s'", S->tok.u.id->name);
        RCC_error(S, S->tok.loc, "expected a type before %s", RCC_tokname(S, b));
    }
    return quals ? RCC_xqual(S, t, quals) : t;
}

/* ---- declarators ---- */

static int RCC_xhasautotok(const RCC_Tok *p, const RCC_Tok *e) { for (; p < e; p++) if (p->k == RCC_K_auto) return 1; return 0; }

/* If a parameter that starts here is the expansion of a pack, returns the
   number of parameters; otherwise -1. */
static int RCC_xparampack(RCC_State *S, RCC_Tok **end) {
    RCC_Tok *p = RCC_POS(S), *e = RCC_xelemend(S, p), *q, *eq;
    int dots = 0;
    int gen = S->x->la.a && S->x->la.at < S->x->la.n && S->x->la.a[S->x->la.at].k == RCC_A_PACK;
    if (!S->x->c.npack && !gen) return -1;
    for (eq = p; eq < e && eq->k != '='; eq++) if (eq->k == '(' || eq->k == '{') eq += eq->len;
    for (q = p; q < eq; q++) {
        if (q->k == RCC_T_ELLIPSIS) { dots = 1; break; }
        if (q->k == '<') { RCC_Tok *x = RCC_xangle(q); if (x) { q = x - 1; continue; } }
        if (q->k == '(' && q[1].k != '*' && q[1].k != '&' && q[1].k != RCC_T_LAND) q += q->len;
    }
    if (!dots) return -1;
    *end = e;
    if (gen) for (q = p; q < eq; q++) if (q->k == RCC_K_auto) return S->x->la.a[S->x->la.at].n;
    if (q[1].k != RCC_T_ID) return RCC_xpackn(S, p, eq);
    dots = RCC_xpackn(S, p, q); /* without the name that is declared, which may be that of an outer pack */
    return dots >= 0 ? dots : RCC_xpackn(S, q + 2, eq);
}

/* Does the declarator at p end in a trailing return type? */
static int RCC_xtrailing(const RCC_Tok *p) {
    if (p->k != '(' && !(p->k == RCC_T_ID && p[1].k == '(')) return 0;
    for (; p->k == '(' || p->k == RCC_T_ID; p++) if (p->k == '(') p += p->len;
    return p->k == RCC_T_ARROW;
}

static RCC_Field *RCC_xparam(RCC_State *S, int *pack) {
    RCC_Decl a;
    RCC_Dcl dc;
    RCC_Field *p = RCC_alloc(S, &S->perm, sizeof *p);
    RCC_Type *t;
    int trail;
    memset(&a, 0, sizeof a);
    p->loc = S->tok.loc;
    t = RCC_xdeclspec(S, &a);
    if (!t) RCC_error(S, p->loc, "expected a parameter");
    trail = t->xk == RCC_XK_AUTO && RCC_xtrailing(RCC_POS(S));
    memset(&dc, 0, sizeof dc);
    if (trail) { RCC_xdeclarator(S, t, &dc, &a); t = dc.ty; }
    if (RCC_xhasauto(t)) { /* it stands for a template parameter */
        const RCC_Targ *g = S->x->la.a;
        RCC_Tok *q = RCC_POS(S);
        int i = S->x->la.at;
        if (t->xk == RCC_XK_DECLAUTO) RCC_error(S, p->loc, "'decltype(auto)' in a parameter list");
        if (!S->x->lamparm) RCC_XSINCE(p->loc, 2020, "'auto' in a parameter list");
        while (q->k == '&' || q->k == RCC_T_LAND || q->k == RCC_K_const || q->k == '*') q++;
        if (g) g = g[i].k == RCC_A_PACK ? &g[i].pack[S->x->c.pidx] : &g[i];
        if (!g) {
            RCC_Tparm *v;
            if (i % 16 == 0) { v = RCC_alloc(S, &S->perm, (size_t)(i + 16) * sizeof *v); if (i) memcpy(v, S->x->la.p, (size_t)i * sizeof *v); S->x->la.p = v; }
            v = &S->x->la.p[i];
            v->k = RCC_A_TYPE;
            v->pack = q->k == RCC_T_ELLIPSIS;
            v->con = RCC_xautocon(S, t);
        }
        t = RCC_xsubstauto(S, t, g ? g->ty : RCC_xparmtype(S, S->x->c.tpbase + i, q->k == RCC_T_ELLIPSIS));
        if (q->k != RCC_T_ELLIPSIS || !g) S->x->la.at++;
    }
    if (!trail) { RCC_xdeclarator(S, t, &dc, &a); t = dc.ty; }
    RCC_xattrs(S, &a);
    if (t->kind == RCC_ARRAY) t = RCC_xptr(S, t->base);
    else if (t->kind == RCC_FUNC) t = RCC_xptr(S, t);
    p->name = dc.id.y;
    p->ty = t;
    p->bitw = -1;
    p->pack = dc.pack;
    *pack = dc.pack;
    return p;
}

/* The parameters of a function, after '('. */
static void RCC_xparams(RCC_State *S, RCC_Dcl *dc, int *variadic) {
    RCC_Field **pf = &dc->parms, *p;
    int i, n, pk, gt = S->x->c.nogt, cap = 0;
    RCC_Tok *st, *e;
    dc->parms = NULL;
    dc->packs = NULL;
    dc->npacks = 0;
    *variadic = 0;
    S->x->c.nogt = 0;
    if (S->tok.k == RCC_K_void && RCC_LA(S, 1) == ')') RCC_next(S);
    if (S->tok.k == RCC_K_this) { RCC_XSINCE(S->tok.loc, 2023, "'this' in front of a parameter"); RCC_next(S); dc->xobj = 1; }
    while (S->tok.k != ')') {
        if (RCC_accept(S, RCC_T_ELLIPSIS)) { *variadic = 1; break; }
        st = RCC_POS(S);
        n = RCC_xparampack(S, &e);
        if (n >= 0) {
            RCC_Decl *d = RCC_newdecl(S, RCC_D_PACK, NULL, NULL);
            int old = S->x->c.pidx;
            RCC_Sym *y = NULL;
            d->elems = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *d->elems);
            for (i = 0; i < n; i++) {
                RCC_xseek(S, st);
                S->x->c.pidx = i;
                p = RCC_xparam(S, &pk);
                y = p->name;
                p->name = NULL;
                p->pack = 0;
                if (p->ty->dep) { /* does the element stand for a pack itself? */
                    RCC_Tok *q;
                    RCC_Decl *o;
                    for (q = st; q < e && q->k != RCC_T_ELLIPSIS; q++) if ((o = RCC_xpackat(S, q, st)) != NULL && i < o->nelem && o->elems[i]->isref) p->pack = 1;
                }
                p->d = d->elems[i] = RCC_newdecl(S, RCC_D_LOCAL, NULL, p->ty);
                p->d->lc = S->x->c.lc;
                p->d->leaffn = S->fnid;
                *pf = p;
                pf = &p->next;
            }
            S->x->c.pidx = old;
            if (S->x->la.a && S->x->la.at < S->x->la.n && S->x->la.a[S->x->la.at].k == RCC_A_PACK && RCC_xhasautotok(st, e)) S->x->la.at++;
            if (!n) { RCC_Tok *q; for (q = st; q < e && q->k != RCC_T_ELLIPSIS; q++) {} for (; q < e && q->k != RCC_T_ID; q++) {} if (q < e) y = q->u.id; }
            RCC_xseek(S, e);
            if (e[-1].k == RCC_T_ELLIPSIS && (e[-2].k == RCC_T_ELLIPSIS || (e[-2].k == RCC_T_ID && e[-3].k == RCC_T_ELLIPSIS))) *variadic = 1; /* A...... */
            d->nelem = n;
            d->name = y;
            if (y) {
                if (dc->npacks == cap) { RCC_Decl **v = RCC_alloc(S, &S->perm, (size_t)(cap + 4) * sizeof *v); if (cap) memcpy(v, dc->packs, (size_t)cap * sizeof *v); dc->packs = v; cap += 4; }
                dc->packs[dc->npacks++] = d;
                RCC_xbindlocal(S, d);
                S->x->c.npack++;
            }
        } else {
            p = RCC_xparam(S, &pk);
            if (p->ty == RCC_VOID_T(S) && !p->name && !dc->parms && S->tok.k == ')') { /* the same as (void), but not for a template parameter */
                RCC_Look l;
                if (st->k != RCC_T_ID || !RCC_xlookup(S, st->u.id, &l) || !l.d || !l.d->sc || l.d->sc->kind != RCC_S_TPARM) break;
            }
            if (p->ty->kind == RCC_VOID) RCC_error(S, p->loc, "parameter has type void");
            p->d = RCC_newdecl(S, RCC_D_LOCAL, p->name, p->ty);
            p->d->leaffn = S->fnid;
            RCC_xbindlocal(S, p->d);
            *pf = p;
            pf = &p->next;
            if (S->tok.k == RCC_T_ELLIPSIS) { *variadic = 1; RCC_next(S); break; }
        }
        if (S->tok.k == '=') { /* the default argument is parsed where it is used */
            RCC_next(S);
            if (n < 0) p->def = RCC_POS(S);
            RCC_xseek(S, RCC_xelemend(S, RCC_POS(S)));
            if (RCC_POS(S)[-1].k == RCC_T_ELLIPSIS) *variadic = 1; /* int = 0... */
        }
        if (S->tok.k != ')') RCC_expect(S, ',');
    }
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ')');
}

/* Could the '(' here start the parameters of a function, rather than an initializer? */
static int RCC_xisparams(RCC_State *S, const RCC_Id *id) {
    RCC_Tok *p = RCC_POS(S);
    int qual = id->qual;
    RCC_Decl *d;
    RCC_Soft s;
    volatile int ok = 0;
    RCC_La la = S->x->la;
    if (p[1].k == ')' || p[1].k == RCC_T_ELLIPSIS || (p[1].k == RCC_K_this && (p[2].k == RCC_T_ID || p[2].k == RCC_T_SCOPE || p[2].k >= RCC_T_KW))) return 1;
    if (!S->x->c.local && ((S->x->c.sc->kind == RCC_S_CLASS && !qual) || (S->std >= 2020 && qual && id->l.in && id->l.fn))) return 1;
    if (p[1].k == RCC_T_ID && (d = RCC_xlocal(S, p[1].u.id)) != NULL && d->kind == RCC_D_PACK && !d->tmplt) return 0;
    RCC_next(S);
    if (p[1].k == RCC_T_ID && p[2].k == RCC_T_ELLIPSIS && p[1].u.id->decl && p[1].u.id->decl->kind == RCC_D_PACK && p[1].u.id->decl->val) { RCC_xseek(S, p); return 0; }
    { RCC_Tok *e; if (RCC_xparampack(S, &e) >= 0) { RCC_xseek(S, p); return e[-1].k != RCC_T_ELLIPSIS || e[-2].k != ')'; } } /* f(args)... is not a parameter */
    if (RCC_xistype(S) || (S->tok.k == '[' && RCC_LA(S, 1) == '[')) {
        if (S->x->c.dep) ok = 1;
        else if (RCC_TRY(S, s)) {
            int pk;
            RCC_xparam(S, &pk);
            ok = S->tok.k == ',' || S->tok.k == ')' || S->tok.k == '=' || S->tok.k == RCC_T_ELLIPSIS;
            while (ok && S->tok.k == ',') {
                RCC_Tok *e;
                RCC_next(S);
                if (RCC_xparampack(S, &e) >= 0) { RCC_xseek(S, e); continue; }
                ok = S->tok.k == RCC_T_ELLIPSIS || S->tok.k == '[' || RCC_xistype(S);
                if (!ok || S->tok.k == RCC_T_ELLIPSIS) break;
                RCC_xparam(S, &pk);
                ok = S->tok.k == ',' || S->tok.k == ')' || S->tok.k == '=' || S->tok.k == RCC_T_ELLIPSIS;
            }
            RCC_xsoftout(S, &s, 0);
        } else { RCC_xsoftout(S, &s, 1); ok = 0; }
    }
    RCC_xseek(S, p);
    S->x->la = la;
    return ok;
}

/* What may follow a declarator name: parameters and array bounds. */
static RCC_Type *RCC_xsuffix(RCC_State *S, RCC_Type *t, RCC_Dcl *dc, RCC_Decl *a, int top) {
    if (S->tok.k == '(' && dc->id.sp != 201 && (!top || !dc->id.y || dc->id.sp || (S->x->lamparm && dc->id.y == S->x->y_call) || RCC_xisparams(S, &dc->id))) {
        int variadic, fq = 0, noexc = 0, base = S->nscope;
        RCC_Dcl in, *d = top ? dc : &in;
        RCC_Cx save = S->x->c;
        RCC_Tok *nx = NULL;
        RCC_Targ *dnx = NULL;
        RCC_Scp *sc = S->x->c.sc;
        RCC_Lctx *stk = S->x->c.lstk;
        RCC_La la = S->x->la;
        if (!top || !la.armed) memset(&S->x->la, 0, sizeof la); /* another function than the one meant */
        S->x->la.armed = 0;
        if (d == &in) memset(&in, 0, sizeof in);
        else dc->isfn = 1;
        S->level++;
        RCC_xnewlctx(S, S->x->c.lc);
        RCC_next(S);
        RCC_xparams(S, d, &variadic);
        if (!S->x->la.a && S->x->la.at) { d->nauto = S->x->la.at; d->autos = S->x->la.p; }
        S->x->la = la;
        S->x->la.armed = 0;
        for (;; RCC_next(S)) {
            if (S->tok.k == RCC_K_const) fq |= RCC_CONST;
            else if (S->tok.k == RCC_K_volatile) fq |= RCC_VOLATILE;
            else if ((S->tok.k == '&' || S->tok.k == RCC_T_LAND) && (RCC_XSINCE(S->tok.loc, 2011, "a reference qualifier"), 0)) {}
            else if (S->tok.k == '&') fq |= 4;
            else if (S->tok.k == RCC_T_LAND) fq |= 8;
            else if (S->tok.k == RCC_K_mutable && top && S->x->lamparm) a->mut = 1;
            else if (S->tok.k == RCC_K_static && top && S->x->lamparm) { RCC_XSINCE(S->tok.loc, 2023, "a static lambda expression"); a->is_static = 1; }
            else if (S->tok.k == RCC_K_consteval && S->x->lamparm) a->imm = a->cexpr = 1;
            else if (S->tok.k != RCC_K_constexpr || !S->x->lamparm) break;
        }
        if (top && dc->xobj && a) a->is_static = 1;
        if (top && dc->member && sc->kind == RCC_S_CLASS) S->x->c.thisty = a && (a->is_static || a->isfriend) ? NULL : RCC_xqual(S, sc->cls->ty, fq & 3);
        RCC_xattrs(S, a);
        if (S->tok.k == RCC_K_noexcept) {
            RCC_next(S);
            noexc = 1;
            if (S->tok.k == '(') {
                if (top && (dc->id.y || dc->id.sp)) { if (!S->x->c.dep) nx = RCC_POS(S) + 1; noexc = 0; RCC_xskip(S); }
                else {
                    RCC_Targ g;
                    RCC_Node *n;
                    RCC_Tok *st;
                    RCC_next(S);
                    st = RCC_POS(S);
                    RCC_xpushfn(S);
                    RCC_xevalfn(S);
                    n = RCC_xexpr(S);
                    if (RCC_xisdep(n)) { dnx = RCC_alloc(S, &S->perm, sizeof *dnx); *dnx = RCC_xdepexpr(S, n, st, RCC_POS(S)); noexc = 0; }
                    else if (!RCC_xconstant(S, RCC_xbool(S, n), S->x->t_bool, &g)) RCC_error(S, st->loc, "noexcept operand is not constant");
                    else noexc = g.v != 0;
                    RCC_xdropfn(S);
                    RCC_xpopfn(S);
                    RCC_expect(S, ')');
                }
            }
        } else if (S->tok.k == RCC_K_throw) {
            noexc = RCC_LA(S, 2) == ')';
            RCC_xuntil(S, S->tok.loc, noexc ? 2017 : 2014, noexc, "an exception specification");
            RCC_next(S);
            RCC_xskip(S);
        }
        RCC_xattrs(S, a);
        if (S->tok.k == RCC_T_ARROW) {
            RCC_next(S);
            RCC_XSINCE(S->tok.loc, 2011, "a trailing return type");
            if (t->xk != RCC_XK_AUTO) RCC_error(S, S->tok.loc, "a trailing return type needs 'auto'");
            { int gt = S->x->c.nogt; S->x->trail = 1; t = RCC_xtypeid(S); S->x->c.nogt = (uint8_t)gt; }
        }
        if (top && S->tok.k == RCC_K_requires) dc->req = RCC_xreqclause(S);
        if (top) {
            for (; S->tok.k == RCC_T_ID; RCC_next(S)) {
                if (S->tok.u.id == S->x->y_override || S->tok.u.id == S->x->y_final) RCC_XSINCE(S->tok.loc, 2011, "'override' or 'final'");
                if (S->tok.u.id == S->x->y_override) dc->ovr = 1;
                else if (S->tok.u.id == S->x->y_final) dc->final_ = 1;
                else break;
            }
            if (RCC_xconhere(S, RCC_POS(S))) { dc->con = RCC_POS(S); RCC_xconskip(S); }
            dc->nx = nx;
        }
        RCC_xpoplctx(S, stk);
        RCC_unbind(S, base);
        S->level--;
        save.throws = S->x->c.throws;
        save.nogt = S->x->c.nogt;
        S->x->c = save;
        S->x->serial++;
        if (t->kind == RCC_ARRAY || (t->kind == RCC_FUNC && !t->dep)) RCC_error(S, S->tok.loc, "function returning a function or array");
        if (!RCC_xisclass(t) && !t->ref && !t->dep) t = t->uq;
        t = RCC_xfunc(S, t, d->parms, variadic, fq, noexc);
        if (dnx) t = RCC_xgroupfn(S, t, dnx);
        return t;
    }
    if (S->tok.k == '[' && RCC_LA(S, 1) != '[') {
        int64_t len = -1;
        RCC_Targ *dep = NULL;
        uint32_t loc = S->tok.loc;
        RCC_next(S);
        if (S->tok.k != ']') {
            RCC_Targ g;
            RCC_Node *n;
            RCC_Tok *st = RCC_POS(S);
            RCC_xpushfn(S);
            RCC_xevalfn(S);
            n = RCC_xexpr(S);
            if (RCC_xisdep(n)) { dep = RCC_alloc(S, &S->perm, sizeof *dep); *dep = RCC_xdepexpr(S, n, st, RCC_POS(S)); }
            else if (!RCC_xconstant(S, RCC_xconvert(S, n, S->t_size, RCC_I_DIRECT, "array size"), S->t_size, &g)) RCC_error(S, loc, "array size is not constant");
            else len = g.v;
            RCC_xdropfn(S);
            RCC_xpopfn(S);
            if (len < -1 || (len == -1 && !dep)) RCC_error(S, loc, "array size is negative");
        }
        RCC_expect(S, ']');
        if (S->tok.k == '[' && RCC_LA(S, 1) == '[') RCC_xattrs(S, a);
        if (S->tok.k != '(') t = RCC_xsuffix(S, t, dc, a, 0); /* int a[](1, 2) */
        if (t->ref || t->kind == RCC_VOID || (t->kind == RCC_FUNC && !t->dep)) RCC_error(S, loc, "array of an invalid element type");
        return RCC_xarray(S, t, len, dep);
    }
    return t;
}

/* X::* : at the start of a pointer to member? Returns the token after it. */
static RCC_Tok *RCC_xmemptrtok(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S), *q;
    if (p->k == RCC_T_SCOPE) p++;
    while (p->k == RCC_T_ID) {
        p++;
        if (p->k == '<') { q = RCC_xangle(p); if (!q) return NULL; p = q; }
        if (p->k != RCC_T_SCOPE) return NULL;
        p++;
        if (p->k == RCC_K_template) p++;
        if (p->k == '*') return p + 1;
    }
    return NULL;
}

/* Pointer and reference operators. */
static RCC_Type *RCC_xptrops(RCC_State *S, RCC_Type *t, RCC_Decl *a) {
    for (;;) {
        int k = S->tok.k, q = 0;
        RCC_Tok *e;
        if (k == '*') {
            if (t->ref) RCC_error(S, S->tok.loc, "pointer to a reference");
            RCC_next(S);
            t = RCC_xptr(S, t);
        } else if (k == '&' || k == RCC_T_LAND) {
            if (t->kind == RCC_VOID) RCC_error(S, S->tok.loc, "reference to void");
            if (k == RCC_T_LAND) RCC_XSINCE(S->tok.loc, 2011, "an rvalue reference");
            RCC_next(S);
            t = RCC_xref(S, t, k == '&' ? 1 : 2);
        } else if ((k == RCC_T_ID || k == RCC_T_SCOPE) && (e = RCC_xmemptrtok(S)) != NULL) {
            RCC_Id id;
            RCC_Tok save = e[-2];
            RCC_Type *c;
            e[-2].k = ';'; /* the class name ends before the last "::" */
            if (!RCC_xid(S, &id, 0, NULL, NULL) || (!id.ty && !id.dep)) { e[-2] = save; RCC_error(S, save.loc, "expected a class name before '::*'"); }
            e[-2] = save;
            S->x->idc.at = NULL;
            c = id.ty ? id.ty : RCC_xdepname(S, id.q, id.y, id.args, id.nargs);
            if (!c->dep && !RCC_xisclass(c)) RCC_error(S, save.loc, "'%s' is not a class", RCC_xtystr(S, c));
            if (t->ref || t->kind == RCC_VOID) RCC_error(S, save.loc, "invalid pointer to member");
            RCC_xseek(S, e);
            t = RCC_xmemptr(S, c, t);
        } else return t;
        for (;;) {
            if (RCC_accept(S, RCC_K_const)) q |= RCC_CONST;
            else if (RCC_accept(S, RCC_K_volatile)) q |= RCC_VOLATILE;
            else if (S->tok.k == RCC_K___attribute__ || (S->tok.k == '[' && RCC_LA(S, 1) == '[')) RCC_xattrs(S, a);
            else if (!RCC_accept(S, RCC_K_restrict)) break;
        }
        if (q) t = RCC_xqual(S, t, q);
    }
}

/* The type of a conversion function: no parentheses or arrays. */
static RCC_Type *RCC_xconvtype(RCC_State *S) { RCC_Type *t = RCC_xdeclspec(S, NULL); return RCC_xptrops(S, t, NULL); }

static void RCC_xdeclarator1(RCC_State *S, RCC_Type *t, RCC_Dcl *dc, RCC_Decl *a) {
    int trail = S->x->trail;
    int k, sup;
    RCC_Scp *old = S->x->c.sc;
    int base = S->nscope;
    RCC_Lctx *stk = S->x->c.lstk, *lc = S->x->c.lc;
    RCC_xattrs(S, a);
    if (t) t = RCC_xptrops(S, t, a);
    if (S->tok.k == RCC_T_ELLIPSIS && (RCC_LA(S, 1) == RCC_T_ID || RCC_LA(S, 1) == ')' || RCC_LA(S, 1) == ',' || RCC_LA(S, 1) == '[' || RCC_LA(S, 1) == '=' || RCC_LA(S, 1) == '>' || RCC_LA(S, 1) == RCC_T_ELLIPSIS)) {
        if (!(RCC_LA(S, 1) == ')' && !S->x->c.npack && !(t && t->dep))) { dc->pack = 1; RCC_next(S); }
    }
    k = S->tok.k;
    if (k == '(' && t) { /* a declarator in parentheses, or the parameters of an abstract one? */
        int n = RCC_LA(S, 1), in = n == '*' || n == '&' || n == RCC_T_LAND || n == '(' || (n == '[' && RCC_LA(S, 2) != '[') || n == RCC_T_ELLIPSIS || n == RCC_K___attribute__ || n == RCC_K_operator;
        RCC_Tok *p = RCC_POS(S), *e;
        if (n == RCC_T_ELLIPSIS && RCC_LA(S, 2) == ')') in = 0;
        if (n == '(' && RCC_LA(S, 2) == ')') in = 0;
        if (n == RCC_T_ID || n == RCC_T_SCOPE) {
            RCC_Tok *end;
            RCC_next(S);
            in = RCC_xparampack(S, &end) < 0 && (RCC_xmemptrtok(S) != NULL || !RCC_xistype(S));
            RCC_xseek(S, p);
        }
        if (in) { /* what follows the ')' applies to the type first */
            RCC_Dcl d2;
            RCC_xskip(S);
            memset(&d2, 0, sizeof d2);
            d2.member = dc->member;
            if (n == RCC_T_ID && p[2].k == ')') d2.id.y = p[1].u.id;
            t = RCC_xsuffix(S, t, &d2, a, d2.member || S->tok.k == '(' ? 1 : 0);
            e = RCC_POS(S);
            RCC_xseek(S, p + 1);
            RCC_xdeclarator1(S, t, dc, a);
            if (S->tok.k != ')') RCC_expect(S, ')');
            if (dc->ty == t) { /* only parentheses around the name: "int (f)(int)" */
                dc->isfn = d2.isfn; dc->parms = d2.parms; dc->packs = d2.packs; dc->npacks = d2.npacks; dc->nx = d2.nx; dc->ovr |= d2.ovr; dc->final_ |= d2.final_;
            }
            RCC_xseek(S, e);
            return;
        }
    }
    dc->loc = S->tok.loc;
    if (k == RCC_T_ID && trail && (S->tok.u.id == S->x->y_override || S->tok.u.id == S->x->y_final || RCC_xconhere(S, RCC_POS(S)))) k = 0; /* -> int override */
    if (k == RCC_T_ID && RCC_LA(S, 1) != RCC_T_SCOPE && RCC_LA(S, 1) != '<') {
        dc->id.y = S->tok.u.id;
        dc->id.loc = S->tok.loc;
        RCC_next(S);
        if (S->tok.k == RCC_K__Alignas || (S->tok.k == '[' && RCC_LA(S, 1) == '[')) RCC_xattrs(S, a);
        if (!t) { /* a constructor, or a deduction guide */
            RCC_Scp *s = old;
            while (s->kind == RCC_S_TPARM && !s->infn && s->up) s = s->up;
            if (s->kind == RCC_S_CLASS && s->cls->d->name == dc->id.y) { dc->id.sp = RCC_SP_CTOR; dc->id.y = S->x->y_ctor; }
            else dc->id.sp = 200;
        }
    } else if (k == RCC_T_ID || k == RCC_T_SCOPE || k == RCC_K_operator || k == '~') {
        if (k == RCC_K_operator || k == '~') {
            dc->id.loc = S->tok.loc;
            RCC_next(S);
            if (k == '~') { dc->id.sp = RCC_SP_DTOR; dc->id.y = S->x->y_dtor; RCC_next(S); if (S->tok.k == '<') RCC_xseek(S, RCC_xangle(RCC_POS(S))); }
            else {
                dc->id.y = RCC_xoperator(S, &dc->id);
                if (S->tok.k == '<' && RCC_xangle(RCC_POS(S))) { RCC_xtargs(S, NULL, &dc->id.args, &dc->id.nargs); dc->id.hasargs = 1; }
            }
        } else if (!RCC_xid(S, &dc->id, RCC_ID_DECL, NULL, NULL)) RCC_error(S, S->tok.loc, "expected a name");
        if (S->tok.k == '[' && RCC_LA(S, 1) == '[') RCC_xattrs(S, a);
        if (dc->id.qual && dc->id.sc) { /* parameters are looked up in the class */
            S->x->c.sc = dc->id.sc;
            S->x->serial++;
            RCC_xbindscope(S, dc->id.sc);
            if (dc->id.sc->kind == RCC_S_CLASS && !(a && a->isfriend)) dc->member = 1;
        }
    }
    sup = S->tok.k;
    (void)sup;
    if (dc->id.sp == RCC_SP_CONV) t = dc->id.conv;
    if (dc->id.sp == 200 && !t) t = S->x->t_auto;
    if (dc->id.sp == RCC_SP_CTOR || dc->id.sp == RCC_SP_DTOR) t = RCC_VOID_T(S);
    if (!t) RCC_error(S, dc->loc, "expected a type");
    dc->ty = RCC_xsuffix(S, t, dc, a, 1);
    if (S->x->c.sc != old) {
        RCC_xpoplctx(S, stk);
        RCC_unbind(S, base);
        S->x->c.lc = lc;
        S->x->c.sc = old;
        S->x->serial++;
    }
}

static void RCC_xdeclarator(RCC_State *S, RCC_Type *t, RCC_Dcl *dc, RCC_Decl *a) {
    int member = !S->x->c.local && S->x->c.sc->kind == RCC_S_CLASS;
    memset(dc, 0, sizeof *dc);
    dc->member = (uint8_t)member;
    RCC_xdeclarator1(S, t, dc, a);
    if (a && a->vecsize && a->kind < 100) { dc->ty = RCC_xvecof(S, dc->ty, a->vecsize, dc->loc); a->vecsize = 0; }
}

static RCC_Type *RCC_xtypeid(RCC_State *S) {
    RCC_Dcl dc;
    int trail = S->x->trail;
    RCC_Type *t;
    S->x->trail = 0;
    t = RCC_xdeclspec(S, NULL);
    S->x->trail = trail;
    RCC_xdeclarator(S, t, &dc, NULL);
    S->x->trail = 0;
    if (dc.id.y) RCC_error(S, dc.loc, "unexpected name '%s'", dc.id.y->name);
    if (dc.pack) { RCC_xseek(S, RCC_POS(S) - 1); while (S->tok.k != RCC_T_ELLIPSIS) RCC_xseek(S, RCC_POS(S) - 1); }
    return dc.ty;
}

/* The type after "new": the first array bound may be any expression. */
static RCC_Type *RCC_xnewtypeid(RCC_State *S, RCC_Node **cnt) {
    RCC_Type *t = RCC_xdeclspec(S, NULL);
    RCC_Dcl dc;
    t = RCC_xptrops(S, t, NULL);
    if (S->tok.k == '[' && RCC_LA(S, 1) != ']') {
        int gt = S->x->c.nogt;
        RCC_next(S);
        S->x->c.nogt = 0;
        *cnt = RCC_xexpr(S);
        S->x->c.nogt = (uint8_t)gt;
        RCC_expect(S, ']');
        RCC_xattrs(S, NULL);
    }
    memset(&dc, 0, sizeof dc);
    dc.id.sp = 201; /* only array bounds */
    if (S->tok.k == '[') t = RCC_xsuffix(S, t, &dc, NULL, 0);
    return t;
}

/* ---- auto ---- */

static int RCC_xhasauto(const RCC_Type *t) {
    for (;; t = t->base) {
        if (t->xk == RCC_XK_AUTO || t->xk == RCC_XK_DECLAUTO) return 1;
        if (t->kind == RCC_FUNC || t->xk == RCC_XK_MEMPTR || t->kind == RCC_PTR || t->kind == RCC_ARRAY) { if (!t->base) return 0; continue; }
        return 0;
    }
}

static RCC_Type *RCC_xsubstauto(RCC_State *S, RCC_Type *t, RCC_Type *by) {
    RCC_Type *b;
    if (t->xk == RCC_XK_AUTO || t->xk == RCC_XK_DECLAUTO) return RCC_xqual(S, by, t->quals);
    if (!RCC_xhasauto(t)) return t;
    b = RCC_xsubstauto(S, t->base, by);
    if (t->ref) return RCC_xref(S, b, t->ref);
    if (t->xk == RCC_XK_MEMPTR) return RCC_xqual(S, RCC_xmemptr(S, t->cls, b), t->quals);
    if (t->kind == RCC_PTR) return RCC_xqual(S, RCC_xptr(S, b), t->quals);
    if (t->kind == RCC_ARRAY) return RCC_xarray(S, b, t->len, NULL);
    if (t->kind == RCC_FUNC) return RCC_xfunc(S, b, t->params, t->variadic, t->fq, t->scoped);
    return t;
}

static RCC_Type *RCC_xdeduceauto(RCC_State *S, RCC_Type *t, RCC_Node *n, uint32_t loc) {
    RCC_Type *r = RCC_xautotype(S, t, n, loc);
    if (S->x->nconcept) RCC_xcheckauto(S, t, r, loc);
    return r;
}

/* The type that auto in t gets from the initializer n. */
static RCC_Type *RCC_xautotype(RCC_State *S, RCC_Type *t, RCC_Node *n, uint32_t loc) {
    RCC_Type *p, *a;
    RCC_Targ g;
    if (t->xk == RCC_XK_DECLAUTO) {
        int vc;
        if (n->op == RCC_N_XOVL) n = RCC_xrval(S, n);
        vc = RCC_xvc(n);
        if (!n->paren && n->op == RCC_N_VAR) return n->u.d->ty;
        if (!n->paren && n->op == RCC_N_DEREF && n->sub2 == 1 && n->a->op == RCC_N_VAR && n->a->u.d->ty->ref) return n->a->u.d->kind == RCC_D_LOCAL && n->a->u.d->bind ? n->a->u.d->bind->ty : n->a->u.d->ty;
        if (!n->paren && n->op == RCC_N_MEMBER) return n->u.fld->ty;
        return vc ? RCC_xref(S, n->ty, vc) : RCC_xisclass(n->ty) ? n->ty : n->ty->uq;
    }
    if (n->op == RCC_N_XBRACE) { /* = {a, b}: std::initializer_list */
        RCC_Look l;
        RCC_Targ *v = RCC_alloc(S, &S->perm, sizeof *v);
        if (!n->b) RCC_error(S, loc, "cannot deduce a type from '{}'");
        if (!RCC_xlookin(S, S->x->std, RCC_intern(S, "initializer_list"), &l) || !l.tag) RCC_error(S, loc, "std::initializer_list is not declared");
        v->k = RCC_A_TYPE;
        v->ty = RCC_xdecayty(S, RCC_xrval(S, n->b)->ty);
        return RCC_xsubstauto(S, t, S->x->autogot = RCC_xspecialize(S, l.tag, v, 1, loc));
    }
    if (n->op == RCC_N_XOVL) { n = RCC_xrval(S, n); if (t->ref) n = n->a; }
    a = n->ty;
    p = t;
    if (p->ref) {
        if (p->ref == 2 && p->base->xk == RCC_XK_AUTO && !p->base->quals && RCC_xvc(n) == 1) return RCC_xref(S, a, 1);
        p = p->base;
        if (RCC_xcv(p)) a = RCC_xqualto(S, a, RCC_xcv(a) & ~RCC_xcv(p)), p = RCC_xqualto(S, p, 0);
    } else {
        a = RCC_xdecayty(S, a);
        p = p->kind == RCC_ARRAY ? p : p->uq;
        a = RCC_xaddcv(S, p, a);
    }
    memset(&g, 0, sizeof g);
    if (a->kind == RCC_VOID) RCC_error(S, loc, "variable has type void");
    if (!RCC_xunify(S, p, a, &g, 1) || !g.k) RCC_error(S, loc, "cannot deduce '%s' from '%s'", RCC_xtystr(S, t), RCC_xtystr(S, n->ty));
    return RCC_xsubstauto(S, t, S->x->autogot = g.ty);
}

/* ---- functions ---- */

/* Do two function types take the same parameters? */
static int RCC_xsamesig(const RCC_Type *a, const RCC_Type *b, int fq) {
    const RCC_Field *p = a->params, *q = b->params;
    if (a->variadic != b->variadic || (fq && a->fq != b->fq)) return 0;
    for (; p && q; p = p->next, q = q->next) if (p->ty != q->ty || p->pack != q->pack) return 0;
    return !p && !q;
}

/* Fills in d from the declarator. */
static void RCC_xfillfn(RCC_State *S, RCC_Decl *d, RCC_Dcl *dc, const RCC_Decl *a) {
    RCC_Field *p, *q;
    (void)S;
    if (!d->parms || ((dc->parms || dc->npacks) && !d->btok)) {
        RCC_Field *th = d->meth && d->parms ? d->parms : NULL;
        for (p = dc->parms, q = th ? th->next : d->parms; p && q; p = p->next, q = q->next) if (!p->def) p->def = q->def, p->npack = q->npack;
        if (th) th->next = dc->parms;
        else d->parms = dc->parms;
        if (dc->npacks || !d->nelem) { d->elems = dc->packs; d->nelem = dc->npacks; }
    } else for (p = dc->parms, q = d->meth ? d->parms->next : d->parms; p && q; p = p->next, q = q->next) if (p->def && !q->def) q->def = p->def;
    if (dc->nx) d->nxtok = dc->nx;
    if (dc->req) d->reqtok = dc->req;
    if (dc->con) {
        if (d->loc != dc->loc && !S->x->expl && !(d->sc->cls && d->sc->cls->intmpl) && !RCC_xsamepre(S, d->contok, dc->con)) RCC_error(S, dc->loc, "'%s' was declared with other contracts, or with none", RCC_xdeclstr(S, d));
        if (d->virt || a->virt || dc->ovr) RCC_error(S, dc->loc, "contracts on a virtual function");
        d->contok = dc->con;
        d->conparms = dc->parms;
    }
    if (dc->xobj && !d->sc->cls) RCC_error(S, dc->loc, "'this' in front of a parameter of a function that is not a member");
    if (dc->xobj) d->xobj = 1;
    else if (d->stat && (d->name == S->x->y_call || d->name == S->x->y_index) && !d->sc->cls->lambda) RCC_XSINCE(dc->loc, 2023, "a static operator () or []");
    if (S->x->mods && !(d->defined & 1)) d->foreign = (uint8_t)RCC_xforeign(S);
    if (a->is_inline) d->is_inline = 1;
    if (a->gnu_inline && a->is_inline && a->is_extern) d->extinst = 1; /* only for inlining: the real one is in a library */
    if (a->cexpr) d->cexpr = d->is_inline = 1;
    if (a->imm) d->imm = 1;
    if (a->expl) d->expl = 1;
    if (a->asmname) d->asmname = a->asmname;
    if (a->align > d->align) d->align = a->align;
    d->forced |= a->forced;
    d->noinl |= a->noinl;
    d->hidden |= a->hidden;
    if (a->tags) d->tags = a->tags;
    d->ctor |= a->ctor;
    d->dtor |= a->dtor;
    d->dllexport |= a->dllexport;
    d->dllimport |= a->dllimport;
    if (a->weak) d->weak = 2; /* as opposed to what C++ allows in several files */
    if (a->alias) d->alias = a->alias;
    d->defined |= a->defined & 2;
}

/* The first parameter of a member function. */
static void RCC_xaddthis(RCC_State *S, RCC_Decl *d, RCC_Cls *c) {
    RCC_Field *p = RCC_alloc(S, &S->perm, sizeof *p);
    p->bitw = -1;
    p->name = NULL;
    p->ty = RCC_xptr(S, RCC_xqual(S, c->ty, d->ty->fq & 3));
    p->next = d->parms;
    p->d = RCC_newdecl(S, RCC_D_LOCAL, S->x->y_this, p->ty);
    p->d->sp = 100; /* never null */
    d->parms = p;
}

/* Declares a function in scope sc, or finds its earlier declaration. */
static RCC_Decl *RCC_xdeclfn(RCC_State *S, RCC_Scp *sc, RCC_Dcl *dc, RCC_Decl *a, int visible) {
    RCC_Name *n = RCC_xentry(S, sc, dc->id.y, 1), *h = NULL;
    RCC_Fl *f;
    RCC_Decl *d;
    RCC_Cls *c = sc->kind == RCC_S_CLASS ? sc->cls : NULL;
    int linkc = S->x->linkc;
    RCC_Decl *pick = NULL;
    RCC_Fl **pf;
    if (c && dc->id.qual) RCC_xcomplete(S, c->ty);
    if (c && !dc->id.qual) /* replaces an inherited constructor */
        for (pf = &n->fn; *pf; ) {
            d = (*pf)->d;
            if (d->inherit && d->ty && !d->tm && RCC_xsamesig(d->ty, dc->ty, 1)) *pf = (*pf)->next;
            else pf = &(*pf)->next;
        }
    if (S->x->expl && c && c->intmpl && dc->id.qual && !dc->req) /* template<> void A<int>::f(): the function that a call would choose */
        for (f = n->fn; f; f = f->next) {
            d = f->d;
            if (!d->tm && d->ty && !d->from && d->sc == sc && RCC_xsamesig(d->ty, dc->ty, 1) && RCC_xreqok(S, d) && (!pick || RCC_xconcmp(S, NULL, d, NULL, pick) > 0)) pick = d;
        }
    if (visible && !c && sc->fsc) { /* only a friend declaration has named it so far: from now on, lookup finds it */
        h = RCC_xentry(S, sc->fsc, dc->id.y, 0);
        for (f = h ? h->fn : NULL; f; f = f->next) {
            d = f->d;
            if (d->implicit != 2 || d->tm || !d->ty || d->from || d->sc != sc || !RCC_xsamesig(d->ty, dc->ty, 1) || ((d->reqtok || dc->req) && !RCC_xsamereq(d->reqtok, NULL, dc->req, NULL))) continue;
            if (!pick || d->btok) pick = d;
        }
        if (pick) RCC_xaddname(S, sc, pick, dc->id.y);
        pick = NULL;
    }
    /* A friend is also the one that another class has declared before. */
    for (f = n->fn; f || (!visible && !c && !dc->req && !h && sc->fsc && (h = RCC_xentry(S, sc->fsc, dc->id.y, 0)) && (f = h->fn)); f = f->next) {
        d = f->d;
        if (d->tm || !d->ty || d->from || (h && !visible && (d->reqtok || d->sc != sc))) continue;
        if (c && d->sc != sc) continue;
        if (pick ? d != pick : (d->reqtok || dc->req) && !RCC_xsamereq(d->reqtok, NULL, dc->req, NULL)) continue;
        if (RCC_xsamesig(d->ty, dc->ty, 1) || (d->linkc && linkc && d->sc != sc)) {
            if (dc->id.sp == RCC_SP_CONV && d->ty->base != dc->ty->base) continue;
            if (d->ty->base != dc->ty->base && !d->autoret && !RCC_xhasauto(dc->ty->base) && !d->linkc) RCC_error(S, dc->loc, "'%s' is already declared with another return type", RCC_xdeclstr(S, d));
            if (c && !dc->id.qual) RCC_error(S, dc->loc, "'%s' cannot be declared again", RCC_xdeclstr(S, d));
            if (S->x->expl && c && c->intmpl && dc->id.qual && d->oml < 2) { /* template<> void A<int>::f(): the general body no longer counts, and it may be defined elsewhere */
                d->oml = 1;
                d->btok = NULL;
                d->nxtok = d->contok = NULL;
                d->defined &= ~1;
                d->is_inline = d->dflt = d->del = 0;
            }
            RCC_xagain(S, d, d->loc, d->parms);
            RCC_xagain(S, d, dc->loc, dc->parms);
            RCC_xfillfn(S, d, dc, a);
            if (d->implicit == 2 && visible) d->implicit = 0;
            return d;
        }
    }
    if (dc->id.qual && visible) RCC_error(S, dc->loc, "no declaration in '%s' matches '%s'", sc->name ? sc->name->name : "the scope", dc->id.y->name);
    d = RCC_xnewdecl(S, RCC_D_FUNC, dc->id.y, dc->ty);
    d->loc = dc->loc;
    d->sc = sc;
    d->sp = dc->id.sp;
    if (c) {
        d->meth = !(a->is_static || dc->id.y == S->x->y_new || dc->id.y == S->x->y_newa || dc->id.y == S->x->y_delete || dc->id.y == S->x->y_deletea);
        d->stat = !d->meth;
        if (d->meth) RCC_xaddthis(S, d, c);
    } else d->is_static = a->is_static;
    if (sc->anon) d->is_static = 1;
    { RCC_Scp *s; for (s = sc; s; s = s->up) if (s->anon) d->is_static = 1; }
    if (RCC_xhasauto(dc->ty->base)) { if (!c || !c->lambda) RCC_XSINCE(dc->loc, 2014, "a function whose return type is deduced"); d->autoret = 1; }
    RCC_xfillfn(S, d, dc, a);
    if (!c || d->loc != c->d->loc) RCC_xonlyct(S, d, d->ty, d->loc); /* not for implicit ones */
    if (visible) RCC_xaddname(S, sc, d, dc->id.y);
    else { d->implicit = 2; }
    return d;
}

/* Remembers the body of d, which starts at the current token ('{', ':' or try). */
static void RCC_xsavebody(RCC_State *S, RCC_Decl *d) {
    d->btok = RCC_POS(S);
    d->defined |= 1;
    if (d->cexpr) RCC_xcheckbody(S, d);
    if (S->tok.k == RCC_K_try) RCC_next(S);
    if (S->tok.k == ':') { /* member initializers */
        RCC_Tok *p = RCC_POS(S) + 1;
        for (;;) {
            while (p->k != '(' && p->k != '{') { if (p->k == '<') { p = RCC_xangle(p); if (!p) RCC_error(S, d->loc, "invalid member initializer"); } else if (p->k == RCC_T_EOF) RCC_error(S, d->loc, "invalid member initializer"); else p++; }
            p += p->len + 1;
            if (p->k == RCC_T_ELLIPSIS) p++;
            if (p->k != ',') break;
            p++;
        }
        RCC_xseek(S, p);
    }
    if (S->tok.k != '{') RCC_expect(S, '{');
    RCC_xskip(S);
    while (S->tok.k == RCC_K_catch) { RCC_next(S); RCC_xskip(S); RCC_xskip(S); }
}

/* After the declarator of a function: "= default", "= delete", "= 0", a body, or nothing.
   Returns 1 if it ended with a body. */
static int RCC_xfnrest(RCC_State *S, RCC_Decl *d) {
    if (S->tok.k == '=' ) {
        RCC_next(S);
        if (S->tok.k == RCC_K_default || S->tok.k == RCC_K_delete) RCC_XSINCE(S->tok.loc, 2011, "a defaulted or deleted function");
        if (S->tok.k == RCC_K_default && d->name && RCC_xcmpop(S, d->name)) { RCC_XSINCE(S->tok.loc, 2020, "a defaulted comparison"); d->ck = RCC_CK_CMP; }
        if (S->tok.k == RCC_K_default) { d->dflt = 1; d->defined |= 1; RCC_next(S); }
        else if (S->tok.k == RCC_K_delete) {
            d->del = 1;
            d->defined |= 1;
            RCC_next(S);
            if (S->tok.k == '(') { /* = delete("reason") */
                RCC_Type *t;
                int64_t n;
                RCC_XSINCE(S->tok.loc, 2026, "a reason for '= delete'");
                RCC_next(S);
                RCC_xplainstr(S);
                d->section = RCC_strlit(S, &t, &n);
                d->section = RCC_strn(S, d->section, strlen(d->section));
                RCC_expect(S, ')');
            }
        }
        else if (S->tok.k == RCC_T_NUM) { d->pure = 1; RCC_next(S); }
        else RCC_error(S, S->tok.loc, "invalid function definition");
        return 0;
    }
    if (S->tok.k == '{' || S->tok.k == ':' || S->tok.k == RCC_K_try) {
        if (S->x->expl && d->sc && d->sc->cls && d->sc->cls->intmpl && d->oml < 2) { /* template<> void A<int>::f() {...} */
            d->oml = 2;
            d->btok = NULL;
            d->elems = NULL;
            d->nelem = 0;
            d->ns = NULL;
            if (!d->is_inline) d->extinst = 2;
        }
        if (d->btok || d->del) RCC_xredef(S, d->loc, RCC_xdeclstr(S, d));
        RCC_xsavebody(S, d);
        return 1;
    }
    return 0;
}

/* Must this function be compiled even if nothing here uses it? */
static int RCC_xmustemit(const RCC_Decl *d) {
    if (d->is_static || d->is_inline || d->tm || d->implicit) return (d->defined & 2) != 0 || d->ctor || d->dtor;
    return !d->from && !(d->sc && d->sc->cls && d->sc->cls->intmpl);
}

static void RCC_xqueue(RCC_State *S, RCC_Decl *d) {
    struct RCC_XState *x = S->x;
    if (d->inst & 2) return;
    d->inst |= 2;
    RCC_GROW(S, x->pend, x->npend, x->cpend);
    x->pend[x->npend++] = d;
}

/* Called when generated code or data refers to d. */
static void RCC_xneed(RCC_State *S, RCC_Decl *d) {
    if (!d || d->used) return;
    d->used = 1;
    RCC_xqueue(S, d);
}

static RCC_Fl *RCC_xfl(RCC_State *S, RCC_Decl *d, RCC_Fl *next) { RCC_Fl *f = RCC_alloc(S, &S->perm, sizeof *f); f->d = d; f->next = next; return f; }

/* A function declared outside of a class. */
/* template<> R f(...): does it mean a function template, not a member of a class template? */
static int RCC_xisspec(RCC_State *S, RCC_Scp *sc, const RCC_Dcl *dc) {
    RCC_Look l;
    const RCC_Fl *f;
    int tm = 0;
    memset(&l, 0, sizeof l);
    if (sc->kind == RCC_S_CLASS) RCC_xlookin(S, sc, dc->id.y, &l); else RCC_xnslook(S, sc, dc->id.y, &l, 1);
    for (f = l.fn; f; f = f->next) {
        if (f->d->tm) tm = 1;
        else if (sc->kind == RCC_S_CLASS && RCC_xsamesig(f->d->ty, dc->ty, 1) && (dc->id.sp != RCC_SP_CONV || f->d->ty->base == dc->ty->base)) return 0;
    }
    return tm;
}

static int RCC_xfundecl(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a, int first) {
    RCC_Decl *d;
    RCC_Scp *sc = dc->id.qual && dc->id.sc ? dc->id.sc : S->x->c.sc;
    int body;
    if (S->x->c.local) while (sc->kind != RCC_S_NS) sc = sc->up;
    if (!dc->isfn && dc->ty->kind == RCC_FUNC) { /* through a typedef: make parameters */
        RCC_Field *p, **pf = &dc->parms, *q;
        for (p = dc->ty->params; p; p = p->next) { q = RCC_alloc(S, &S->perm, sizeof *q); *q = *p; q->next = NULL; q->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, q->ty); *pf = q; pf = &q->next; }
    }
    if ((dc->id.hasargs && dc->id.sp != RCC_SP_CTOR) || (S->x->expl && RCC_xisspec(S, sc, dc))) d = RCC_xspecof(S, dc, a);
    else {
        if (sc->kind == RCC_S_NS && dc->id.qual) { RCC_Name *n = RCC_xentry(S, sc, dc->id.y, 0); if (!n) { int i; for (i = 0; i < sc->nuse; i++) if (sc->use[i]->inl && RCC_xentry(S, sc->use[i], dc->id.y, 0)) sc = sc->use[i]; } }
        d = RCC_xdeclfn(S, sc, dc, a, 1);
    }
    if (S->x->c.local) {
        RCC_Decl *b = RCC_alloc(S, &S->perm, sizeof *b);
        RCC_Look *l = RCC_alloc(S, &S->perm, sizeof *l);
        l->fn = RCC_xfl(S, d, NULL);
        l->local = 1;
        b->kind = RCC_D_SET;
        b->name = d->name;
        b->cbuf = (char *)(void *)l;
        b->scope = S->level;
        RCC_xbindlocal(S, b);
        return 0;
    }
    if (first) {
        body = RCC_xfnrest(S, d);
        if (d->alias) { RCC_xqueue(S, d); d->used = 1; }
        if (d->defined & 1 && !d->del && (RCC_xmustemit(d) || (d->oml == 2 && d->extinst == 2))) { d->used = 1; RCC_xqueue(S, d); }
        if (d->dflt && (d->meth || d->ck == RCC_CK_CMP) && !d->inclass && !d->is_inline) { d->used = 1; RCC_xqueue(S, d); }
        return body;
    }
    return 0;
}

/* ---- variables ---- */

/* Parses the initializer of a variable of type *t, which it may complete.
   Returns the value, or NULL if there is nothing to do. */
static RCC_Node *RCC_xparseinit(RCC_State *S, RCC_Type **t, uint32_t loc) {
    RCC_Node *n, *s;
    int k = S->tok.k;
    if (k == '=') {
        RCC_next(S);
        n = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
        if (RCC_xisdep(n) && n->op != RCC_N_XOVL && n->op != RCC_N_XBRACE) return n;
        if ((*t)->xk == RCC_XK_CTAD) *t = RCC_xqual(S, S->x->autogot = RCC_xctad(S, (*t)->td, n->op == RCC_N_XBRACE ? n->b : n, n->op == RCC_N_XBRACE, 0, loc), (*t)->quals);
        if (RCC_xhasauto(*t)) *t = RCC_xdeduceauto(S, *t, n, loc);
        if (n->op == RCC_N_XBRACE) n = RCC_xbraceinit(S, *t, n, RCC_I_LIST, loc);
        else if ((s = (*t)->ref ? NULL : RCC_xstrinit(S, RCC_xuq(S, *t), n)) != NULL) n = s;
        else n = RCC_xconvert(S, n, (*t)->ref ? *t : RCC_xuq(S, *t), 0, "initialization");
    } else if (k == '(' || k == '{') {
        uint32_t ploc = S->x->ploc, at = RCC_POS(S)[S->tok.len].loc;
        if (k == '{') { RCC_XSINCE(S->tok.loc, 2011, "braces around an initial value"); n = RCC_xbraces(S); }
        else { RCC_next(S); n = RCC_xarglist(S, ')'); }
        if ((*t)->xk == RCC_XK_CTAD) *t = RCC_xqual(S, S->x->autogot = RCC_xctad(S, (*t)->td, k == '{' ? n->b : n, k == '{', RCC_I_DIRECT, loc), (*t)->quals);
        if (RCC_xhasauto(*t)) {
            RCC_Node *e = k == '{' ? n->b : n;
            if (!e || e->next) RCC_error(S, loc, "'auto' needs one initializer");
            *t = RCC_xdeduceauto(S, *t, e, loc);
            n = e;
            if (k == '{') k = '(';
        }
        S->x->ploc = at;
        if (k == '{') n = RCC_xbraceinit(S, *t, n, RCC_I_DIRECT | RCC_I_LIST, loc);
        else if (!n) n = RCC_xvalueinit(S, *t, loc); /* a pack without elements */
        else if (!n->next && !(*t)->ref && (s = RCC_xstrinit(S, RCC_xuq(S, *t), n)) != NULL) n = s;
        else n = RCC_xconstruct(S, *t, n, RCC_I_DIRECT, loc);
        S->x->ploc = ploc;
    } else {
        if (RCC_xhasauto(*t) || (*t)->ref) RCC_error(S, loc, "declaration needs an initializer");
        if ((*t)->xk == RCC_XK_INFO) return RCC_xvalueinit(S, RCC_xuq(S, *t), loc); /* the null reflection */
        { const RCC_Type *e = *t; while (e->kind == RCC_ARRAY) e = e->base; if (e->quals & RCC_CONST && !e->dep && !RCC_xisclass(e)) RCC_error(S, loc, "a constant needs an initializer"); }
        if ((*t)->xk == RCC_XK_CTAD) *t = RCC_xctad(S, (*t)->td, NULL, 0, RCC_I_DIRECT, loc);
        return RCC_xdefaultinit(S, RCC_xuq(S, *t), loc);
    }
    if ((*t)->kind == RCC_ARRAY && (*t)->len < 0 && !(*t)->dep) *t = RCC_xarray(S, (*t)->base, n->ty->len, NULL);
    return n;
}

static void RCC_xskipinit(RCC_State *S) { /* to the end of an initializer */
    RCC_Tok *p = RCC_POS(S);
    if (p->k != '=' && p->k != '(' && p->k != '{') return;
    while (p->k != ';' && p->k != ',' && p->k != RCC_T_EOF && p->k != '}' && p->k != ')') {
        if (p->k == '(' || p->k == '[' || p->k == '{') p += p->len;
        else if (p->k == '<') { RCC_Tok *q = RCC_xtargend(S, p); if (q) { p = q; continue; } }
        p++;
    }
    RCC_xseek(S, p);
}

/* A variable at namespace scope, or the definition of a static member. */
static void RCC_xvardecl(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d = NULL;
    RCC_Scp *sc = S->x->c.sc, *s;
    RCC_Type *t = dc->ty;
    RCC_Name *n;
    int def;
    if (a->cexpr) t = RCC_xqual(S, t, RCC_CONST);
    if (dc->id.hasargs && dc->id.l.d && dc->id.l.d->kind == RCC_D_TMPL) { /* a specialization of a variable template */
        RCC_Tmpl *tm = dc->id.l.d->tm;
        RCC_Spec *p = *RCC_xspecslot(S, tm, dc->id.args, dc->id.nargs);
        if (p->d && p->d->defined) RCC_xredef(S, dc->loc, dc->id.y->name);
        d = p->d = RCC_xnewdecl(S, RCC_D_VAR, dc->id.y, t);
        d->sc = tm->sc;
        d->from = tm;
        d->targs = p->args;
        d->ntargs = dc->id.nargs;
    } else if (dc->id.qual) {
        d = dc->id.l.d;
        if (!d || d->kind != RCC_D_VAR) RCC_error(S, dc->loc, "'%s' is not a static member or variable of this scope", dc->id.y ? dc->id.y->name : "");
        sc = d->sc;
        if (S->x->expl && sc && sc->kind == RCC_S_CLASS && sc->cls->intmpl && d->oml < 2) { /* template<> int A<int>::s = 1; or, without a value, only a declaration */
            int init = S->tok.k == '=' || S->tok.k == '(' || S->tok.k == '{';
            d->oml = init ? 2 : 1;
            d->defined &= ~1;
            d->btok = NULL;
            d->cbuf = NULL;
            d->cstate = 0;
            if (!init) return;
        }
    } else {
        n = RCC_xentry(S, sc, dc->id.y, 0);
        if (n && n->d) {
            d = n->d;
            if (d->kind != RCC_D_VAR) RCC_error(S, dc->loc, "'%s' is already declared as something else", dc->id.y->name);
        }
    }
    if (d && d->loc) RCC_xagain(S, d, dc->loc, dc->parms);
    def = S->tok.k == '=' || S->tok.k == '(' || S->tok.k == '{' || !a->is_extern;
    if (!d) {
        d = RCC_xnewdecl(S, RCC_D_VAR, dc->id.y, t);
        d->loc = dc->loc;
        d->is_static = a->is_static || (RCC_xcv(t) == RCC_CONST && !a->is_extern && !a->is_inline && !t->ref && !d->mod);
        for (s = sc; s; s = s->up) if (s->anon) d->is_static = 1;
        RCC_xaddname(S, sc, d, dc->id.y);
    } else if (d->ty != t && !RCC_xhasauto(t)) {
        if (d->ty->kind == RCC_ARRAY && t->kind == RCC_ARRAY && d->ty->base == t->base && (d->ty->len < 0 || t->len < 0)) { if (t->len >= 0) d->ty = t; }
        else RCC_error(S, dc->loc, "'%s' is already declared as '%s'", dc->id.y->name, RCC_xtystr(S, d->ty));
    }
    if (a->is_inline) { RCC_XSINCE(dc->loc, 2017, "an inline variable"); d->inlvar = 1; }
    if (a->cexpr) d->cexpr = 1;
    if (a->imm) d->imm = 1;
    if (a->tls) d->tls = 1;
    if (a->align > d->align) d->align = a->align;
    if (a->asmname) d->asmname = a->asmname;
    if (a->section) d->section = a->section;
    if (a->weak) d->weak = 2;
    if (a->hidden) d->hidden = 1;
    if (a->tags) d->tags = a->tags;
    d->defined |= a->defined & 2;
    if (S->x->mods && !(d->defined & 1)) d->foreign = (uint8_t)RCC_xforeign(S);
    if (!def) return;
    if (d->defined & 1 && !(d->inlvar && dc->id.qual)) RCC_xredef(S, dc->loc, dc->id.y->name);
    if (d->defined & 1) { RCC_xskipinit(S); return; } /* C++17: a redundant definition of a constexpr member */
    d->defined |= 1;
    if (S->tok.k == '=' || S->tok.k == '(' || S->tok.k == '{') d->btok = RCC_POS(S);
    else if (!d->start) d->btok = NULL;
    if (d->loc != dc->loc) RCC_xagain(S, d, d->loc, NULL);
    d->loc = dc->loc;
    if ((d->inlvar || (d->is_static && RCC_xcv(d->ty) & RCC_CONST && !RCC_xhasauto(d->ty) && !d->cexpr)) && !(d->defined & 2) && !RCC_xhasauto(d->ty) && !(d->ty->xk == RCC_XK_CTAD) && !(d->ty->kind == RCC_ARRAY && d->ty->len < 0) && !RCC_xisclass(d->ty)) {
        /* emitted when it is needed, unless making it may have effects: if it calls something */
        RCC_Tok *p = RCC_POS(S), *q = p;
        RCC_xskipinit(S);
        while (q < RCC_POS(S) && !(q->k == '(' && q > p && (q[-1].k == RCC_T_ID || q[-1].k == '>' || q[-1].k == ')' || q[-1].k == '}'))) q++;
        if (q == RCC_POS(S)) return;
        RCC_xseek(S, p);
    }
    RCC_xonlyct(S, d, d->ty, d->loc);
    { RCC_Tok *here = RCC_POS(S), *e = RCC_xstaticvar(S, d); if (e && d->btok == here) RCC_xseek(S, e); else { RCC_xseek(S, here); RCC_xskipinit(S); } }
    RCC_xonlyct(S, d, d->ty, d->loc);
    if (!d->is_static || d->defined & 2) { d->used = 1; RCC_xqueue(S, d); }
    else if (d->inst & 4 || d->cdyn) { d->used = 1; RCC_xqueue(S, d); } /* its initializer has effects */
}

static void RCC_xtypedefs(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d;
    RCC_Type *t = dc->ty;
    if (!S->x->c.local) {
        RCC_Name *n = RCC_xentry(S, S->x->c.sc, dc->id.y, 0);
        if (n && n->tag && n->tag->ty == t) { n->tagexp |= S->x->exporting; return; } /* typedef struct X X; */
        if (n && n->d && n->d->kind == RCC_D_TYPEDEF && n->d->ty == t) { n->dexp |= S->x->exporting; return; }
        if (n && n->d && RCC_isrec(t) && !t->td->name) S->x->merged = 1;
        if (n && (n->d || n->fn) && !(n->d && n->d->kind == RCC_D_TYPEDEF && n->d->ty->dep)) RCC_error(S, dc->loc, "'%s' is already declared", dc->id.y->name);
    }
    if ((RCC_isrec(t) || t->isenum) && t->td && !t->td->name && !t->quals) { t->td->name = dc->id.y; if (t->td->ns && t->isenum) t->td->ns->name = dc->id.y; if (RCC_xclsof(t)) RCC_xclsof(t)->sc->name = dc->id.y; } /* gives an unnamed type its name */
    if (a->mode) t = RCC_modetype(S, t, a->mode);
    if (a->vecsize) t = RCC_xvecof(S, t, a->vecsize, dc->loc);
    d = RCC_xnewdecl(S, RCC_D_TYPEDEF, dc->id.y, t);
    d->loc = dc->loc;
    d->align = a->align;
    RCC_xdeclname1(S, d);
}

/* ---- namespaces ---- */

static void RCC_xadduse(RCC_State *S, RCC_Scp *s, RCC_Scp *u) {
    int i;
    if (s == u) return;
    for (i = 0; i < s->nuse; i++) if (s->use[i] == u) return;
    if (s->nuse == s->cuse) {
        RCC_Scp **v = RCC_alloc(S, &S->perm, (size_t)(s->cuse * 2 + 4) * sizeof *v);
        if (s->nuse) memcpy(v, s->use, (size_t)s->nuse * sizeof *v);
        s->use = v;
        s->cuse = s->cuse * 2 + 4;
    }
    s->use[s->nuse++] = u;
    S->x->serial++;
}

static RCC_Scp *RCC_xnsopen(RCC_State *S, RCC_Sym *y, int inl) {
    RCC_Scp *up = S->x->c.sc, *s;
    RCC_Sym *k = y ? y : RCC_intern(S, " anon");
    RCC_Name *n = RCC_xentry(S, up, k, 0);
    RCC_Decl *d;
    if (n && n->d && n->d->kind == RCC_D_NS) { if (y && RCC_POS(S)[-1].k == ']') RCC_xagain(S, n->d, S->tok.loc, NULL); return n->d->ns; }
    if (y) { /* it may be in an inline namespace */
        RCC_Look l;
        memset(&l, 0, sizeof l);
        RCC_xnslook(S, up, y, &l, 0);
        if (l.d && l.d->kind == RCC_D_NS) return l.d->ns;
    }
    if (n && n->d) RCC_error(S, S->tok.loc, "'%s' is not a namespace", k->name);
    s = RCC_xnewscope(S, RCC_S_NS, up, y);
    s->anon = !y;
    s->inl = (uint8_t)(inl || !y);
    d = RCC_xnewdecl(S, RCC_D_NS, k, NULL);
    d->ns = s;
    s->d = d;
    RCC_xaddname(S, up, d, k);
    if (s->inl) RCC_xadduse(S, up, s);
    return s;
}

static void RCC_xnamespace(RCC_State *S, int inl) {
    RCC_Scp *old = S->x->c.sc;
    RCC_Decl a;
    memset(&a, 0, sizeof a);
    RCC_next(S);
    RCC_xattrs(S, &a);
    if (S->tok.k == RCC_T_ID && RCC_LA(S, 1) == '=') { /* an alias */
        RCC_Sym *y = S->tok.u.id;
        RCC_Id id;
        RCC_Decl *d;
        RCC_next(S);
        RCC_next(S);
        if (!RCC_xid(S, &id, RCC_ID_NOTYPE | RCC_ID_MEMBER, NULL, NULL) || !id.l.d || id.l.d->kind != RCC_D_NS) RCC_error(S, S->tok.loc, "expected a namespace");
        d = RCC_xnewdecl(S, RCC_D_NS, y, NULL);
        d->ns = id.l.d->ns;
        RCC_xdeclname1(S, d);
        RCC_expect(S, ';');
        return;
    }
    if (S->tok.k == RCC_T_ID) {
        for (;;) {
            if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected the name of a namespace");
            S->x->c.sc = RCC_xnsopen(S, S->tok.u.id, inl);
            RCC_next(S);
            if (S->tok.k == RCC_T_SCOPE) RCC_XSINCE(S->tok.loc, 2017, "a nested namespace definition");
            if (!RCC_accept(S, RCC_T_SCOPE)) break;
            if (S->tok.k == RCC_K_inline) RCC_XSINCE(S->tok.loc, 2020, "'inline' in a nested namespace definition");
            inl = RCC_accept(S, RCC_K_inline);
            if (S->tok.k != RCC_T_ID) RCC_expect(S, '{');
        }
    } else S->x->c.sc = RCC_xnsopen(S, NULL, 0);
    if (!S->x->std && S->x->c.sc->up == S->x->glob && S->x->c.sc->name == S->x->y_std) S->x->std = S->x->c.sc;
    RCC_xattrs(S, &a);
    if (a.tags) {
        if (!a.tags->n) a.tags->y[a.tags->n++] = S->x->c.sc->name;
        S->x->c.sc->tags = a.tags;
    }
    S->x->serial++;
    RCC_expect(S, '{');
    while (S->tok.k != '}') { if (S->tok.k == RCC_T_EOF) RCC_expect(S, '}'); RCC_xdeclaration(S); }
    RCC_next(S);
    S->x->c.sc = old;
    S->x->serial++;
}

/* using A::b, for one name. */
static void RCC_xusingname(RCC_State *S) {
    RCC_Id id;
    RCC_Scp *sc = S->x->c.sc;
    RCC_Name *n;
    RCC_Fl *f;
    uint32_t loc = S->tok.loc;
    RCC_accept(S, RCC_K_typename);
    if (S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE) { /* using Base::Base; names its constructors */
        RCC_Tok *p = RCC_POS(S), *last = NULL, *q, *id1 = NULL, *prev = NULL; /* prev: the name in front of the last '::' */
        for (q = p; q->k != ';' && q->k != ',' && q->k != RCC_T_EOF && q->k != RCC_T_ELLIPSIS; q++) { if (q->k == '<') { q = RCC_xangle(q); if (!q) break; q--; } else if (q->k == RCC_T_ID) id1 = q; else if (q->k == RCC_T_SCOPE) prev = id1, last = q; }
        if (last && last > p && last[1].k == RCC_T_ID && !S->x->c.local && sc->kind == RCC_S_CLASS) {
            RCC_Tok save = *last;
            RCC_Type *t = NULL;
            last->k = ';';
            S->x->idc.at = NULL;
            if (RCC_xid(S, &id, 0, NULL, NULL)) t = id.ty;
            *last = save;
            S->x->idc.at = NULL;
            RCC_xseek(S, p);
            if (t && !t->dep && RCC_xisclass(t) && t->td && (t->td->name == last[1].u.id || (prev && prev->u.id == last[1].u.id))) {
                RCC_xseek(S, last + 2);
                if (S->tok.k == '<') RCC_xseek(S, RCC_xangle(RCC_POS(S)));
                RCC_XSINCE(loc, 2011, "inheriting constructors");
                RCC_xinheritctors(S, sc->cls, t);
                return;
            }
        }
    }
    if (!RCC_xid(S, &id, RCC_ID_NOTYPE, NULL, NULL)) RCC_error(S, loc, "expected a name after 'using'");
    if (id.dep) { /* only seen in class templates that are examined without arguments */
        RCC_Decl *d = RCC_xnewdecl(S, RCC_D_TYPEDEF, id.y, RCC_xdepname(S, id.q, id.y, NULL, 0));
        RCC_xdeclname1(S, d);
        return;
    }
    if (!RCC_xfound(&id.l)) RCC_error(S, loc, "'%s' is not declared there", id.y->name);
    if (!id.qual || (id.l.d && id.l.d->kind == RCC_D_NS)) RCC_error(S, loc, "expected a member of a namespace or class after 'using'");
    if (id.l.in && !(id.l.d && id.l.d->kind == RCC_D_ENUM)) {
        const RCC_Scp *c = S->x->c.local ? NULL : sc;
        if (!c || !c->cls) RCC_error(S, loc, "'%s' is a member of a class, which 'using' can only name in a derived class", id.y->name);
        if (c->cls == id.l.in || !RCC_xbase(S, c->cls->ty, id.l.in->ty, NULL)) RCC_error(S, loc, "'%s' is not a base class of '%s'", RCC_xtystr(S, id.l.in->ty), RCC_xtystr(S, c->cls->ty));
    }
    if (id.l.in) for (f = id.l.fn; f; f = f->next) RCC_xaccess(S, id.l.in, f->d, NULL, loc);
    if (S->x->c.local) {
        RCC_Decl *b = RCC_alloc(S, &S->perm, sizeof *b);
        RCC_Look *l = RCC_alloc(S, &S->perm, sizeof *l);
        *l = id.l;
        for (f = id.l.fn, l->fn = NULL; f; f = f->next) l->fn = RCC_xfl(S, f->d, l->fn);
        if (!l->d && !l->fn) l->d = l->tag;
        b->kind = RCC_D_SET;
        b->name = id.y;
        b->cbuf = (char *)(void *)l;
        b->scope = S->level;
        RCC_xbindlocal(S, b);
        return;
    }
    n = RCC_xentry(S, sc, id.y, 1);
    n->acc = sc->cls ? (uint8_t)sc->cls->curacc : 0;
    if (S->x->exporting) { if (id.l.d) n->dexp = 1; if (id.l.tag) n->tagexp = 1; }
    if (n->acc) sc->cls->nonpub = 1;
    if (id.l.d) n->d = id.l.d;
    if (id.l.tag) n->tag = id.l.tag;
    for (f = id.l.fn; f; f = f->next) {
        RCC_Fl *g;
        for (g = n->fn; g; g = g->next) if (g->d == f->d || (sc->kind == RCC_S_CLASS && !g->d->tm && !f->d->tm && RCC_xsamesig(g->d->ty, f->d->ty, 1))) break;
        if (!g) RCC_xaddname(S, sc, f->d, id.y);
        else if (S->x->exporting) g->exp = 1;
    }
    S->x->serial++;
}

/* using enum E; makes its enumerators visible. */
static void RCC_xusingenum(RCC_State *S) {
    struct RCC_XState *x = S->x;
    RCC_Name *n;
    RCC_Type *t;
    int i;
    uint32_t loc = S->tok.loc;
    RCC_XSINCE(loc, 2020, "'using enum'");
    RCC_next(S);
    t = RCC_xtypeid(S);
    RCC_expect(S, ';');
    if (t->dep) return;
    if (!t->isenum || !t->td || !t->td->ns) RCC_error(S, loc, "'%s' is not an enumeration", RCC_xtystr(S, t));
    for (i = 0; i < x->mnames; i++) for (n = x->names[i]; n; n = n->next) {
        if (n->sc != t->td->ns || !n->d) continue;
        if (x->c.local) {
            RCC_Decl *b = RCC_alloc(S, &S->perm, sizeof *b);
            RCC_Look *l = RCC_alloc(S, &S->perm, sizeof *l);
            l->d = n->d;
            b->kind = RCC_D_SET;
            b->name = n->y;
            b->cbuf = (char *)(void *)l;
            b->scope = S->level;
            RCC_xbindlocal(S, b);
        } else {
            RCC_Name *e = RCC_xentry(S, x->c.sc, n->y, 1);
            if (e->d && e->d != n->d) RCC_error(S, loc, "'%s' is already declared here", n->y->name);
            e->d = n->d;
        }
        if (x->mnames <= i) break;
    }
    x->serial++;
}

/* using ...; tm: the parameters if this is an alias template */
static void RCC_xusing(RCC_State *S) {
    RCC_next(S);
    if (S->tok.k == RCC_K_enum) { RCC_xusingenum(S); return; }
    if (S->tok.k == RCC_K_namespace) {
        RCC_Id id;
        RCC_Scp *s = S->x->c.sc;
        RCC_next(S);
        if (!RCC_xid(S, &id, RCC_ID_NOTYPE | RCC_ID_MEMBER, NULL, NULL) || !id.l.d || id.l.d->kind != RCC_D_NS) RCC_error(S, S->tok.loc, "expected a namespace");
        S->x->ndirs++;
        if (S->x->c.local) { /* until the end of the block */
            RCC_Decl *d = RCC_xnewdecl(S, RCC_D_NS, S->x->y_dir, NULL);
            d->ns = id.l.d->ns;
            d->alt = RCC_xlocal(S, S->x->y_dir);
            RCC_xbindlocal(S, d);
        } else {
            while (s->kind != RCC_S_NS) s = s->up;
            RCC_xadduse(S, s, id.l.d->ns);
        }
        RCC_xattrs(S, NULL);
        RCC_expect(S, ';');
        return;
    }
    if (S->tok.k == RCC_T_ID && (RCC_LA(S, 1) == '=' || RCC_LA(S, 1) == RCC_K___attribute__ || RCC_LA(S, 1) == '[')) {
        RCC_Dcl dc;
        RCC_Decl a;
        memset(&dc, 0, sizeof dc);
        memset(&a, 0, sizeof a);
        dc.id.y = S->tok.u.id;
        dc.loc = S->tok.loc;
        RCC_XSINCE(dc.loc, 2011, "an alias declaration");
        RCC_next(S);
        RCC_xattrs(S, &a);
        RCC_expect(S, '=');
        RCC_xattrs(S, &a);
        dc.ty = RCC_xtypeid(S);
        RCC_xattrs(S, &a);
        RCC_xtypedefs(S, &dc, &a);
        RCC_expect(S, ';');
        return;
    }
    do {
        RCC_Tok *st = RCC_POS(S), *e;
        int n = RCC_xexpand(S, &e), i, old = S->x->c.pidx;
        if (n >= 0) {
            RCC_XSINCE(st->loc, 2017, "'using' with a pack");
            for (i = 0; i < n; i++) { RCC_xseek(S, st); S->x->c.pidx = i; RCC_xusingname(S); }
            S->x->c.pidx = old;
            RCC_xseek(S, e);
        } else { RCC_xusingname(S); if (S->tok.k == RCC_T_ELLIPSIS || S->tok.k == ',') RCC_XSINCE(S->tok.loc, 2017, "'using' with several names"); RCC_accept(S, RCC_T_ELLIPSIS); }
    } while (RCC_accept(S, ','));
    RCC_expect(S, ';');
}

/* ---- all together ---- */

/* A string with a suffix, or as part of an expression? */
static int RCC_xmsgexpr(const RCC_Tok *p) { while (p->k == RCC_T_STR) p++; return p->k != ')'; }

/* A string that only the compiler reads, at the current token, has no prefix or number for a character. */
static void RCC_xplainstr(RCC_State *S) {
    const RCC_Tok *p;
    int i;
    if (S->tok.k != RCC_T_STR) RCC_error(S, S->tok.loc, "expected a string");
    for (p = RCC_POS(S); S->std >= 2026 && p->k == RCC_T_STR; p++) {
        if (*p->u.s != '"') RCC_error(S, p->loc, "this string cannot have a prefix");
        for (i = 1; i < p->len - 1; i++) if (p->u.s[i] == '\\' && ((p->u.s[++i] >= '0' && p->u.s[i] <= '7') || p->u.s[i] == 'x' || p->u.s[i] == 'o')) RCC_error(S, p->loc, "this string cannot have a character given by number");
    }
}

/* The message of a static assertion, from an object with size() and data(). */
static const char *RCC_xmessage(RCC_State *S, int failed) {
    RCC_Tok *st = RCC_POS(S), *e = NULL;
    RCC_Buf b = {0};
    RCC_Targ g;
    int64_t i, n = 1;
    char *s;
    uint32_t loc = S->tok.loc;
    memset(&g, 0, sizeof g);
    for (i = -1; i < n; i++) { /* first the size, then each character */
        RCC_Node *m, *v;
        RCC_Type *t = i < 0 ? S->t_size : S->x->t_char;
        RCC_xseek(S, st);
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        m = RCC_xassigncond(S);
        e = RCC_POS(S);
        if (RCC_xisdep(m)) n = -1;
        else {
            v = RCC_xisclass(m->ty) && RCC_xcomplete(S, m->ty) ? RCC_xcallmem(S, m, RCC_intern(S, i < 0 ? "size" : "data"), NULL, loc) : NULL;
            if (!v) RCC_error(S, loc, "the message of a static assertion needs to be a string, or have size() and data()");
            if (i >= 0) v = RCC_xsubscript(S, RCC_xconvert(S, v, RCC_xptr(S, RCC_xqual(S, t, RCC_CONST)), 0, "message"), RCC_num(S, S->t_size, i), loc);
            v = RCC_xconvert(S, v, t, 0, "message");
            if (failed && !RCC_xconstant(S, v, t, &g)) RCC_error(S, loc, "the message of the static assertion is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
            if (i < 0) n = failed ? g.v : 1;
            else if (failed) { char c = (char)g.v; RCC_put(S, &b, &c, 1); }
        }
        RCC_xdropfn(S);
        RCC_xpopfn(S);
    }
    RCC_xseek(S, e);
    s = RCC_strn(S, b.p ? b.p : "", b.n);
    free(b.p);
    return s;
}

static void RCC_xstaticassert(RCC_State *S) {
    uint32_t loc = S->tok.loc;
    RCC_Type *e;
    RCC_Node *n;
    RCC_Targ g;
    int64_t len;
    RCC_next(S);
    RCC_expect(S, '(');
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xbool(S, RCC_xassigncond(S));
    memset(&g, 0, sizeof g);
    if (RCC_xisdep(n)) g.v = 1;
    else if (!RCC_xconstant(S, n, S->x->t_bool, &g)) RCC_error(S, loc, "static assertion is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    if (RCC_accept(S, ',')) {
        const char *s;
        if (S->tok.k == RCC_T_STR && !(S->std >= 2026 && RCC_xmsgexpr(RCC_POS(S)))) { RCC_xplainstr(S); s = RCC_strlit(S, &e, &len); }
        else { RCC_XSINCE(S->tok.loc, 2026, "a static assertion with a computed message"); s = RCC_xmessage(S, !g.v); }
        if (!g.v) RCC_error(S, loc, "static assertion failed: %s", s);
    } else RCC_XSINCE(loc, 2017, "a static assertion without a message");
    if (!g.v) RCC_error(S, loc, "static assertion failed");
    RCC_expect(S, ')');
    RCC_expect(S, ';');
}

/* Is this "auto [a, b]", with or without & and const? */
static int RCC_xisbinding(const RCC_Tok *p) {
    int any = 0;
    for (;; p++) {
        if (p->k == '[' && p[1].k == '[') p += p->len;
        else if ((p->k == RCC_K___attribute__ || p->k == RCC_K__Alignas) && p[1].k == '(') p += p[1].len + 1;
        else if (p->k == RCC_K_auto) any = 1;
        else if (p->k == '&' || p->k == RCC_T_LAND) { if (!any) return 0; }
        else if (p->k != RCC_K_const && p->k != RCC_K_static && p->k != RCC_K_constexpr && p->k != RCC_K_volatile && p->k != RCC_K_inline && p->k != RCC_K__Thread_local && p->k != RCC_K_constinit) break;
    }
    return any && p->k == '[' && (p[1].k == RCC_T_ID || (p[1].k == RCC_T_ELLIPSIS && p[2].k == RCC_T_ID));
}


static void RCC_xanonnames(RCC_State *S, const RCC_Cls *u, const RCC_Cls *in, RCC_Decl *v) {
    RCC_Field *f;
    for (f = in->ty->rec->fields; f; f = f->next) {
        if (f->name) {
            RCC_Decl *d = RCC_xnewdecl(S, RCC_D_BIND, f->name, f->ty);
            d->alt = v;
            d->implicit = 1;
            d->fld = f;
            d->prim = RCC_xentry(S, u->sc, f->name, 0)->d;
            RCC_xdeclname1(S, d);
        } else if (RCC_xisclass(f->ty)) RCC_xanonnames(S, u, RCC_xclsof(f->ty), v);
    }
}

/* An anonymous union that is a variable: its members are visible like variables. */
static void RCC_xanonvar(RCC_State *S, RCC_Cls *u, RCC_Decl *a) {
    RCC_Decl *d;
    uint32_t loc = S->tok.loc;
    if (S->x->c.local && !a->is_static) {
        RCC_Clean *m = S->x->fn.cl;
        d = RCC_xhidden(S, u->ty, loc);
        RCC_xinitlocal(S, d, RCC_xdefaultinit(S, u->ty, loc), m);
    } else {
        d = RCC_xnewdecl(S, RCC_D_VAR, RCC_intern(S, RCC_fmt(S, "union.%d", ++S->x->nstatic)), u->ty);
        d->is_static = d->defined = 1;
        d->loc = loc;
        if (S->x->c.local) { d->sc = RCC_xfnscope(S); RCC_xstaticlocal(S, d); }
        else {
            d->sc = S->x->c.sc;
            if (S->std >= 2026) RCC_xaddname(S, d->sc, d, d->name); /* only for reflection */
            RCC_xstaticvar(S, d); RCC_xneed(S, d); }
    }
    RCC_xanonnames(S, u, u, d);
}

/* A declaration that begins with specifiers, in a namespace or block. */
/* consteval { ... }: the block runs in the compiler, like the lambda expression in this. */
static void RCC_xevalblock(RCC_State *S) {
    RCC_Tok *at[2], *e;
    RCC_Decl **m;
    RCC_XSINCE(S->tok.loc, 2026, "'consteval { }'");
    at[0] = RCC_POS(S) + 1;
    e = at[1] = at[0] + at[0]->len + 1;
    if (!S->x->c.dep) {
        m = RCC_xmemo(S, at[0]);
        if (!*m) { RCC_Decl *d = RCC_newdecl(S, RCC_D_SET, NULL, NULL); d->start = RCC_xmaketoks(S, "static_assert ( ( [ ] ( ) static consteval -> void @ ( ) , true ) ) ;", at, at[0]->loc); *RCC_xmemo(S, at[0]) = d; m = RCC_xmemo(S, at[0]); }
        if (!(*m)->defined) { /* once, even if the function around it is parsed again */
            RCC_xseek(S, (*m)->start);
            S->x->evalblk = 1;
            S->x->inblk++;
            RCC_xstaticassert(S);
            S->x->inblk--;
            (*RCC_xmemo(S, at[0]))->defined = 1;
        }
    }
    RCC_xseek(S, e);
}

static void RCC_xsimpledecl(RCC_State *S) {
    RCC_Decl a, b;
    RCC_Dcl dc;
    RCC_Type *base, *was = NULL;
    int first = 1, nacc = S->x->nacc;
    RCC_Tok *st = RCC_POS(S);
    if (RCC_xisbinding(RCC_POS(S))) { RCC_XSINCE(S->tok.loc, 2017, "a structured binding"); RCC_xbindings(S, 0); return; }
    memset(&a, 0, sizeof a);
    RCC_xattrs(S, &a);
    if (S->tok.k == ';') { RCC_next(S); return; } /* only attributes */
    if (S->tok.k == RCC_K_using) { RCC_xusing(S); return; }
    S->x->c.defer = !S->x->c.local && !S->x->c.noacc && S->x->c.sc->kind == RCC_S_NS;
    base = RCC_xdeclspec(S, &a);
    if (S->tok.k == ';' && base) {
        if (S->x->c.defer) RCC_xaccdone(S, NULL, nacc);
        RCC_Cls *u = RCC_xclsof(base);
        if (u && u->isunion && !u->d->name && u->ty->rec->complete && a.kind < 100) RCC_xanonvar(S, u, &a);
        RCC_next(S);
        return;
    }
    for (;; first = 0) {
        b = a;
        S->x->autogot = NULL;
        if (!first) S->x->c.defer = !S->x->c.local && !S->x->c.noacc && S->x->c.sc->kind == RCC_S_NS;
        RCC_xdeclarator(S, base, &dc, &b);
        RCC_xattrs(S, &b);
        if (b.vecsize) { dc.ty = RCC_xvecof(S, dc.ty, b.vecsize, dc.loc); b.vecsize = 0; }
        if (S->x->c.defer) RCC_xaccdone(S, &dc.id, nacc);
        if (dc.nauto && !S->x->c.local && first) { RCC_xabbrev(S, st); return; }
        if (dc.id.sp == 200) { if (dc.ty->kind != RCC_FUNC || dc.ty->base->kind == RCC_VOID || !RCC_xisclass(dc.ty->base)) RCC_error(S, dc.loc, "invalid declaration"); RCC_xguide(S, &dc, &b, NULL); return; }
        if (!dc.id.y) { char s[80]; RCC_error(S, dc.loc, "expected a name before %s", RCC_tokname(S, s)); }
        if (b.kind >= 100) RCC_xtypedefs(S, &dc, &b);
        else if (dc.ty->kind == RCC_FUNC) { if (RCC_xfundecl(S, &dc, &b, first)) return; }
        else if (S->x->c.local && !b.is_extern) RCC_xlocalvar(S, &dc, &b);
        else if (S->x->c.local) { /* extern int x; in a block */
            RCC_Scp *s = S->x->c.sc, *old = s;
            RCC_Name *n;
            RCC_Decl *d;
            while (s->kind != RCC_S_NS) s = s->up;
            S->x->c.sc = s;
            RCC_xvardecl(S, &dc, &b);
            S->x->c.sc = old;
            n = RCC_xentry(S, s, dc.id.y, 0);
            d = RCC_alloc(S, &S->perm, sizeof *d);
            d->kind = RCC_D_SET;
            d->name = dc.id.y;
            { RCC_Look *l = RCC_alloc(S, &S->perm, sizeof *l); l->d = n->d; d->cbuf = (char *)(void *)l; }
            RCC_xbindlocal(S, d);
        } else RCC_xvardecl(S, &dc, &b);
        if (base && (RCC_xhasauto(base) || base->xk == RCC_XK_CTAD) && dc.ty->kind != RCC_FUNC) { /* the same for all of them */
            if (was && S->x->autogot && was != S->x->autogot) RCC_error(S, dc.loc, "'%s' stands for '%s' and '%s'", RCC_xtystr(S, base), RCC_xtystr(S, was), RCC_xtystr(S, S->x->autogot));
            was = S->x->autogot;
        }
        if (!RCC_accept(S, ',')) break;
    }
    RCC_expect(S, ';');
}

static void RCC_xdeclaration(RCC_State *S) {
    if (S->x->mods && S->tok.k != RCC_K_namespace && S->tok.k != ';' && RCC_xmerging(S)) RCC_xmergedecl(S);
    else RCC_xdeclaration1(S);
}

static void RCC_xdeclaration1(RCC_State *S) {
    switch (S->tok.k) {
    case ';': RCC_next(S); return;
    case RCC_K__Static_assert: RCC_xstaticassert(S); return;
    case RCC_K_consteval: if (RCC_LA(S, 1) == '{') { RCC_xevalblock(S); return; } break;
    case RCC_K_namespace: RCC_xnamespace(S, 0); return;
    case RCC_K_using: RCC_xusing(S); return;
    case RCC_K_template: RCC_xtemplate(S); return;
    case RCC_K___extension__: RCC_next(S); RCC_xdeclaration(S); return;
    case RCC_T_ID: if (S->tok.u.id == S->x->y_export) { RCC_xexport(S); return; } break;
    case RCC_K_asm: RCC_error(S, S->tok.loc, "assembly is not supported"); return;
    case RCC_K_inline:
        if (RCC_LA(S, 1) == RCC_K_namespace) { RCC_XSINCE(S->tok.loc, 2011, "an inline namespace"); RCC_next(S); RCC_xnamespace(S, 1); return; }
        break;
    case RCC_K_extern:
        if (RCC_LA(S, 1) == RCC_K_template) { RCC_since(S, S->tok.loc, 9999, 2011, 1, "'extern template'"); RCC_next(S); RCC_xinstantiate(S, 1); return; }
        if (RCC_LA(S, 1) == RCC_T_STR) {
            int old = S->x->linkc;
            uint8_t nomod = S->x->nomod;
            S->x->nomod = 1;
            RCC_next(S);
            S->x->linkc = S->tok.len == 3;
            RCC_next(S);
            if (S->tok.k == '{') {
                RCC_next(S);
                while (S->tok.k != '}') { if (S->tok.k == RCC_T_EOF) RCC_expect(S, '}'); RCC_xdeclaration(S); }
                RCC_next(S);
            } else { /* like "extern": only declares a variable */
                if (S->tok.k != RCC_K_extern && S->tok.k != RCC_K_static && S->tok.k != RCC_K_typedef && S->tok.k != RCC_K_namespace && S->tok.k != RCC_K_template) {
                    RCC_Tok *p = RCC_POS(S) - 1;
                    RCC_Tok save = *p;
                    p->k = RCC_K_extern;
                    p->fl &= (uint16_t)~RCC_F_GLUE;
                    RCC_xseek(S, p);
                    RCC_xsimpledecl(S);
                    *p = save;
                } else RCC_xdeclaration(S);
            }
            S->x->linkc = old;
            S->x->nomod = nomod;
            return;
        }
        break;
    }
    RCC_xsimpledecl(S);
    if (!S->f) RCC_reset(&S->tmp);
}
