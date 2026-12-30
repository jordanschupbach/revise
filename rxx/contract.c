/* Contracts: pre(...), post(...) and contract_assert(...).

   A check becomes ordinary statements, written as text and compiled in place.
   What it passes on has the layout that libstdc++ uses for a contract_violation. */

/* Is there a "pre" or "post" at p? */
static int RCC_xconhere(const RCC_State *S, const RCC_Tok *p) {
    if (S->std < 2026 || p->k != RCC_T_ID || (strcmp(p->u.id->name, "pre") && strcmp(p->u.id->name, "post"))) return 0;
    while (p[1].k == '[' && p[2].k == '[') p += p[1].len + 1;
    return p[1].k == '(';
}

static void RCC_xconskip(RCC_State *S) {
    while (RCC_xconhere(S, RCC_POS(S))) { RCC_next(S); RCC_xattrs(S, NULL); RCC_xskip(S); }
}

/* Are these the same contracts? The parameters may have other names. */
static int RCC_xsamepre(const RCC_State *S, const RCC_Tok *a, const RCC_Tok *b) {
    if (!a) return 0;
    while (RCC_xconhere(S, a) && RCC_xconhere(S, b) && a->u.id == b->u.id) {
        const RCC_Tok *e;
        while ((++a)->k != '(') a += a->len;
        while ((++b)->k != '(') b += b->len;
        if (a->len != b->len) return 0;
        for (e = a + a->len + 1; a < e; a++, b++) if (a->k != b->k || (a->k == RCC_T_NUM && (a->len != b->len || memcmp(a->u.s, b->u.s, (size_t)a->len)))) return 0;
    }
    return !RCC_xconhere(S, a) && !RCC_xconhere(S, b);
}

/* Compiles declarations given as text, for all of the file. */
static void RCC_xprelude(RCC_State *S, const char *s) {
    RCC_Cx k;
    RCC_Tok *at[2];
    uint32_t loc = S->tok.loc;
    at[0] = at[1] = RCC_POS(S);
    RCC_xpushfn(S);
    RCC_xenter(S, &k, S->x->glob, RCC_xmaketoks(S, s, at, loc));
    S->x->c.local = 0;
    S->level = 0;
    while (S->tok.k != RCC_T_EOF) RCC_xdeclaration(S);
    RCC_xrestorecx(S, &k);
    RCC_xpopfn(S);
}

/* The source text of the tokens from p up to e, as a string literal without blanks. */
static const char *RCC_xsourcetext(RCC_State *S, RCC_Tok *p, const RCC_Tok *e) {
    RCC_Buf b = {0};
    const char *s, *r;
    int i, n, first = 1;
    RCC_puts(S, &b, "\"");
    for (; p < e; p++, first = 0) {
        RCC_Tok t = *p;
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        n = RCC_spell(&t, &s);
        if (p->fl & RCC_F_SPACE && !first) RCC_puts(S, &b, "\\040");
        for (i = 0; i < n; i++) {
            if (s[i] == ' ') RCC_puts(S, &b, "\\040");
            else { if (s[i] == '"' || s[i] == '\\') RCC_puts(S, &b, "\\"); RCC_put(S, &b, s + i, 1); }
        }
    }
    RCC_puts(S, &b, "\"");
    r = RCC_strn(S, b.p, b.n);
    free(b.p);
    return r;
}

