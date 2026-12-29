/* Tokens, positions and contexts. */

/* the current token's place in the array, and the kind of the n-th token after it */
#define RCC_POS(S) ((S)->replay - 1)
#define RCC_LA(S, n) ((S)->replay[(n) - 1].k)
#define RCC_INT_T(S) (&(S)->types[RCC_INT])
#define RCC_VOID_T(S) (&(S)->types[RCC_VOID])

static const char RCC_cxxkw[] =
#define RCC_X(k) #k "\0"
    RCC_CXXKEYWORDS(RCC_X)
#undef RCC_X
    ;
static const char *const RCC_cxxalias[][2] = {
    {"bool", "_Bool"}, {"static_assert", "_Static_assert"}, {"alignof", "_Alignof"}, {"alignas", "_Alignas"},
    {"thread_local", "_Thread_local"}, {"__decltype", "decltype"}};
static const struct { const char *name; int k; } RCC_cxxops[] = {
    {"and", RCC_T_LAND}, {"or", RCC_T_LOR}, {"not", '!'}, {"xor", '^'}, {"bitand", '&'}, {"bitor", '|'}, {"compl", '~'},
    {"not_eq", RCC_T_NE}, {"and_eq", RCC_T_ANDA}, {"or_eq", RCC_T_ORA}, {"xor_eq", RCC_T_XORA}};

/* Switches between the keywords of C++ and those of C. */
static void RCC_xkeywords(RCC_State *S, int on) {
    static const char *const conly[] = {"_Bool", "restrict", "typeof", "_Generic", "_Thread_local", "_Noreturn", "__label__", "typeof_unqual"};
    const char *k;
    size_t i;
    int c;
    if (on) for (i = 0; i < sizeof conly / sizeof *conly; i++) if (i) RCC_intern(S, conly[i])->kw = 0;
    for (k = RCC_cxxkw, c = RCC_K_CXXBASE + 1; *k; k += strlen(k) + 1, c++) RCC_intern(S, k)->kw = (uint16_t)(on ? c : 0);
    for (i = 0; i < sizeof RCC_cxxalias / sizeof *RCC_cxxalias; i++) {
        int kw = RCC_intern(S, RCC_cxxalias[i][1])->kw;
        if (i == 4) kw = RCC_K__Thread_local;
        RCC_intern(S, RCC_cxxalias[i][0])->kw = (uint16_t)(on ? kw : 0);
    }
    for (i = 0; i < sizeof RCC_cxxops / sizeof *RCC_cxxops; i++) RCC_intern(S, RCC_cxxops[i].name)->kw = (uint16_t)(on ? RCC_cxxops[i].k : 0);
    if (!on) for (k = RCC_kwnames, c = RCC_T_KW; *k; k += strlen(k) + 1, c++) RCC_intern(S, k)->kw = (uint16_t)c;
}

/* Takes away the keywords that the version in use does not have. This happens
   after the code that comes before every file, which needs them. */
static void RCC_xstdkeywords(RCC_State *S) {
    static const struct { const char *name; short year; } later[] = {{"decltype", 2011}, {"constexpr", 2011}, {"nullptr", 2011}, {"static_assert", 2011}, {"alignof", 2011},
        {"alignas", 2011}, {"thread_local", 2011}, {"char16_t", 2011}, {"char32_t", 2011}, {"noexcept", 2011}, {"concept", 2020}, {"requires", 2020}, {"consteval", 2020},
        {"constinit", 2020}, {"co_await", 2020}, {"co_return", 2020}, {"co_yield", 2020}, {"char8_t", 2020}};
    size_t i;
    for (i = 0; i < sizeof later / sizeof *later; i++)
        if (S->std < later[i].year) { RCC_Sym *y = RCC_intern(S, later[i].name); y->kw = 0; y->later = (uint16_t)later[i].year; }
}

