/* Modules (C++20). What a module interface compiles to for its users is a file
   NAME.rcm in the current directory: the directives in front of the module
   and its headers and imports as they were written, then its own declarations
   with all macros expanded. An import reads that file at its place, so the
   names of modules are told apart by the position of what declares them. */

typedef struct { RCC_Sym *y, *fam; int fam1; uint8_t loaded, init; } RCC_Mod; /* y: "m" or "m:part"; fam1: the first of the same module */
typedef struct { int from, to, mod, depth, up; } RCC_Reg;  /* tokens that belong to a module, or (0) to none */
typedef struct { int from, to, exp; } RCC_Imp;

struct RCC_Mods {
    RCC_Mod m[256];   /* m[0]: code that belongs to no module */
    RCC_Reg r[600];
    RCC_Imp i[1000];
    int nm, nr, ni, nopen;
    int ctx, self, priv; /* the module whose text is being read; that of this file; where its private part begins */
    uint8_t raw, iface;  /* macros are expanded already; this file has users */
    const char *gmf; int64_t ngmf; /* directives in front of the module */
    RCC_Buf head;        /* the text that users read first */
    RCC_Decl **init; int ninit, cinit;
};

static struct RCC_Mods *RCC_xmods(RCC_State *S) {
    if (!S->x->mods) { S->x->mods = RCC_alloc(S, &S->perm, sizeof *S->x->mods); S->x->mods->nm = 1; }
    return S->x->mods;
}

static int RCC_xmodid(RCC_State *S, const char *name) {
    struct RCC_Mods *M = RCC_xmods(S);
    RCC_Sym *y = RCC_intern(S, name);
    int i;
    for (i = 1; i < M->nm; i++) if (M->m[i].y == y) return i;
    if (M->nm == 256) RCC_error(S, S->tok.loc, "too many modules");
    i = M->nm++;
    M->m[i].y = y;
    M->m[i].fam = RCC_intern(S, RCC_fmt(S, "%.*s", (int)strcspn(name, ":"), name));
    for (M->m[i].fam1 = 1; M->m[M->m[i].fam1].fam != M->m[i].fam; M->m[i].fam1++) {}
    return i;
}

static void RCC_xregion(RCC_State *S, int from, int mod, int depth) {
    struct RCC_Mods *M = S->x->mods;
    RCC_Reg *r = &M->r[M->nr];
    if (M->nr == 600) RCC_error(S, S->tok.loc, "too many modules");
    r->from = from;
    r->to = 0x7fffffff;
    r->mod = mod;
    r->depth = depth;
    r->up = M->ctx;
    M->nr++;
    if (depth) M->nopen++;
}

/* The token n does not come from the files that were open at the depth of a region any more. */
static void RCC_xregionend(RCC_State *S, int n) {
    struct RCC_Mods *M = S->x->mods;
    int i;
    for (i = M->nr; i-- > 0; )
        if (M->r[i].depth && M->r[i].to == 0x7fffffff && S->ninc < M->r[i].depth) { M->r[i].to = n; M->ctx = M->r[i].up; M->nopen--; }
}

/* Reads a.b:c and the ';' after it. t: the token it starts with, or the word in front of it. */
static const char *RCC_xmodname(RCC_State *S, uint32_t loc, int fam) {
    struct RCC_Mods *M = RCC_xmods(S);
    char b[512];
    size_t n = 0;
    RCC_Tok t;
    const char *s;
    int part = 0, k;
    for (;;) {
        RCC_pp(S, &t);
        if (t.k == ';' || t.k == RCC_T_EOF || t.k == '[') break;
        if (t.k == ':') { if (part++) RCC_error(S, t.loc, "unexpected ':'"); if (!n && fam) n = (size_t)snprintf(b, sizeof b, "%.200s", M->m[fam].fam->name); }
        else if (t.k != RCC_T_ID && t.k != '.' && t.k < RCC_T_KW) RCC_error(S, t.loc, "expected the name of a module");
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        k = RCC_spell(&t, &s);
        if (n + (size_t)k > 250) RCC_error(S, t.loc, "the name of the module is too long");
        memcpy(b + n, s, (size_t)k);
        n += (size_t)k;
    }
    while (t.k != ';') { if (t.k == RCC_T_EOF) RCC_error(S, loc, "expected ';'"); RCC_pp(S, &t); } /* attributes */
    if (!n || b[0] == ':' || b[n - 1] == ':' || b[n - 1] == '.') RCC_error(S, loc, "expected the name of a module");
    return RCC_strn(S, b, n);
}