/* Checks the condition at the current token, which ends at e. kind: 1 pre, 2 post, 3 assert. */
static void RCC_xcheck(RCC_State *S, int kind, RCC_Tok *e) {
    RCC_Cx *c = &S->x->c;
    RCC_Tok *at[2], *v;
    RCC_Type *old = c->thisty;
    const char *bad, *text;
    uint32_t loc = S->tok.loc;
    int th = c->throws, un = c->uneval, pred = c->pred, sem = S->consem ? S->consem : 3, cur = S->cur, i;
    if (!S->x->condecl) {
        S->x->condecl = 1;
        RCC_xprelude(S, "namespace std { namespace contracts { class contract_violation ; } } void handle_contract_violation ( const std :: contracts :: contract_violation & ) ; "
            "struct place# { const char * file , * fn ; unsigned line , col ; } ; "
            "struct violation# { unsigned short version , kind , sem , mode ; const char * text ; const place# * at ; void * ext ; } ; "
            "static inline void violated# ( const violation# & v ) { handle_contract_violation ( reinterpret_cast < const std :: contracts :: contract_violation & > ( v ) ) ; if ( v . sem == 3 ) __builtin_abort ( ) ; } ");
    }
    if (c->thisty) c->thisty = RCC_xqual(S, c->thisty, RCC_CONST);
    c->pred = (uint8_t)(kind == 2 ? 2 : 1);
    if (S->curfn->sp == (kind == 1 ? RCC_SP_CTOR : RCC_SP_DTOR) && kind != 3) c->pred |= 4;
    S->x->conloc = loc;
    c->predlv = S->level;
    /* can it throw? */
    at[0] = RCC_POS(S);
    at[1] = e;
    c->throws = 0;
    c->uneval = 1;
    RCC_xbool(S, RCC_xexpr(S));
    if (RCC_POS(S) != e) RCC_expect(S, ')');
    c->uneval = (uint8_t)un;
    i = c->throws && S->x->fn.ehon && sem > 1;
    text = RCC_xsourcetext(S, at[0], e);
#define RCC_BAD(mode) RCC_fmt(S, "{ static constexpr place# p# = { __builtin_FILE ( ) , __PRETTY_FUNCTION__ , __builtin_LINE ( ) , 0 } ; " \
        "static constexpr violation# v# = { 1 , %d , %d , %d , %s , & p# , 0 } ; violated# ( v# ) ; }", kind, sem, mode, text)
    bad = sem == 4 ? "__builtin_trap ( ) ;" : RCC_BAD(1);
    if (i) v = RCC_xmaketoks(S, RCC_fmt(S, "try { if ( @ ) ; else %s } catch ( ... ) %s", bad, sem == 4 ? "{ __builtin_trap ( ) ; }" : RCC_BAD(2)), at, loc);
    else v = RCC_xmaketoks(S, RCC_fmt(S, "if ( @ ) ; else %s", bad), at, loc);
#undef RCC_BAD
    if (sem == 1) S->cur = 0; /* not evaluated, but what it uses exists */
    RCC_xseek(S, v);
    RCC_xstmt(S);
    if (sem == 1) S->cur = cur;
    c->pred = (uint8_t)pred;
    c->throws = th;
    c->thisty = old;
    RCC_xseek(S, e);
}

/* Checks the conditions of the current function: those before it starts, or
   those after it. r: the result, or NULL. */