/* Refuses what the versions after last do not have any more. ext: the GNU modes keep it. */
static void RCC_xuntil(RCC_State *S, uint32_t loc, int last, int ext, const char *what) {
    if (S->std > last && !(ext && S->gnu) && !RCC_insys(S, loc)) RCC_error(S, loc, "%s needs -std=c++%02d or earlier", what, last % 100);
}

/* The body of a constexpr function, at the current token, may hold more in each version. */
static void RCC_xcheckbody(RCC_State *S, const RCC_Decl *d) {
    const RCC_Tok *p = RCC_POS(S), *e = p + p->len;
    if (S->std >= 2023 || p->k != '{') return;
    if (d->name != S->x->y_ctor) for (p++; p < e && S->std < 2014; p++) {
        if (p->k != RCC_K_return && p->k != RCC_K_using && p->k != RCC_K_typedef && p->k != RCC_K__Static_assert && p->k != ';') RCC_XSINCE(p->loc, 2014, "more than a 'return' in a constexpr function");
        for (; p < e && p->k != ';'; p++) if (p->k == '(' || p->k == '{' || p->k == '[') p += p->len;
    }
    for (p = RCC_POS(S); p < e; p++) {
        if (p->k == '[' && p->len) p += p->len;
        if (p->k == RCC_K_try) RCC_XSINCE(p->loc, 2020, "'try' in a constexpr function");
        if (p->k == RCC_K_static || p->k == RCC_K__Thread_local || p->k == RCC_K_goto) RCC_XSINCE(p->loc, 2023, "a static variable or 'goto' in a constexpr function");
    }
}

/* Raw strings, which become ordinary ones. s is the start, *p the end
   so far. Returns the length of the new spelling, or 0. */
static int RCC_xlex(RCC_State *S, RCC_Tok *t, const char *s, const char **p) {
    RCC_Buf b = {0};
    const char *q = *p, *d, *e;
    size_t n;
    if (!RCC_CXX(S)) return 0;
    if (q[-1] != 'R' || (q - s == 2 && !strchr("LuU", *s)) || (q - s == 3 && memcmp(s, "u8", 2))) return 0;
    d = q + 1;
    e = strchr(d, '(');
    if (!e || e - d > 16 || S->std < 2011) return 0;
    n = (size_t)(e - d);
    RCC_put(S, &b, s, (size_t)(q - s) - 1);
    RCC_put(S, &b, "\"", 1);
    for (q = e + 1; *q; q++) {
        char c = *q;
        if (c == ')' && !strncmp(q + 1, d, n) && q[n + 1] == '"') break;
        if (c == '\n') RCC_put(S, &b, "\\n", 2);
        else { if (c == '\\' || c == '"') RCC_put(S, &b, "\\", 1); RCC_put(S, &b, &c, 1); }
    }
    if (*q) q += n + 2;
    RCC_put(S, &b, "\"", 1);
    t->k = RCC_T_STR;
    *p = q;
    t->u.s = RCC_strn(S, b.p, b.n);
    n = b.n;
    free(b.p);
    return (int)n;
}

/* Preprocesses the whole file. Opening brackets get the distance to their
   closing partner in len. */
static void RCC_xtokens(RCC_State *S) {
    RCC_Tok *v = NULL, *t;
    int n = 0, cap = 0, *open = NULL, no = 0, co = 0;
    for (;;) {
        if (n == cap) {
            cap = cap ? cap * 2 : 16384;
            v = RCC_xrealloc(S, v, (size_t)cap * sizeof *v);
            S->x->toks = v;
        }
        t = &v[n];
        RCC_xnexttok(S, t, n);
        t->fl = (uint16_t)((t->fl & 15) | S->pack << 8);
        if (t->k == '(' || t->k == '{' || t->k == '[') {
            if (no == co) open = RCC_grow(S, open, &co, sizeof *open);
            t->len = 0;
            open[no++] = n;
        } else if (t->k == ')' || t->k == '}' || t->k == ']') {
            int c = t->k == ')' ? '(' : t->k == '}' ? '{' : '[';
            t->len = 0;
            if (!no || v[open[no - 1]].k != c) { free(open); RCC_error(S, t->loc, "unbalanced '%c'", t->k); }
            v[open[no - 1]].len = n - open[no - 1];
            no--;
        }
        if (t->k == RCC_T_EOF) break;
        n++;
    }
    if (no) { int at = open[no - 1]; free(open); RCC_error(S, v[at].loc, "'%c' is not closed", v[at].k); }
    free(open);
    S->x->ntoks = n;
    S->replay = v;
    S->replayend = v + n + 1;
    S->haspeek = 0;
    RCC_next(S);
}