static const char *RCC_xmodfile(RCC_State *S, const char *name) {
    char *f = RCC_strn(S, RCC_fmt(S, "%s.rcm", name), strlen(name) + 4), *p = strchr(f, ':');
    if (p) *p = '-';
    return f;
}

/* import NAME; the text of the module comes next, as the tokens from n on. */
static void RCC_ximport(RCC_State *S, const char *name, int exp, int n, uint32_t loc) {
    struct RCC_Mods *M = S->x->mods;
    int id = RCC_xmodid(S, name);
    const char *file = RCC_xmodfile(S, name);
    RCC_File *f;
    if (M->ni == 1000) RCC_error(S, loc, "too many imports");
    M->i[M->ni].from = M->ctx;
    M->i[M->ni].to = id;
    M->i[M->ni++].exp = exp;
    if (M->ctx == M->self && M->self) RCC_puts(S, &M->head, RCC_fmt(S, "%simport %s;\n", exp ? "export " : "", name));
    if (M->m[id].loaded == 1) RCC_error(S, loc, "module '%s' imports itself", name);
    if (M->m[id].loaded) return;
    f = RCC_open(S, file, -1);
    if (!f) f = RCC_findfile(S, loc, file, (int)strlen(file), 1, 0);
    if (!f && (!strcmp(name, "std") || !strcmp(name, "std.compat"))) { /* the headers do as well */
        static const char *const h[] = {"algorithm", "any", "array", "atomic", "barrier", "bit", "bitset", "charconv", "chrono", "compare", "complex", "concepts", "condition_variable",
            "coroutine", "deque", "exception", "execution", "expected", "filesystem", "flat_map", "flat_set", "format", "forward_list", "fstream", "functional", "future", "generator",
            "initializer_list", "iomanip", "ios", "iosfwd", "iostream", "istream", "iterator", "latch", "limits", "list", "locale", "map", "mdspan", "memory", "memory_resource", "mutex",
            "new", "numbers", "numeric", "optional", "ostream", "print", "queue", "random", "ranges", "ratio", "regex", "scoped_allocator", "semaphore", "set", "shared_mutex",
            "source_location", "span", "spanstream", "sstream", "stack", "stacktrace", "stdexcept", "stdfloat", "stop_token", "streambuf", "string", "string_view", "strstream",
            "syncstream", "system_error", "thread", "tuple", "type_traits", "typeindex", "typeinfo", "unordered_map", "unordered_set", "utility", "valarray", "variant", "vector",
            "cassert", "cctype", "cerrno", "cfenv", "cfloat", "cinttypes", "climits", "clocale", "cmath", "csetjmp", "csignal", "cstdarg", "cstddef", "cstdint", "cstdio", "cstdlib",
            "cstring", "ctime", "cuchar", "cwchar", "cwctype"};
        RCC_Buf b = {0};
        size_t i;
        for (i = 0; i < sizeof h / sizeof *h; i++) if (strcmp(h[i], "strstream")) RCC_puts(S, &b, RCC_fmt(S, "#if __has_include(<%s>)\n#include <%s>\n#endif\n", h[i], h[i]));
        RCC_putz(S, &b, "");
        f = RCC_new_file(S, "<std>", b.p, b.n - 1);
        f->sys = 1;
        M->m[id].fam1 = 0;
    }
    if (!f) RCC_error(S, loc, "module '%s' is not compiled yet: there is no file '%s'", name, file);
    M->m[id].loaded = M->m[id].fam1 ? 1 : 2;
    RCC_xregion(S, n, 0, S->ninc + 1);
    RCC_push_file(S, f);
    if (M->m[id].fam1) M->ctx = id;
}