static void RCC_xcontracts(RCC_State *S, int post, RCC_Decl *r) {
    RCC_Decl *d = S->curfn, *p = d->prim ? d->prim : d, *in = S->x->c.infn;
    RCC_Fn *f = &S->x->fn;
    RCC_Clean *cl = f->cl;
    RCC_Lctx *lcs[2];
    RCC_Lam *lam = S->x->c.lam;
    RCC_Type *self = S->x->c.thisty;
    RCC_Field *a, *b;
    RCC_Tok *e;
    RCC_Cx k;
    int lv = S->level;
    if (!p->contok || f->probe || !S->cur) return;
    f->cl = NULL;
    RCC_xenter(S, &k, p->ns ? p->ns : p->sc, p->contok);
    RCC_xnewlctx(S, S->x->c.lc);
    S->level = lv + 1;
    S->x->c.local = 1;
    S->x->c.infn = in;
    S->x->c.lam = lam;
    S->x->c.thisty = self;
    lcs[0] = k.lc;
    lcs[1] = S->x->c.lc;
    RCC_xbindparms(S, d);
    for (a = p->conparms, b = RCC_xownparms(d); a && b; a = a->next, b = b->next) if (a->name && b->d && a->name != b->name) RCC_bind(S, a->name, b->d, 0); /* they may have other names here */
    if (r) { r->lc = S->x->c.lc; r->scope = S->level; }
    while (RCC_xconhere(S, RCC_POS(S))) {
        int is = S->tok.u.id->name[1] == 'o', base = S->nscope;
        RCC_next(S);
        RCC_xattrs(S, NULL);
        e = RCC_POS(S) + S->tok.len;
        RCC_next(S);
        if (is == post && S->cur) {
            if (is && S->tok.k == RCC_T_ID && (RCC_LA(S, 1) == ':' || (RCC_LA(S, 1) == '[' && RCC_LA(S, 2) == '['))) { /* a name for the result */
                if (!r) RCC_error(S, S->tok.loc, "'%s' is the result of a function that has none", S->tok.u.id->name);
                for (a = p->conparms; a; a = a->next) if (a->name == S->tok.u.id) RCC_error(S, S->tok.loc, "'%s' is also the name of a parameter", a->name->name);
                RCC_bind(S, S->tok.u.id, r, 0);
                S->x->serial++;
                RCC_next(S);
                RCC_xattrs(S, NULL);
                RCC_expect(S, ':');
            }
            RCC_xcheck(S, is ? 2 : 1, e);
            RCC_unbind(S, base);
        }
        RCC_xseek(S, e + 1);
    }
    S->x->c.lc = lcs[0];
    RCC_xbindparms(S, d);
    RCC_xrestorecx(S, &k);
    f->cl = cl;
}

/* The same after a return. s: the slot with the result, whose type is t; ref: with its address. */
static void RCC_xposts(RCC_State *S, RCC_Type *t, int s, int ref) {
    const RCC_Decl *d = S->curfn;
    RCC_Decl *r = NULL;
    if (!S->cur || !(d->prim ? d->prim : d)->contok) return;
    if (t) {
        r = RCC_xhidden(S, ref ? RCC_xref(S, RCC_xqual(S, t, RCC_CONST), 1) : t->ref ? t : RCC_xqual(S, t, RCC_CONST), d->loc);
        r->slot = s;
    }
    RCC_xcontracts(S, 1, r);
}

/* contract_assert(x); */
static void RCC_xassert(RCC_State *S) {
    RCC_Tok *e;
    RCC_next(S);
    RCC_xattrs(S, NULL);
    e = RCC_POS(S) + S->tok.len;
    RCC_expect(S, '(');
    RCC_xcheck(S, 3, e);
    RCC_next(S);
    RCC_expect(S, ';');
}

/* At the end of a file with contracts: the handler that applies if the program
   has no other one. */
static void RCC_xconhandler(RCC_State *S) {
    RCC_Look l;
    const char *size = S->os == RCC_WINDOWS ? "unsigned" : "unsigned long";
    if (!S->x->condecl || !RCC_xlookin(S, S->x->glob, RCC_intern(S, "handle_contract_violation"), &l) || !l.fn || l.fn->d->defined || l.fn->next) return;
    l.fn->d->inst &= ~2; /* its calls were seen before it had a body */
    RCC_xprelude(S, RCC_fmt(S, "extern int write# ( int , const void * , %s ) __asm__ ( \"%swrite\" ) ; "
        "__attribute__ ( ( weak , used ) ) void handle_contract_violation ( const std :: contracts :: contract_violation & w ) { const violation# & v = reinterpret_cast < const violation# & > ( w ) ; "
        "const char * t [ ] = { v . at -> fn , \":\\040contract\\040violation:\\040\" , v . kind == 1 ? \"pre\" : v . kind == 2 ? \"post\" : \"contract_assert\" , \"(\" , v . text , v . mode == 2 ? \")\\040threw\\n\" : \")\\n\" } ; "
        "for ( const char * s : t ) write# ( 2 , s , __builtin_strlen ( s ) ) ; } ", size, S->os == RCC_LINUX ? "" : "_"));
}