static void RCC_xseek(RCC_State *S, RCC_Tok *p) {
    S->tok = *p;
    S->replay = p + 1;
}

/* Skips the group that the current token opens. */
static void RCC_xskip(RCC_State *S) { RCC_xseek(S, RCC_POS(S) + S->tok.len + 1); }

/* The end of a template argument list that may start at p ('<'), or NULL. */
static RCC_Tok *RCC_xangle(RCC_Tok *p) {
    int d = 0;
    for (;; p++) {
        switch (p->k) {
        case '<': d++; break;
        case '>': if (!--d) return p + 1; break;
        case '(': case '[': case '{': p += p->len; break;
        case ')': case ']': case '}': case ';': case RCC_T_EOF: return NULL;
        }
    }
}

/* The end of the list element that starts at p: a ',' or closing bracket. */
static RCC_Tok *RCC_xelemend(RCC_State *S, RCC_Tok *p) {
    RCC_Tok *q, *start = p;
    (void)S;
    for (;; p++) {
        switch (p->k) {
        case '{': if (p > start && p[-1].k == RCC_T_ELLIPSIS) return p; /* the body of a class */
            /* fall through */
        case '(': case '[': p += p->len; break;
        case ')': case ']': case '}': case ',': case ';': case RCC_T_EOF: return p;
        case '>': return p;
        case '<':
            if (p > start && (p[-1].k == RCC_T_ID || (p[-1].k >= RCC_K_static_cast && p[-1].k <= RCC_K_reinterpret_cast)) && (q = RCC_xangle(p)) != NULL) p = q - 1;
            break;
        }
    }
}

/* ---- contexts ---- */

static void RCC_xsavecx(RCC_State *S, RCC_Cx *c) {
    *c = S->x->c;
    c->tok = S->tok;
    c->replay = S->replay;
    c->nscope = S->nscope;
    c->level = S->level;
}

static void RCC_xpoplctx(RCC_State *S, RCC_Lctx *to) {
    RCC_Lctx *l;
    while ((l = S->x->c.lstk) != to) {
        if (l->sc) l->sc->lcur = l->old;
        S->x->c.lstk = l->prev;
    }
}

static void RCC_xrestorecx(RCC_State *S, const RCC_Cx *c) {
    RCC_xpoplctx(S, c->lstk);
    RCC_unbind(S, c->nscope);
    S->x->c = *c;
    S->tok = c->tok;
    S->replay = c->replay;
    S->level = c->level;
    S->x->serial++;
}

static RCC_Lctx *RCC_xnewlctx(RCC_State *S, RCC_Lctx *up) {
    RCC_Lctx *l = RCC_alloc(S, &S->perm, sizeof *l);
    l->up = up;
    l->id = l;
    l->prev = S->x->c.lstk;
    S->x->c.lstk = S->x->c.lc = l;
    return l;
}