/* The line of the token t, the next one of the file, may be a directive about
   modules: then this reads it and returns 1. */
static int RCC_xmodline(RCC_State *S, RCC_Tok *t, int n) {
    struct RCC_Mods *M = S->x->mods;
    const char *p = S->p, *w, *name;
    const RCC_Inc *in = &S->inc[S->ninc - 1];
    int exp = 0, len, q;
    uint32_t loc = t->loc;
    if (S->nctx) return 0;
    w = t->u.id->name;
    if (t->u.id == S->x->y_export) {
        while (*p == ' ' || *p == '\t') p++;
        if (!(!strncmp(p, "module", 6) || !strncmp(p, "import", 6)) || S->cls[(uint8_t)p[6]] & (RCC_C_ID | RCC_C_DIG)) return 0;
        w = *p == 'm' ? "module" : "import";
        p += 6;
        exp = 1;
    }
    while (*p == ' ' || *p == '\t') p++;
    if (!(S->cls[(uint8_t)*p] & RCC_C_ID) && *p != ':' && *p != '"' && !(*w == 'i' ? *p == '<' : *p == ';')) return 0;
    if (*p == ':' && p[1] == ':') return 0;
    S->p = p;
    M = RCC_xmods(S);
    if (*w == 'i') {
        if (*p == '<' || *p == '"') { /* the same as #include, except that it is read once */
            len = RCC_header_name(S, &name, &q);
            name = RCC_strn(S, name, (size_t)len);
            while (*S->p && *S->p != '\n' && *S->p != ';') S->p++;
            if (*S->p != ';') RCC_error(S, loc, "expected ';'");
            S->p++;
            if (M->ctx == M->self && M->self) RCC_puts(S, &M->head, RCC_fmt(S, q ? "import \"%s\";\n" : "import <%s>;\n", name));
            len = S->ninc;
            RCC_include(S, loc, name, (int)strlen(name), q, 0, 0);
            if (S->ninc > len) { S->inc[S->ninc - 1].f->once = 1; RCC_xregion(S, n, 0, S->ninc); }
            return 1;
        }
        name = RCC_xmodname(S, loc, M->ctx);
        RCC_ximport(S, name, exp, n, loc);
        return 1;
    }
    if (*p == '"') { /* made by RCC_xmodwrite: the beginning or end of the module's own text */
        RCC_lex(S, t);
        M->raw = t->len > 2;
        if (M->raw) RCC_xregion(S, n, M->ctx, S->ninc);
        else { M->r[M->nr - 1].to = n; M->nopen--; M->m[M->ctx].loaded = 2; }
        RCC_lex(S, t);
        return 1;
    }
    if (*p == ';') {
        S->p = p + 1;
        M->gmf = S->p;
        return 1;
    }
    if (S->ninc != 1) RCC_error(S, loc, "a module cannot be declared in a header");
    if (*p == ':') { /* module :private; */
        RCC_xmodname(S, loc, M->self);
        if (!M->iface) RCC_error(S, loc, "only the interface of a module has a private part");
        M->priv = n;
        return 1;
    }
    if (M->self) RCC_error(S, loc, "a file can only belong to one module");
    if (M->gmf) { M->ngmf = in->f->buf + (loc - in->f->base) - M->gmf; RCC_put(S, &M->head, M->gmf, (size_t)M->ngmf); }
    if (M->head.n && M->head.p[M->head.n - 1] != '\n') RCC_puts(S, &M->head, "\n");
    name = RCC_xmodname(S, loc, 0);
    M->iface = (uint8_t)(exp || strchr(name, ':') != NULL);
    M->self = M->ctx = RCC_xmodid(S, name);
    M->m[M->self].loaded = 1;
    if (!M->iface) { /* it sees everything in the interface */
        M->self = M->ctx = RCC_xmodid(S, RCC_fmt(S, "%s:", name));
        RCC_xregion(S, n, M->self, 0);
        M->m[RCC_xmodid(S, name)].loaded = 0;
        RCC_ximport(S, name, 0, n, loc);
    } else RCC_xregion(S, n, M->self, 0);
    return 1;
}

/* The next token of the file, for RCC_xtokens. */
static void RCC_xnexttok(RCC_State *S, RCC_Tok *t, int n) {
    struct RCC_XState *x = S->x;
    for (;;) {
        if (x->mods && x->mods->raw) { RCC_lex(S, t); if (t->k == RCC_T_ID && t->u.id->kw) t->k = t->u.id->kw; }
        else RCC_pp(S, t);
        if (x->mods && x->mods->nopen) RCC_xregionend(S, n);
        if (t->k != RCC_T_ID || !(t->fl & RCC_F_BOL) || S->std < 2020) return;
        if ((t->u.id != x->y_module && t->u.id != x->y_import && t->u.id != x->y_export) || !RCC_xmodline(S, t, n)) return;
    }
}

/* ---- which names are visible ---- */

/* The module that the current position belongs to. */
static int RCC_xmodhere(RCC_State *S) {
    struct RCC_Mods *M = S->x->mods;
    int64_t at = RCC_POS(S) - S->x->toks;
    int i;
    if (!M) return 0;
    if (at < 0 || at >= S->x->ntoks) return M->m[M->self].fam1 ? M->self : 0;
    for (i = M->nr; i-- > 0; ) if (at >= M->r[i].from && at < M->r[i].to) return M->r[i].mod;
    return 0;
}

static int RCC_xmodfam(const struct RCC_Mods *M, int m) { return m ? M->m[m].fam1 : 0; }

/* Does code in the module a see what the modules of the family fam export? */
static int RCC_ximports(const struct RCC_Mods *M, int a, int fam, int all, int depth) {
    int i;
    for (i = 0; i < M->ni; i++) {
        if (depth ? M->i[i].from != a || !(all || M->i[i].exp) : M->i[i].from != a) continue;
        if (RCC_xmodfam(M, M->i[i].to) == fam) return 1;
        if (depth < 40 && RCC_ximports(M, M->i[i].to, fam, RCC_xmodfam(M, a) && RCC_xmodfam(M, M->i[i].to) == RCC_xmodfam(M, a), depth + 1)) return 1;
    }
    return 0;
}

/* 0: names declared in the family fam are hidden here; 1: only those that are exported are visible; 2: all */
static int RCC_xmodsees(RCC_State *S, int fam) {
    int here;
    if (!fam) return 2;
    here = RCC_xmodhere(S);
    if (RCC_xmodfam(S->x->mods, here) == fam) return 2;
    if (RCC_ximports(S->x->mods, here, fam, 0, 0)) return S->x->inadl ? 2 : 1; /* it also finds what belongs to the module of an argument */
    return S->x->inadl && RCC_ximports(S->x->mods, S->x->mods->self, fam, 0, 0) ? 2 : 0;
}

/* Is what is declared here part of another file? */
static int RCC_xforeign(RCC_State *S) {
    int here = RCC_xmodhere(S);
    return here && here != S->x->mods->self;
}

/* ---- what several files declare ---- */

/* Headers that reach a file through different modules may define the same
   things. The definitions are the same then, so all but the first are skipped. */