/* Makes the template arguments of a scope visible, and those around it. */
static void RCC_xbindscope(RCC_State *S, RCC_Scp *s) {
    int i;
    RCC_Lctx *l;
    if (s->up && !s->lc) RCC_xbindscope(S, s->up);
    if (s->lc) {
        S->x->c.lc = s->lc;
        S->x->c.pidx = s->pidx;
        for (i = 0; i < s->nsnap; i++) { RCC_bind(S, s->snap[i]->name, s->snap[i], 0); if (s->snap[i]->kind == RCC_D_PACK) S->x->c.npack++; }
    }
    if (!s->nbind) return;
    l = RCC_xnewlctx(S, S->x->c.lc);
    l->sc = s;
    l->old = s->lcur;
    s->lcur = l;
    for (i = 0; i < s->nbind; i++) {
        if (s->bind[i]->kind == RCC_D_PACK) S->x->c.npack++;
        if (s->bind[i]->name) RCC_bind(S, s->bind[i]->name, s->bind[i], 0);
    }
}

/* Goes one level deeper into templates, which must end somewhere. */
static void RCC_xnest(RCC_State *S, uint32_t loc) {
    if (++S->x->instdepth > 900 || RCC_deep(S)) RCC_error(S, loc, "templates are nested too deeply");
}

/* Continues parsing at p, in scope sc, until RCC_xrestorecx. */
static void RCC_xenter(RCC_State *S, RCC_Cx *save, RCC_Scp *sc, RCC_Tok *p) {
    RCC_Cx *c = &S->x->c;
    RCC_xsavecx(S, save);
    c->sc = sc;
    c->lc = NULL;
    c->pidx = -1;
    c->nogt = c->uneval = c->imm = c->dep = c->noinst = c->sizeof_ = c->local = c->noacc = c->defer = c->trait = 0;
    c->thisn = NULL;
    c->npack = c->tpbase = 0;
    c->thisty = NULL;
    c->lam = NULL;
    c->infn = NULL;
    c->fr = NULL;
    S->level = 1;
    RCC_xbindscope(S, sc);
    if (!c->lc) RCC_xnewlctx(S, NULL);
    S->x->serial++;
    if (p) RCC_xseek(S, p);
}

/* ---- errors that only mean "no match" ---- */


static void RCC_xonerror(RCC_State *S) {
    if (S->x && S->x->soft) longjmp(S->x->soft->jb, 1);
}

static void RCC_xsoftin(RCC_State *S, RCC_Soft *s) {
    RCC_xsavecx(S, &s->cx);
    s->fnstk = S->x->fnstk;
    s->la = S->x->la;
    s->instdepth = S->x->instdepth;
    s->linkc = S->x->linkc;
    s->expl = S->x->expl;
    s->cur = S->cur;
    s->depth = S->x->depth;
    s->cerr = S->x->cerr;
    s->cdepth = S->x->cdepth;
    s->nobj = S->x->nobj;
    s->nheap = S->x->nheap;
    s->cframe = S->x->cframe;
    s->cmem = S->x->cmem;
    s->maxsteps = S->x->maxsteps;
    s->up = S->x->soft;
    S->x->soft = s;
}

/* Leaves the innermost such place; after a failure, everything is put back. */
static void RCC_xsoftout(RCC_State *S, RCC_Soft *s, int failed) {
    S->x->soft = s->up;
    if (!failed) return;
    while (S->x->fnstk != s->fnstk) { RCC_dropfunc(S, S->f, 0); RCC_xpopfn(S); }
    S->x->instdepth = s->instdepth;
    S->x->depth = s->depth;
    S->x->cerr = s->cerr;
    S->x->cdepth = s->cdepth;
    S->x->nobj = s->nobj;
    while (S->x->nheap > s->nheap) free(S->x->heap[--S->x->nheap].p);
    S->x->cframe = s->cframe;
    RCC_xcfreeto(S, s->cmem);
    S->x->maxsteps = s->maxsteps;
    S->x->linkc = s->linkc;
    S->x->expl = s->expl;
    S->cur = s->cur;
    S->x->la = s->la;
    RCC_xrestorecx(S, &s->cx);
}
#define RCC_TRY(S, s) (RCC_xsoftin(S, &(s)), !setjmp((s).jb))

/* Where the compiler was when an error happened inside a template. */
typedef struct RCC_Note { struct RCC_Note *up; const char *what; uint32_t loc; } RCC_Note;