static int RCC_xmerging(RCC_State *S) {
    const struct RCC_Mods *M = S->x->mods;
    int64_t at = RCC_POS(S) - S->x->toks;
    uint32_t loc = S->tok.loc;
    const RCC_File *f = S->inc[0].f;
    int i;
    if (at < 0 || at >= S->x->ntoks) return 0;
    for (i = M->nr; i-- > 0; ) if (at >= M->r[i].from && at < M->r[i].to) return !M->r[i].mod || M->r[i].mod != M->self;
    return !f || loc < f->base || loc > f->base + f->size;
}

static void RCC_xredef(RCC_State *S, uint32_t loc, const char *name) {
    S->x->merged = 1;
    RCC_error(S, loc, "redefinition of '%s'", name);
}

static void RCC_xmergedecl(RCC_State *S) {
    struct RCC_XState *x = S->x;
    RCC_Soft s;
    RCC_Tok *volatile st = RCC_POS(S);
    volatile uint8_t exporting = x->exporting, nomod = x->nomod;
    x->merged = 0;
    if (RCC_TRY(S, s)) {
        RCC_xdeclaration1(S);
        RCC_xsoftout(S, &s, 0);
        x->merged = 0;
        return;
    }
    RCC_xsoftout(S, &s, 1);
    x->exporting = exporting;
    x->nomod = nomod;
    RCC_xseek(S, st);
    if (!x->merged) { RCC_xdeclaration1(S); return; } /* reports the error */
    x->merged = 0;
    if (st->k == RCC_K_typedef) while (S->tok.k != ';' && S->tok.k != RCC_T_EOF) { if (S->tok.k == '{' || S->tok.k == '(') RCC_xskip(S); else RCC_next(S); }
    else RCC_xskipdecl(S);
}

/* ---- export ---- */

static void RCC_xexport(RCC_State *S) {
    struct RCC_XState *x = S->x;
    uint32_t loc = S->tok.loc;
    uint8_t old = x->exporting;
    RCC_next(S);
    if (S->std < 2011 && S->tok.k == RCC_K_template) { RCC_warn(S, loc, "'export' is ignored: templates are only usable in files that contain them"); RCC_xdeclaration(S); return; }
    if (S->std < 2020) RCC_error(S, loc, S->std < 2011 ? "expected a template after 'export'" : "'export' needs -std=c++20 or later (or c++03, for templates)");
    if (!RCC_xmodhere(S)) RCC_error(S, loc, "only the interface of a module can export something");
    if (old) RCC_error(S, loc, "'export' inside 'export'");
    x->exporting = 1;
    if (S->tok.k == '{') {
        RCC_next(S);
        while (S->tok.k != '}') { if (S->tok.k == RCC_T_EOF) RCC_expect(S, '}'); RCC_xdeclaration(S); }
        RCC_next(S);
    } else RCC_xdeclaration(S);
    x->exporting = old;
}

/* ---- the file for the users of a module ---- */

/* The macros that the module defines itself are no business of its users. */
static void RCC_xmodmacros(RCC_State *S, RCC_Buf *b, const char *how) {
    const char *p = S->x->mods->gmf, *e = p + S->x->mods->ngmf, *q;
    while (p && p < e) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#') {
            for (p++; *p == ' ' || *p == '\t'; p++) {}
            if (!strncmp(p, "define", 6) && (p[6] == ' ' || p[6] == '\t')) {
                for (p += 6; *p == ' ' || *p == '\t'; p++) {}
                for (q = p; S->cls[(uint8_t)*q] & (RCC_C_ID | RCC_C_DIG); q++) {}
                RCC_puts(S, b, RCC_fmt(S, "#pragma %s_macro(\"%.*s\")\n", how, (int)(q - p), p));
            }
        }
        while (p < e && *p != '\n') p++;
        p++;
    }
}

static void RCC_xmodwrite(RCC_State *S) {
    struct RCC_Mods *M = S->x->mods;
    RCC_Buf b = {0};
    const char *s, *file;
    FILE *f;
    int i, k, n, r, first = 1;
    if (!M || !M->iface) return;
    RCC_xmodmacros(S, &b, "push");
    if (M->head.n) RCC_put(S, &b, M->head.p, M->head.n);
    RCC_xmodmacros(S, &b, "pop");
    RCC_puts(S, &b, "module \"m\";\n");
    n = M->priv ? M->priv : S->x->ntoks;
    for (i = 0; i < n; i++) {
        RCC_Tok t = S->x->toks[i];
        for (r = M->nr; r-- > 0 && !(i >= M->r[r].from && i < M->r[r].to); ) {}
        if (r < 0 || M->r[r].mod != M->self) continue;
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        RCC_puts(S, &b, first || t.fl & RCC_F_BOL ? "\n" : t.fl & RCC_F_GLUE ? "" : " ");
        first = 0;
        k = RCC_spell(&t, &s);
        RCC_put(S, &b, s, (size_t)k);
    }
    RCC_puts(S, &b, "\nmodule \"\";\n");
    file = RCC_xmodfile(S, M->m[M->self].y->name);
    f = fopen(file, "wb");
    r = f && fwrite(b.p, 1, b.n, f) == b.n;
    if (f && fclose(f)) r = 0;
    free(b.p);
    if (!r) RCC_error(S, 0, "cannot write '%s'", file);
}

/* ---- initialization ---- */

/* The function that prepares the module m; those who import it call it first. */
static RCC_Decl *RCC_xmodinit(RCC_State *S, int m) {
    const char *s = S->x->mods->m[m].y->name;
    RCC_Buf b = {0};
    RCC_Decl *d;
    int part = 0;
    RCC_puts(S, &b, "_ZGI");
    while (*s) {
        size_t n = strcspn(s, ".:");
        RCC_puts(S, &b, RCC_fmt(S, part ? "WP%d%.*s" : "W%d%.*s", (int)n, (int)n, s));
        part = s[n] == ':';
        s += n + (s[n] != 0);
    }
    RCC_putz(S, &b, "");
    d = RCC_xinitfn(S, b.p, NULL);
    free(b.p);
    d->is_static = 0;
    return d;
}

static void RCC_xinitarray(RCC_State *S, RCC_Decl *fn) {
    size_t at = S->sec[RCC_INITARR].d.n;
    char z[8] = {0};
    RCC_put(S, &S->sec[RCC_INITARR].d, z, 8);
    if (S->sec[RCC_INITARR].align < 8) S->sec[RCC_INITARR].align = 8;
    RCC_addrel(S, RCC_INITARR, at, RCC_R_ABS64, RCC_link(S, fn), 0);
}

/* fn runs before main, after what this file imports is ready. */
static void RCC_xatstart(RCC_State *S, RCC_Decl *fn) {
    struct RCC_Mods *M = S->x->mods;
    if (M && M->iface) { RCC_GROW(S, M->init, M->ninit, M->cinit); M->init[M->ninit++] = fn; }
    else RCC_xinitarray(S, fn);
}

/* end 0: before anything is compiled; 1: after it */
static void RCC_xmodstart(RCC_State *S, int end) {
    struct RCC_Mods *M = S->x->mods;
    int i;
    if (!M) return;
    if (!end) {
        for (i = 0; i < M->ni; i++) if (M->i[i].from == M->self && RCC_xmodfam(M, M->i[i].to) && !M->m[M->i[i].to].init) { M->m[M->i[i].to].init = 1; RCC_xatstart(S, RCC_xmodinit(S, M->i[i].to)); }
        return;
    }
    if (!M->iface) return;
    {
        RCC_Decl *d = RCC_xmodinit(S, M->self), *g = RCC_xspecial(S, "__rxx_module_ready", RCC_D_VAR, S->x->t_char, RCC_SP_GUARD);
        g->defined = g->is_static = 1;
        g->cstate = 4;
        RCC_xoncefn(S, d, g, M->init, M->ninit);
        RCC_xneed(S, d);
        RCC_xinitarray(S, d);
    }
    RCC_xmodwrite(S);
}
