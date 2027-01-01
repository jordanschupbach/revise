/* Lexer and preprocessor. */

enum { RCC_C_ID = 1, RCC_C_DIG = 2, RCC_C_WS = 4 };

static const char RCC_kwnames[] =
#define RCC_X(k) #k "\0"
    RCC_KEYWORDS(RCC_X)
#undef RCC_X
    ;

/* Alternative spellings of keywords. */
static const char *const RCC_kwalias[][2] = {
    {"__const", "const"}, {"__const__", "const"}, {"__volatile", "volatile"},
    {"__volatile__", "volatile"}, {"__restrict", "restrict"}, {"__restrict__", "restrict"},
    {"__inline", "inline"}, {"__inline__", "inline"}, {"__signed", "signed"},
    {"__signed__", "signed"}, {"__typeof", "typeof"}, {"__typeof__", "typeof"},
    {"__asm", "asm"}, {"__asm__", "asm"}, {"__attribute", "__attribute__"},
    {"__thread", "_Thread_local"}, {"__alignof", "_Alignof"}, {"__alignof__", "_Alignof"},
    {"__complex__", "_Complex"}, {"__PRETTY_FUNCTION__", "__FUNCTION__"}};

/* What each version made a keyword. Names that the older versions reserve are
   not left as identifiers there. gnu: GNU modes have it anyway. */
static const struct { const char *name, *as; short year, gnu; } RCC_stdkw[] = {
    {"inline", "__inline", 1999, 1}, {"restrict", "__restrict", 1999, 0}, {"_Bool", NULL, 1999, 1}, {"_Complex", "__complex__", 1999, 1}, {"__func__", NULL, 1999, 1},
    {"_Alignas", NULL, 2011, 1}, {"_Alignof", "__alignof", 2011, 1}, {"_Static_assert", NULL, 2011, 1}, {"_Generic", NULL, 2011, 1},
    {"_Noreturn", NULL, 2011, 1}, {"_Atomic", NULL, 2011, 1}, {"_Thread_local", "__thread", 2011, 1},
    {"bool", "_Bool", 2023, 0}, {"static_assert", "_Static_assert", 2023, 0}, {"thread_local", "_Thread_local", 2023, 0}, {"alignas", "_Alignas", 2023, 0},
    {"alignof", "_Alignof", 2023, 0}, {"typeof", "__typeof", 2023, 1}, {"typeof_unqual", NULL, 2023, 0}, {"nullptr", NULL, 2023, 0}, {"true", NULL, 2023, 0},
    {"false", NULL, 2023, 0}, {"constexpr", NULL, 2023, 0}, {"_BitInt", NULL, 2023, 1}, {"asm", "__asm", 9999, 1}};

static const char *RCC_kwname(int kw) {
    const char *k = RCC_kwnames;
    for (; kw > RCC_T_KW; kw--) k += strlen(k) + 1;
    return k;
}

/* Sets the keywords of the version of C in use. The table is read backwards:
   later entries stand for earlier ones. */
static void RCC_stdkeywords(RCC_State *S) {
    static const uint16_t own[] = {RCC_K__Bool, RCC_K___func__, RCC_K__Alignas, RCC_K__Static_assert, RCC_K__Generic, RCC_K__Noreturn, RCC_K__Atomic,
                                   RCC_K_typeof_unqual, RCC_K__BitInt, RCC_K_nullptr, RCC_K_true, RCC_K_false, RCC_K_constexpr};
    int i, j;
    for (j = 0; j < (int)(sizeof own / sizeof *own); j++) RCC_intern(S, RCC_kwname(own[j]))->kw = own[j];
    for (i = (int)(sizeof RCC_stdkw / sizeof *RCC_stdkw) - 1; i >= 0; i--) {
        RCC_Sym *y = RCC_intern(S, RCC_stdkw[i].name);
        int on = S->std >= RCC_stdkw[i].year || (S->gnu && RCC_stdkw[i].gnu);
        if (RCC_stdkw[i].as) y->kw = RCC_intern(S, RCC_stdkw[i].as)->kw;
        if (on) continue;
        y->kw = y->name[0] == '_' ? RCC_K___rcc_later : 0;
        if (RCC_stdkw[i].year < 9999) y->later = (uint16_t)RCC_stdkw[i].year;
    }
}

static const char RCC_punct2[] = "<<>><=>===!=&&||++--->";
static const char RCC_punct3[] = "+=-=*=/=%=&=|=^=";

static void RCC_lex_init(RCC_State *S) {
    int c;
    const char *k;
    size_t i;
    for (c = 0; c < 256; c++) {
        int al = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || c >= 128;
        S->cls[c] = (uint8_t)(al ? RCC_C_ID : c >= '0' && c <= '9' ? RCC_C_DIG
                              : c == ' ' || (c >= 9 && c <= 13 && c != '\n') ? RCC_C_WS : 0);
    }
    S->msyms = 4095;
    S->syms = RCC_xrealloc(S, NULL, 4096 * sizeof *S->syms);
    memset(S->syms, 0, 4096 * sizeof *S->syms);
    for (k = RCC_kwnames, c = RCC_T_KW; *k; k += strlen(k) + 1, c++) RCC_intern(S, k)->kw = (uint16_t)c;
    for (i = 0; i < sizeof RCC_kwalias / sizeof *RCC_kwalias; i++)
        RCC_intern(S, RCC_kwalias[i][0])->kw = RCC_intern(S, RCC_kwalias[i][1])->kw;
    S->id_defined = RCC_intern(S, "defined");
    S->id_va_args = RCC_intern(S, "__VA_ARGS__");
    S->id_va_opt = RCC_intern(S, "__VA_OPT__");
    S->id_has_embed = RCC_intern(S, "__has_embed");
    S->id_has_include = RCC_intern(S, "__has_include");
    S->id_has_next = RCC_intern(S, "__has_include_next");
    S->id_has_attr = RCC_intern(S, "__has_attribute");
    S->id_pragma = RCC_intern(S, "_Pragma");
    S->id_has_cattr = RCC_intern(S, "__has_c_attribute");
    S->id_has_builtin = RCC_intern(S, "__has_builtin");
    S->nextbase = 1;
}

/* The length of a backslash and the end of the line behind it, or 0. Blanks may be between them. */
static int RCC_splicelen(const char *r) {
    const char *p = r + 1;
    if (*r != '\\') return 0;
    while (*p == ' ' || *p == '\t') p++;
    return *p == '\n' ? (int)(p - r) + 1 : *p == '\r' && p[1] == '\n' ? (int)(p - r) + 2 : 0;
}

/* Joins lines that end in a backslash. Newlines are moved to the end of the
   joined line, so that line numbers and the file size stay the same. */
static void RCC_splice(char *s) {
    char *r = strchr(s, '\\'), *w;
    int pend = 0, n;
    while (r && !RCC_splicelen(r)) r = strchr(r + 1, '\\');
    if (!r) return;
    for (w = r; *r;) {
        if (*r == '\\' && (n = RCC_splicelen(r)) != 0) {
            r += n;
            pend++;
        } else if (!pend) { /* up to the next backslash */
            char *e = strchr(r + 1, '\\');
            size_t k = e ? (size_t)(e - r) : strlen(r);
            memmove(w, r, k);
            w += k;
            r += k;
        } else if (*r == '\n') {
            for (; pend; pend--) *w++ = '\n';
            *w++ = *r++;
        } else {
            *w++ = *r++;
        }
    }
    while (w < r) *w++ = '\n';
}

/* ??( and the like, which the strict modes had until C17 and C++14. */
static void RCC_trigraphs(char *s) {
    static const char from[] = "=(/)'<!>-", to[] = "#[\\]^{|}~";
    char *w = s = strstr(s, "??");
    const char *t;
    if (!s) return;
    while (*s) {
        if (*s == '?' && s[1] == '?' && s[2] && (t = strchr(from, s[2])) != NULL) { *w++ = to[t - from]; s += 3; }
        else *w++ = *s++;
    }
    while (w < s) *w++ = ' ';
}

static RCC_File *RCC_new_file(RCC_State *S, const char *path, char *buf, size_t size) {
    RCC_File *f = RCC_alloc(S, &S->perm, sizeof *f);
    f->path = path;
    f->buf = buf;
    f->size = (uint32_t)size;
    f->base = S->nextbase;
    f->dir = -1;
    S->nextbase += (uint32_t)size + 2;
    if (!S->gnu && S->std < (RCC_CXX(S) ? 2017 : 2023)) RCC_trigraphs(buf);
    RCC_splice(buf);
    RCC_GROW(S, S->filetab, S->nfilev, S->cfilev);
    S->filetab[S->nfilev++] = f;
    return f;
}

static void RCC_push_file(RCC_State *S, RCC_File *f) {
    RCC_Inc *i;
    if (S->ninc) S->inc[S->ninc - 1].p = S->p;
    if (S->ninc > 200) RCC_error(S, S->tok.loc, "#include nested too deeply");
    RCC_GROW(S, S->inc, S->ninc, S->cinc);
    i = &S->inc[S->ninc++];
    memset(i, 0, sizeof *i);
    i->f = f;
    i->ifbase = S->nifs;
    S->p = f->buf;
    S->bol = 1;
}

static const char *RCC_skip_comment(RCC_State *S, const char *p) {
    const char *q = p;
    while ((q = strchr(q, '*')) != NULL)
        if (*++q == '/') return q + 1;
    RCC_error(S, S->inc[S->ninc - 1].f->base + (uint32_t)(p - S->inc[S->ninc - 1].f->buf), "unterminated comment");
    return p;
}

/* Reads one raw token. Newlines only produce a token inside directives. */
static uint32_t RCC_getchar(RCC_State *S, const char **pp, int wide, int *raw, uint32_t loc);

/* The rare spellings. A name with \u in it, which becomes UTF-8: */
static RCC_Sym *RCC_uname(RCC_State *S, const char *s, const char **p) {
    RCC_Buf b = {0};
    struct RCC_Uname *u;
    RCC_Sym *y;
    int raw;
    *p = s;
    for (;;) {
        if (S->cls[(uint8_t)*s] & (RCC_C_ID | RCC_C_DIG)) RCC_put(S, &b, s++, 1);
        else if (*s == '\\' && (s[1] | 32) == 'u') RCC_pututf8(S, &b, RCC_getchar(S, &s, 1, &raw, RCC_LEXLOC(S, s)));
        else break;
    }
    RCC_putint(S, &b, 0, 1);
    y = RCC_intern(S, b.p);
    free(b.p);
    u = RCC_alloc(S, &S->perm, sizeof *u);
    u->y = y;
    u->text = RCC_strn(S, *p, (size_t)(s - *p));
    u->next = S->unames;
    S->unames = u;
    *p = s;
    return y;
}

/* ... and a number with digit separators. */
static int RCC_unsep(RCC_State *S, RCC_Tok *t, const char *s, const char *e) {
    RCC_Buf b = {0};
    size_t n;
    RCC_since(S, RCC_LEXLOC(S, s), 2023, 2014, 0, "a digit separator");
    for (; s < e; s++) if (*s != '\'') RCC_put(S, &b, s, 1);
    t->k = RCC_T_NUM;
    t->u.s = RCC_strn(S, b.p, n = b.n);
    free(b.p);
    return (int)n;
}

static void RCC_lex(RCC_State *S, RCC_Tok *t) {
    const char *p = S->p, *s;
    const uint8_t *cls = S->cls;
    RCC_File *f = S->inc[S->ninc - 1].f;
    int c, k, len = 0, fl = S->bol ? RCC_F_BOL : 0;
    S->bol = 0;
again:
    while (*p == ' ' || *p == '\t') { p++; fl |= RCC_F_SPACE; }
    s = p;
    c = (uint8_t)*p++;
    if (cls[c] & RCC_C_ID) {
        uint32_t h = RCC_HASH(RCC_HASH0, c);
        while (cls[(uint8_t)*p] & (RCC_C_ID | RCC_C_DIG)) { h = RCC_HASH(h, *p); p++; }
        if (*p == '"' && p[-1] == 'R' && p - s <= 3 && (len = RCC_EXT_LEX(S, t, s, &p)) != 0) goto done; /* raw string */
        if (RCC_CXX(S) && s > f->buf && (s[-1] == '"' || s[-1] == '\'') && !(fl & RCC_F_SPACE)) fl |= RCC_F_GLUE; /* literal suffix */
        if ((*p == '"' || (*p == '\'' && (p - s == 1 || S->std >= (RCC_CXX(S) ? 2017 : 2023)))) && p - s <= 2 && (c == 'L' || ((c == 'u' || c == 'U') && S->std >= (S->gnu && !RCC_CXX(S) ? 1999 : 2011)))) {
            if (p - s == 1 || (s[1] == '8' && c == 'u')) { c = (uint8_t)*p++; goto quote; }
        }
        t->k = RCC_T_ID;
        if (*p == '\\' && (p[1] | 32) == 'u' && S->std >= 1998) { t->u.id = RCC_uname(S, s, &p); len = t->u.id->len; }
        else t->u.id = RCC_intern_h(S, s, (int)(p - s), h);
        goto done;
    }
    k = c;
    switch (c) {
    case 0:
        if ((uint32_t)(s - f->buf) < f->size) goto again; /* stray NUL */
        p--;
        k = S->indir ? RCC_T_NL : RCC_T_EOF;
        break;
    case '\n':
        if (S->indir) { p--; k = RCC_T_NL; break; }
        fl |= RCC_F_BOL;
        goto again;
    case '\r': case '\f': case '\v':
        fl |= RCC_F_SPACE;
        goto again;
    case '/':
        if (*p == '/') {
            if (S->std < 1999) RCC_since(S, f->base + (uint32_t)(s - f->buf), 1999, 1998, 1, "a // comment");
            while (*p && *p != '\n') p++;
            fl |= RCC_F_SPACE;
            goto again;
        }
        if (*p == '*') {
            p = RCC_skip_comment(S, p + 1);
            fl |= RCC_F_SPACE;
            goto again;
        }
        if (*p == '=') { p++; k = RCC_T_DIVA; }
        break;
    case '.':
        if (p[0] == '.' && p[1] == '.') { p += 2; k = RCC_T_ELLIPSIS; break; }
        if (RCC_CXX(S) && *p == '*') { p++; k = RCC_T_DOTSTAR; break; }
        if (!(cls[(uint8_t)*p] & RCC_C_DIG)) break;
        /* fall through */
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
        for (;; p++) {
            c = (uint8_t)*p;
            if ((c == 'e' || c == 'E' || c == 'p' || c == 'P') && (p[1] == '+' || p[1] == '-')) p++;
            else if (!(cls[c] & (RCC_C_ID | RCC_C_DIG)) && c != '.') {
                if ((!RCC_CXX(S) && S->std < 2023) || c != '\'' || !(cls[(uint8_t)p[1]] & (RCC_C_ID | RCC_C_DIG))) break;
                fl |= RCC_F_GLUE; /* digit separator */
            }
        }
        if (fl & RCC_F_GLUE) { len = RCC_unsep(S, t, s, p); goto done; }
        k = RCC_T_NUM;
        break;
    case '"': case '\'':
    quote:
        while (*p != c) {
            if (*p == '\\' && p[1]) p++;
            if (*p == '\n' || !*p) {
                /* only an error if the token is really used, e.g. not in #error */
                t->k = RCC_T_OTHER;
                t->u.s = s;
                p = s + 1;
                goto done;
            }
            p++;
        }
        p++;
        k = c == '"' ? RCC_T_STR : RCC_T_CHR;
        break;
    case '<':
        if (*p == '<') { p++; k = RCC_T_SHL; if (*p == '=') { p++; k = RCC_T_SHLA; } }
        else if (*p == '=') { p++; k = RCC_T_LE; if (*p == '>' && RCC_CXX(S) && S->std >= 2020) { p++; k = RCC_T_CMP3; } }
        else if (*p == ':' && !(RCC_CXX(S) && p[1] == ':' && p[2] != ':' && p[2] != '>')) { p++; k = '['; }
        else if (*p == '%') { p++; k = '{'; }
        break;
    case '>':
        if (RCC_CXX(S) && s > f->buf && s[-1] == '>' && !(fl & RCC_F_SPACE)) fl |= RCC_F_GLUE;
        if (*p == '>' && (!RCC_CXX(S) || S->inif)) { p++; k = RCC_T_SHR; if (*p == '=') { p++; k = RCC_T_SHRA; } }
        else if (*p == '=') { p++; k = RCC_T_GE; }
        break;
    case '%':
        if (*p == '=') { p++; k = RCC_T_MODA; }
        else if (*p == '>') { p++; k = '}'; }
        else if (*p == ':') { p++; k = '#'; if (p[0] == '%' && p[1] == ':') { p += 2; k = RCC_T_PASTE; } }
        break;
    case ':':
        if (*p == '>') { p++; k = ']'; }
        else if (RCC_CXX(S) && *p == ':') { p++; k = RCC_T_SCOPE; }
        break;
    case '=': if (*p == '=') { p++; k = RCC_T_EQ; } break;
    case '!': if (*p == '=') { p++; k = RCC_T_NE; } break;
    case '*': if (*p == '=') { p++; k = RCC_T_MULA; } break;
    case '^': if (*p == '=') { p++; k = RCC_T_XORA; } break;
    case '#': if (*p == '#') { p++; k = RCC_T_PASTE; } break;
    case '+':
        if (*p == '+') { p++; k = RCC_T_INC; }
        else if (*p == '=') { p++; k = RCC_T_ADDA; }
        break;
    case '-':
        if (*p == '-') { p++; k = RCC_T_DEC; }
        else if (*p == '>') { p++; k = RCC_T_ARROW; if (RCC_CXX(S) && *p == '*') { p++; k = RCC_T_ARROWSTAR; } }
        else if (*p == '=') { p++; k = RCC_T_SUBA; }
        break;
    case '&':
        if (*p == '&') { p++; k = RCC_T_LAND; }
        else if (*p == '=') { p++; k = RCC_T_ANDA; }
        break;
    case '|':
        if (*p == '|') { p++; k = RCC_T_LOR; }
        else if (*p == '=') { p++; k = RCC_T_ORA; }
        break;
    case '(': case ')': case '[': case ']': case '{': case '}': case ',': case ';':
    case '?': case '~':
        break;
    case '\\':
        if ((*p | 32) == 'u' && S->std >= 1998) {
            t->k = RCC_T_ID;
            t->u.id = RCC_uname(S, s, &p);
            len = t->u.id->len;
            goto done;
        }
        /* fall through */
    default:
        k = RCC_T_OTHER;
    }
    t->k = (uint16_t)k;
    t->u.s = s;
done:
    t->fl = (uint16_t)fl;
    t->loc = f->base + (uint32_t)(s - f->buf);
    t->len = len ? len : (int)(p - s);
    S->p = p;
}

static int RCC_spell(const RCC_Tok *t, const char **s) {
    int k = t->k;
    static const char ascii[] = "!\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";
    if (k == RCC_T_ID) { *s = t->u.id->name; return t->u.id->len; }
    if (k == RCC_T_NUM || k == RCC_T_STR || k == RCC_T_CHR || k == RCC_T_OTHER) { *s = t->u.s; return t->len; }
    if (k > 32 && k < 127) { *s = ascii + k - 33; return 1; }
    if (k == RCC_T_ELLIPSIS) { *s = "..."; return 3; }
    if (k == RCC_T_SCOPE) { *s = "::"; return 2; }
    if (k == RCC_T_DOTSTAR) { *s = ".*"; return 2; }
    if (k == RCC_T_ARROWSTAR) { *s = "->*"; return 3; }
    if (k == RCC_T_CMP3) { *s = "<=>"; return 3; }
    if (k == RCC_T_PASTE) { *s = "##"; return 2; }
    if (k == RCC_T_SHLA) { *s = "<<="; return 3; }
    if (k == RCC_T_SHRA) { *s = ">>="; return 3; }
    if (k >= RCC_T_SHL && k <= RCC_T_ARROW) { *s = RCC_punct2 + 2 * (k - RCC_T_SHL); return 2; }
    if (k >= RCC_T_ADDA && k < RCC_T_SHLA) { *s = RCC_punct3 + 2 * (k - RCC_T_ADDA); return 2; }
    *s = "";
    return 0;
}

/* ---- macro expansion ---- */

static void RCC_directive(RCC_State *S);

static void RCC_push_ctx(RCC_State *S, RCC_Tok *t, int n, RCC_Macro *m) {
    RCC_Ctx *c;
    RCC_GROW(S, S->ctx, S->nctx, S->cctx);
    c = &S->ctx[S->nctx++];
    c->cur = t;
    c->end = t + n;
    c->m = m;
    if (m) m->busy = 1;
}

static void RCC_pop_ctx(RCC_State *S) {
    RCC_Ctx *c = &S->ctx[--S->nctx];
    if (c->m) c->m->busy = 0;
}

static void RCC_pushtok(RCC_State *S, const RCC_Tok *t) {
    RCC_GROW(S, S->tv, S->ntv, S->ctv);
    S->tv[S->ntv++] = *t;
}

/* Moves the tokens collected since index base out of the shared vector. */
static RCC_Tok *RCC_taketoks(RCC_State *S, RCC_Arena *A, int base, int *n) {
    RCC_Tok *r;
    *n = S->ntv - base;
    r = RCC_alloc(S, A, (size_t)(*n + 1) * sizeof *r);
    if (*n) memcpy(r, S->tv + base, (size_t)*n * sizeof *r);
    S->ntv = base;
    return r;
}

/* Lexes one token from a string that outlives it. */
static void RCC_lexstr(RCC_State *S, const char *s, size_t n, RCC_Tok *t) {
    const char *p = S->p;
    RCC_File f, *old = S->inc[S->ninc - 1].f;
    int bol = S->bol, dir = S->indir;
    memset(&f, 0, sizeof f);
    f.buf = (char *)s;
    f.size = (uint32_t)n;
    S->inc[S->ninc - 1].f = &f;
    S->p = s;
    S->bol = 0;
    S->indir = 1;
    RCC_lex(S, t);
    if (S->p != s + n && t->k != RCC_T_NL) t->k = RCC_T_EOF;
    S->inc[S->ninc - 1].f = old;
    S->p = p;
    S->bol = bol;
    S->indir = dir;
}

static void RCC_paste(RCC_State *S, RCC_Tok *l, const RCC_Tok *r) {
    const char *a, *b;
    int fl = l->fl, n = RCC_spell(l, &a), m = RCC_spell(r, &b);
    char *s = RCC_alloc(S, &S->perm, (size_t)(n + m + 1));
    uint32_t loc = l->loc;
    memcpy(s, a, (size_t)n);
    memcpy(s + n, b, (size_t)m);
    RCC_lexstr(S, s, (size_t)(n + m), l);
    if (l->k == RCC_T_EOF) RCC_error(S, S->exploc, "pasting \"%.*s\" and \"%.*s\" does not give a valid token", n, a, m, b);
    l->fl = (uint16_t)fl;
    l->loc = loc;
}

static void RCC_stringify(RCC_State *S, const RCC_Tok *a, int n, RCC_Tok *out) {
    RCC_Buf b = {0};
    int i, j, len;
    const char *s;
    RCC_puts(S, &b, "\"");
    for (i = 0; i < n; i++) {
        if (i && a[i].fl & (RCC_F_SPACE | RCC_F_BOL)) RCC_puts(S, &b, " ");
        len = RCC_spell(&a[i], &s);
        if (a[i].k == RCC_T_ID && S->unames) { /* \u00c1 stays as it was written */
            const struct RCC_Uname *u = S->unames;
            while (u && u->y != a[i].u.id) u = u->next;
            if (u) { s = u->text; len = (int)strlen(s); }
        }
        for (j = 0; j < len; j++) {
            if ((a[i].k == RCC_T_STR || a[i].k == RCC_T_CHR) && (s[j] == '"' || s[j] == '\\')) RCC_puts(S, &b, "\\");
            RCC_put(S, &b, s + j, 1);
        }
    }
    RCC_puts(S, &b, "\"");
    out->k = RCC_T_STR;
    out->len = (int)b.n;
    out->u.s = RCC_strn(S, b.p, b.n);
    free(b.p);
}

static void RCC_pp(RCC_State *S, RCC_Tok *t);

/* Next token without macro expansion, for collecting macro arguments. */
static void RCC_rawtok(RCC_State *S, RCC_Tok *t) {
    while (S->nctx) {
        RCC_Ctx *c = &S->ctx[S->nctx - 1];
        if (c->cur < c->end) { *t = *c->cur++; return; }
        RCC_pop_ctx(S);
    }
    for (;;) {
        RCC_lex(S, t);
        if (t->k != '#' || !(t->fl & RCC_F_BOL) || S->indir) return;
        RCC_directive(S);
    }
}

static int RCC_at_paren(RCC_State *S) {
    const char *p = S->p;
    RCC_Tok t;
    int bol = S->bol;
    while (S->nctx) {
        RCC_Ctx *c = &S->ctx[S->nctx - 1];
        if (c->cur < c->end) return c->cur->k == '(';
        RCC_pop_ctx(S);
    }
    while (*p == ' ') p++;
    if (*p == '(') return 1;
    if (S->cls[(uint8_t)*p] & (RCC_C_ID | RCC_C_DIG) || *p == ';' || *p == ')' || *p == ',') return 0;
    RCC_lex(S, &t);
    S->p = p;
    S->bol = bol;
    return t.k == '(';
}

static void RCC_onetok(RCC_State *S, int k, const char *s) {
    RCC_Tok *t = RCC_alloc(S, &S->toks, sizeof *t);
    t->k = (uint16_t)k;
    t->u.s = RCC_strn(S, s, strlen(s));
    t->len = (int)strlen(s);
    RCC_push_ctx(S, t, 1, NULL);
}

static void RCC_builtin_macro(RCC_State *S, int which) {
    static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char b[600];
    RCC_File *f;
    int line;
    time_t now;
    struct tm *tm;
    switch (which) {
    case 1:
        line = RCC_line_at(S, S->exploc, NULL);
        if (S->linefile || S->linedelta) line += S->linedelta;
        snprintf(b, sizeof b, "%d", line);
        RCC_onetok(S, RCC_T_NUM, b);
        return;
    case 2:
        f = S->inc[S->ninc - 1].f;
        snprintf(b, sizeof b, "\"%s\"", S->linefile ? S->linefile : f->path);
        for (line = 0; b[line]; line++) if (b[line] == '\\') b[line] = '/';
        break;
    case 3:
        snprintf(b, sizeof b, "%d", S->counter++);
        RCC_onetok(S, RCC_T_NUM, b);
        return;
    default:
        now = time(NULL);
        tm = localtime(&now);
        if (which == 4) snprintf(b, sizeof b, "\"%.3s %2d %d\"", mon + 3 * tm->tm_mon, tm->tm_mday, 1900 + tm->tm_year);
        else snprintf(b, sizeof b, "\"%02d:%02d:%02d\"", tm->tm_hour, tm->tm_min, tm->tm_sec);
    }
    RCC_onetok(S, RCC_T_STR, b);
}

typedef struct { RCC_Tok *t, *x; int n, nx; } RCC_MArg;

static void RCC_expand_arg(RCC_State *S, RCC_MArg *a) {
    int base = S->ntv;
    RCC_Tok t, *b;
    /* the sentinel stops both expansion and lookahead for '(' */
    b = RCC_alloc(S, &S->toks, (size_t)(a->n + 1) * sizeof *b);
    memcpy(b, a->t, (size_t)a->n * sizeof *b);
    b[a->n].k = RCC_T_CTXEND;
    RCC_push_ctx(S, b, a->n + 1, NULL);
    for (;;) {
        RCC_pp(S, &t);
        if (t.k == RCC_T_CTXEND) break;
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        RCC_pushtok(S, &t);
    }
    while (S->ctx[S->nctx - 1].end != b + a->n + 1) RCC_pop_ctx(S);
    RCC_pop_ctx(S);
    a->x = RCC_taketoks(S, &S->toks, base, &a->nx);
    if (a->nx) a->x[0].fl = (uint16_t)((a->x[0].fl & RCC_F_NOEXP) | (a->t[0].fl & RCC_F_SPACE));
}

/* Appends the body of m to the pending tokens, with the arguments in place. */
static void RCC_subst(RCC_State *S, const RCC_Macro *m, RCC_MArg *args, const RCC_Tok *body, int nbody) {
    int i, j, n, base = S->ntv;
    const RCC_Tok *out;
    RCC_Tok x;
    for (i = 0; i < nbody; i++) {
        const RCC_Tok *b = &body[i];
        int pasted = i && b[-1].k == RCC_T_PASTE, before = i + 1 < nbody && b[1].k == RCC_T_PASTE;
        if (b->k == RCC_T_PASTE && i && i + 1 < nbody && m->haspaste) continue;
        if (b->k == RCC_T_STRPARAM) {
            x = *b;
            RCC_stringify(S, args[b->len].t, args[b->len].n, &x);
            out = &x;
            n = 1;
        } else if (b->k == RCC_T_PARAM) {
            RCC_MArg *a = &args[b->len];
            /* GNU extension: ", ## __VA_ARGS__" drops the comma if empty */
            if (pasted && m->variadic && b->len == m->nparam - 1 && i > 1 && b[-2].k == ',') {
                if (!a->n) { if (S->ntv > base) S->ntv--; continue; }
                pasted = 0;
                if (!a->x) RCC_expand_arg(S, a);
                out = a->x;
                n = a->nx;
            } else if (pasted || before) {
                out = a->t;
                n = a->n;
            } else {
                if (!a->x) RCC_expand_arg(S, a);
                out = a->x;
                n = a->nx;
            }
        } else {
            out = b;
            n = 1;
        }
        /* An empty operand of ## acts as a placemarker. */
        if (pasted && !n) continue;
        if (!n && (before || b->fl & RCC_F_SPACE)) { /* white space around nothing counts too */
            x = *b;
            x.k = RCC_T_OTHER;
            x.u.s = "";
            x.len = 0;
            RCC_pushtok(S, &x);
            continue;
        }
        for (j = 0; j < n; j++) {
            x = out[j];
            if (!j) x.fl = (uint16_t)((x.fl & (RCC_F_NOEXP | RCC_F_GLUE)) | (b->fl & RCC_F_SPACE));
            if (!j && pasted && S->ntv > base) RCC_paste(S, &S->tv[S->ntv - 1], &x);
            else RCC_pushtok(S, &x);
        }
    }
}

/* Resolves the __VA_OPT__(...) in a body: its contents stay if there are variable arguments. */
static RCC_Tok *RCC_vaopt(RCC_State *S, const RCC_Macro *m, RCC_MArg *args, const RCC_Tok *body, int *n) {
    RCC_MArg *a = &args[m->nparam - 1];
    int i, j, k, d, base = S->ntv;
    RCC_Tok x, *q;
    if (!a->x) RCC_expand_arg(S, a);
    for (i = 0; i < *n; i++) {
        x = body[i];
        if ((x.k != RCC_T_PARAM && x.k != RCC_T_STRPARAM) || x.len >= 0) { RCC_pushtok(S, &x); continue; }
        for (d = 0, j = i + 1; j < *n; j++) {
            if (body[j].k == '(') d++;
            if (body[j].k == ')' && !--d) break;
        }
        if (j >= *n || body[i + 1].k != '(') RCC_error(S, S->exploc, "expected '(...)' after __VA_OPT__");
        if (x.k == RCC_T_STRPARAM) {
            d = S->ntv;
            if (a->nx) RCC_subst(S, m, args, body + i + 2, j - i - 2);
            q = RCC_taketoks(S, &S->toks, d, &k);
            RCC_stringify(S, q, k, &x);
            RCC_pushtok(S, &x);
        } else if (!a->nx || j == i + 2) {
            x.k = RCC_T_OTHER;
            x.u.s = "";
            x.len = 0;
            RCC_pushtok(S, &x);
        } else {
            for (k = i + 2; k < j; k++) {
                x = body[k];
                if (k == i + 2) x.fl = (uint16_t)((x.fl & ~RCC_F_SPACE) | (body[i].fl & RCC_F_SPACE));
                RCC_pushtok(S, &x);
            }
        }
        i = j;
    }
    return RCC_taketoks(S, &S->toks, base, n);
}

/* Expands the macro named by t. Returns 0 if t must be left alone. */
static int RCC_expand(RCC_State *S, RCC_Tok *t) {
    RCC_Macro *m = t->u.id->macro;
    RCC_MArg small[8], *args = small;
    RCC_Tok *body, *out, x;
    int i, j, n, d, base, depth, nargs = 0, start, sp = t->fl & (RCC_F_SPACE | RCC_F_BOL);
    if (m->busy) { t->fl |= RCC_F_NOEXP; return 0; }
    if (!S->nctx) { S->exploc = t->loc; if (!S->ntv) RCC_reset(&S->toks); }
    if (m->builtin) { RCC_builtin_macro(S, m->builtin); return 1; }
    body = m->body;
    if (m->nparam < 0) {
        if (!m->haspaste) {
            if (m->nbody) body[0].fl = (uint16_t)((body[0].fl & RCC_F_NOEXP) | sp);
            RCC_push_ctx(S, body, m->nbody, m);
            return 1;
        }
    } else {
        if (!RCC_at_paren(S)) return 0;
        RCC_rawtok(S, &x);
        if (m->nparam > 8) args = RCC_alloc(S, &S->toks, (size_t)m->nparam * sizeof *args);
        start = base = S->ntv;
        for (depth = 0;;) {
            RCC_rawtok(S, &x);
            if (x.k == RCC_T_EOF || x.k == RCC_T_CTXEND || (x.k == RCC_T_NL && S->indir))
                RCC_error(S, S->exploc, "unterminated call of macro '%s'", t->u.id->name);
            if (!depth && (x.k == ')' || (x.k == ',' && !(m->variadic && nargs == m->nparam - 1)))) {
                if (nargs < m->nparam) { args[nargs].n = S->ntv - start; args[nargs].x = NULL; }
                else if (x.k == ',' || nargs || S->ntv > base)
                    RCC_error(S, S->exploc, "too many arguments to macro '%s'", t->u.id->name);
                nargs++;
                start = S->ntv;
                if (x.k == ')') break;
                continue;
            }
            if (x.k == '(') depth++;
            if (x.k == ')') depth--;
            RCC_pushtok(S, &x);
        }
        if (nargs < m->nparam) {
            if (nargs != m->nparam - 1 || !m->variadic)
                RCC_error(S, S->exploc, "too few arguments to macro '%s'", t->u.id->name);
            args[nargs].n = 0;
            args[nargs].x = NULL;
            nargs++;
        }
        out = RCC_taketoks(S, &S->toks, base, &n);
        for (i = 0; i < m->nparam; i++) { args[i].t = out; out += args[i].n; }
    }
    n = m->nbody;
    if (m->hasopt) body = RCC_vaopt(S, m, args, body, &n);
    base = S->ntv;
    RCC_subst(S, m, args, body, n);
    for (i = j = base, d = 0; i < S->ntv; i++) { /* drop left-over placemarkers */
        if (S->tv[i].k == RCC_T_NL) continue;
        d |= S->tv[i].fl & RCC_F_SPACE;
        if (S->tv[i].k == RCC_T_OTHER && !S->tv[i].len) continue;
        S->tv[j] = S->tv[i];
        S->tv[j++].fl |= (uint16_t)d;
        d = 0;
    }
    S->ntv = j;
    out = RCC_taketoks(S, &S->toks, base, &n);
    if (n) out[0].fl = (uint16_t)((out[0].fl & RCC_F_NOEXP) | sp);
    RCC_push_ctx(S, out, n, m);
    return 1;
}

static int RCC_include(RCC_State *S, uint32_t loc, const char *name, int len, int quoted, int next, int probe);

/* Reads "name" or <name>, possibly from a macro. Returns the length. */
static int RCC_header_name(RCC_State *S, const char **name, int *quoted) {
    RCC_Tok t;
    const char *p = S->p, *q;
    RCC_Buf b = {0};
    if (!S->nctx) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '<' || *p == '"') {
            int c = *p == '<' ? '>' : '"';
            for (q = p + 1; *q && *q != '\n' && *q != c; q++) {}
            if (*q == c) { *name = p + 1; *quoted = c == '"'; S->p = q + 1; return (int)(q - p - 1); }
        }
    }
    RCC_pp(S, &t);
    if (t.k == RCC_T_STR) { *name = t.u.s + 1; *quoted = 1; return t.len - 2; }
    if (t.k != '<') RCC_error(S, t.loc, "expected a header name");
    for (;;) {
        RCC_pp(S, &t);
        if (t.k == '>' || t.k == RCC_T_NL) break;
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        if (t.fl & RCC_F_SPACE) RCC_puts(S, &b, " ");
        { int n = RCC_spell(&t, &q); RCC_put(S, &b, q, (size_t)n); }
    }
    *quoted = 0;
    *name = RCC_strn(S, b.p ? b.p : "", b.n);
    free(b.p);
    return (int)strlen(*name);
}

static int RCC_find_builtin(const RCC_Sym *y);

/* Handles "defined" and the __has_* operators inside #if. */
static int RCC_embed(RCC_State *S, uint32_t loc, RCC_Tok *t, int probe);

static int RCC_if_operator(RCC_State *S, RCC_Tok *t) {
    RCC_Sym *y = t->u.id;
    RCC_Tok x;
    int paren, v = 0;
    if (y == S->id_defined) {
        RCC_rawtok(S, &x);
        paren = x.k == '(';
        if (paren) RCC_rawtok(S, &x);
        if (x.k != RCC_T_ID) RCC_error(S, t->loc, "expected a name after 'defined'");
        v = x.u.id->macro || x.u.id == S->id_has_include || x.u.id == S->id_has_next || x.u.id == S->id_has_attr || x.u.id == S->id_has_embed || x.u.id == S->id_has_cattr || x.u.id == S->id_has_builtin;
        if (paren) RCC_rawtok(S, &x);
    } else if (y == S->id_has_include || y == S->id_has_next) {
        const char *name;
        int q, n;
        RCC_rawtok(S, &x);
        n = RCC_header_name(S, &name, &q);
        v = RCC_include(S, t->loc, name, n, q, y == S->id_has_next, 1);
        RCC_rawtok(S, &x);
    } else if (y == S->id_has_embed) {
        RCC_rawtok(S, &x);
        v = RCC_embed(S, t->loc, &x, 1);
    } else if (y == S->id_has_attr || y == S->id_has_builtin || y == S->id_has_cattr) {
        RCC_rawtok(S, &x);
        RCC_rawtok(S, &x);
        if (y == S->id_has_cattr && x.k == RCC_T_ID && !RCC_EXT_HASATTR(S, x.u.id, v)) {
            static const char *const at[] = {"deprecated\000201904L", "fallthrough\000201904L", "maybe_unused\000201904L", "nodiscard\000202003L", "noreturn\000202202L", "_Noreturn\000202202L", "unsequenced\000202207L", "reproducible\000202207L"};
            const char *s = x.u.id->name;
            size_t j, k = strlen(s);
            if (k > 4 && s[0] == '_' && s[1] == '_') { s += 2; k -= 4; }
            for (j = 0; j < sizeof at / sizeof *at; j++) if (strlen(at[j]) == k && !memcmp(at[j], s, k)) v = (int)atol(at[j] + k + 1);
        }
        if (y == S->id_has_builtin && x.k == RCC_T_ID) v = RCC_find_builtin(x.u.id) != 0 || RCC_EXT_BUILTIN(S, x.u.id);
        while (x.k != ')' && x.k != RCC_T_EOF) RCC_rawtok(S, &x);
    } else {
        return 0;
    }
    t->k = RCC_T_NUM;
    t->u.s = v > 1 ? RCC_fmt(S, "%dL", v) : v ? "1" : "0";
    t->len = (int)strlen(t->u.s);
    return 1;
}

static void RCC_checkif(RCC_State *S, const RCC_Inc *i) {
    if (S->nifs > i->ifbase) RCC_error(S, i->f->base + (uint32_t)S->ifs[S->nifs - 1] / 4, "unterminated #if");
}

static void RCC_pragma(RCC_State *S);

/* _Pragma("text"), wherever it appears, acts like #pragma text. */
static void RCC_pragma_op(RCC_State *S) {
    RCC_Tok t;
    RCC_Ctx *ctx = S->ctx;
    int nctx = S->nctx, cctx = S->cctx, i, n = 0;
    const char *p;
    char *b;
    RCC_rawtok(S, &t);
    if (t.k == '(') RCC_pp(S, &t); /* it may come from a macro */
    if (t.k != RCC_T_STR) RCC_error(S, t.loc, "expected a string in _Pragma");
    b = RCC_alloc(S, &S->perm, (size_t)t.len + 1);
    for (i = 1; i < t.len - 1; i++) {
        if (t.u.s[i] == '\\') i++;
        b[n++] = t.u.s[i];
    }
    b[n] = '\n';
    RCC_rawtok(S, &t);
    p = S->p; /* the pragma reads its text like a line of its own */
    S->p = b;
    S->ctx = NULL;
    S->nctx = S->cctx = 0;
    S->indir = 1;
    RCC_pragma(S);
    S->indir = 0;
    free(S->ctx);
    S->ctx = ctx;
    S->nctx = nctx;
    S->cctx = cctx;
    S->p = p;
}

static void RCC_end_file(RCC_State *S) {
    RCC_Inc *i = &S->inc[--S->ninc];
    RCC_checkif(S, i);
    if (i->gs == 2) i->f->guard = i->guard;
    S->p = S->inc[S->ninc - 1].p;
    S->bol = 1;
}

/* Next fully preprocessed token. */
static void RCC_pp(RCC_State *S, RCC_Tok *t) {
    for (;;) {
        if (S->nctx) {
            RCC_Ctx *c = &S->ctx[S->nctx - 1];
            if (c->cur == c->end) { RCC_pop_ctx(S); continue; }
            *t = *c->cur++;
            t->loc = S->exploc;
        } else {
            RCC_lex(S, t);
            if (t->k == '#' && t->fl & RCC_F_BOL && !S->indir) { RCC_directive(S); continue; }
            if (t->k == RCC_T_EOF) {
                if (S->ninc > 1) { RCC_end_file(S); continue; }
                RCC_checkif(S, &S->inc[0]);
                return;
            }
            if (S->inc[S->ninc - 1].gs != 1 && !S->indir) S->inc[S->ninc - 1].gs = 3;
        }
        if (t->k == RCC_T_ID) {
            if (t->u.id->macro) {
                if (!(t->fl & RCC_F_NOEXP) && RCC_expand(S, t)) continue;
            } else if (S->inif && RCC_if_operator(S, t)) {
                return;
            } else if (t->u.id == S->id_pragma) {
                RCC_pragma_op(S);
                continue;
            }
            if (t->u.id->kw && !S->inif) t->k = t->u.id->kw;
        } else if (t->k == RCC_T_OTHER && t->len && *t->u.s == '"' && !S->pponly) {
            RCC_error(S, t->loc, "unterminated string");
        }
        return;
    }
}

/* ---- directives ---- */

typedef struct { int64_t v; int u; } RCC_IfVal;
static int64_t RCC_charconst(RCC_State *S, const RCC_Tok *t, int *kind);
static int RCC_intconst(RCC_State *S, const RCC_Tok *t, uint64_t *v, int *suffix, int *dec);

static int RCC_binprec(int k) {
    switch (k) {
    case '*': case '/': case '%': return 11;
    case '+': case '-': return 10;
    case RCC_T_SHL: case RCC_T_SHR: return 9;
    case RCC_T_CMP3: return 8;
    case '<': case '>': case RCC_T_LE: case RCC_T_GE: return 7;
    case RCC_T_EQ: case RCC_T_NE: return 6;
    case '&': return 5;
    case '^': return 4;
    case '|': return 3;
    case RCC_T_LAND: return 2;
    case RCC_T_LOR: return 1;
    default: return 0;
    }
}

static RCC_IfVal RCC_if_expr(RCC_State *S, RCC_Tok *t, int prec, int live) {
    RCC_IfVal a = {0, 0}, b, c;
    int k = t->k, p, suf, dec;
    uint64_t v;
    if (k == '!' || k == '-' || k == '~' || k == '+') {
        RCC_pp(S, t);
        a = RCC_if_expr(S, t, 11, live);
        if (k == '!') { a.v = !a.v; a.u = 0; }
        if (k == '-') a.v = (int64_t)(0 - (uint64_t)a.v);
        if (k == '~') a.v = ~a.v;
    } else if (k == '(') {
        RCC_pp(S, t);
        a = RCC_if_expr(S, t, 0, live);
        if (t->k != ')') RCC_error(S, t->loc, "expected ')' in #if");
        RCC_pp(S, t);
    } else if (k == RCC_T_NUM) {
        if (!RCC_intconst(S, t, &v, &suf, &dec)) RCC_error(S, t->loc, "floating constant in #if");
        a.v = (int64_t)v;
        a.u = (suf & 1) || a.v < 0;
        RCC_pp(S, t);
    } else if (k == RCC_T_CHR) {
        a.v = RCC_charconst(S, t, &suf);
        RCC_pp(S, t);
    } else if (k == RCC_T_ID) {
        a.v = t->u.id->kw == RCC_K_true;
        RCC_pp(S, t);
    } else {
        RCC_error(S, t->loc, "expected a value in #if");
    }
    while ((p = RCC_binprec(t->k)) > prec) {
        k = t->k;
        RCC_pp(S, t);
        b = RCC_if_expr(S, t, p, live && !(k == RCC_T_LAND && !a.v) && !(k == RCC_T_LOR && a.v));
        if (k != RCC_T_SHL && k != RCC_T_SHR && k != RCC_T_LAND && k != RCC_T_LOR) a.u |= b.u;
        switch (k) {
        case '*': a.v = (int64_t)((uint64_t)a.v * (uint64_t)b.v); break;
        case '/': case '%':
            if (!b.v) {
                if (live) RCC_error(S, t->loc, "division by zero in #if");
                break;
            }
            if (a.u) a.v = (int64_t)(k == '/' ? (uint64_t)a.v / (uint64_t)b.v : (uint64_t)a.v % (uint64_t)b.v);
            else if (b.v == -1) a.v = k == '/' ? (int64_t)(0 - (uint64_t)a.v) : 0;
            else a.v = k == '/' ? a.v / b.v : a.v % b.v;
            break;
        case '+': a.v = (int64_t)((uint64_t)a.v + (uint64_t)b.v); break;
        case '-': a.v = (int64_t)((uint64_t)a.v - (uint64_t)b.v); break;
        case RCC_T_SHL: a.v = (int64_t)((uint64_t)a.v << (b.v & 63)); break;
        case RCC_T_SHR: a.v = a.u ? (int64_t)((uint64_t)a.v >> (b.v & 63)) : a.v >> (b.v & 63); break;
        case '<': a.v = a.u ? (uint64_t)a.v < (uint64_t)b.v : a.v < b.v; a.u = 0; break;
        case '>': a.v = a.u ? (uint64_t)a.v > (uint64_t)b.v : a.v > b.v; a.u = 0; break;
        case RCC_T_LE: a.v = a.u ? (uint64_t)a.v <= (uint64_t)b.v : a.v <= b.v; a.u = 0; break;
        case RCC_T_GE: a.v = a.u ? (uint64_t)a.v >= (uint64_t)b.v : a.v >= b.v; a.u = 0; break;
        case RCC_T_EQ: a.v = a.v == b.v; a.u = 0; break;
        case RCC_T_NE: a.v = a.v != b.v; a.u = 0; break;
        case '&': a.v &= b.v; break;
        case '^': a.v ^= b.v; break;
        case '|': a.v |= b.v; break;
        case RCC_T_LAND: a.v = a.v && b.v; a.u = 0; break;
        case RCC_T_LOR: a.v = a.v || b.v; a.u = 0; break;
        }
    }
    if (!prec && t->k == '?') {
        RCC_pp(S, t);
        b = RCC_if_expr(S, t, 0, live && a.v);
        if (t->k != ':') RCC_error(S, t->loc, "expected ':' in #if");
        RCC_pp(S, t);
        c = RCC_if_expr(S, t, 0, live && !a.v);
        b.u = c.u = b.u | c.u;
        a = a.v ? b : c;
    }
    return a;
}

static int RCC_eval_if(RCC_State *S) {
    RCC_Tok t;
    RCC_IfVal v;
    S->inif = 1;
    RCC_pp(S, &t);
    v = RCC_if_expr(S, &t, 0, 1);
    if (t.k != RCC_T_NL) RCC_error(S, t.loc, "unexpected token after #if expression");
    S->inif = 0;
    return v.v != 0;
}

/* Skips a group that is not compiled. Stops after the '#' and name of the
   directive that ends it, and returns that name. */
static RCC_Sym *RCC_skip_group(RCC_State *S) {
    const char *p = S->p;
    int depth = 0, c;
    RCC_File *f = S->inc[S->ninc - 1].f;
    for (;;) {
        /* p is inside a line: go to its end */
        while ((c = *p) != '\n') {
            if (c == '/' && p[1] == '*') { p = RCC_skip_comment(S, p + 2); continue; }
            if (c == '/' && p[1] == '/') { while (*p && *p != '\n') p++; continue; }
            if (c == '"' || c == '\'') {
                const char *q = p + 1;
                while (*q && *q != c && *q != '\n') q += *q == '\\' && q[1] && q[1] != '\n' ? 2 : 1;
                p = *q == c ? q + 1 : p + 1;
                continue;
            }
            if (!c) {
                if ((uint32_t)(p - f->buf) < f->size) { p++; continue; }
                S->p = p;
                RCC_end_file(S);
                return NULL;
            }
            p++;
        }
        do p++; while (S->cls[(uint8_t)*p] & RCC_C_WS || *p == '\n');
        if (*p == '/' && p[1] == '*') { p = RCC_skip_comment(S, p + 2); while (*p == ' ') p++; }
        if (*p == '#') {
            RCC_Tok t;
            S->p = p + 1;
            S->indir = 1;
            RCC_lex(S, &t);
            S->indir = 0;
            p = S->p;
            if (t.k == RCC_T_ID) {
                const char *n = t.u.id->name;
                if (n[0] == 'i' && n[1] == 'f') depth++;
                else if (!strcmp(n, "endif")) { if (!depth--) return t.u.id; }
                else if (!depth && n[0] == 'e' && n[1] == 'l') return t.u.id;
            }
        }
    }
}

/* Entries of S->ifs: bit 0 = a branch was taken, bit 1 = #else was seen, and
   the file offset of the #if above that. */
static void RCC_skip_false(RCC_State *S) {
    for (;;) {
        RCC_Sym *y = RCC_skip_group(S);
        int *top = &S->ifs[S->nifs - 1];
        S->indir = 1;
        if (!y) return;
        if (!strcmp(y->name, "endif")) {
            RCC_Inc *i = &S->inc[S->ninc - 1];
            S->nifs--;
            if (i->gs == 1 && S->nifs == i->ifbase) i->gs = 2;
            return;
        }
        if (S->nifs == S->inc[S->ninc - 1].ifbase + 1) S->inc[S->ninc - 1].gs = 3;
        if (*top & 2) RCC_error(S, S->inc[S->ninc - 1].f->base + (uint32_t)(S->p - S->inc[S->ninc - 1].f->buf), "#%s after #else", y->name);
        if (!strcmp(y->name, "else")) {
            *top |= 2;
            if (!(*top & 1)) { *top |= 1; return; }
        } else if (!(*top & 1)) {
            int v;
            if (!strcmp(y->name, "elif")) {
                v = RCC_eval_if(S);
            } else { /* elifdef, elifndef */
                RCC_Tok t;
                RCC_since(S, S->inc[S->ninc - 1].f->base + (uint32_t)(S->p - S->inc[S->ninc - 1].f->buf), 2023, 2023, 1, "#elifdef");
                RCC_lex(S, &t);
                v = (t.k == RCC_T_ID && t.u.id->macro) == !strcmp(y->name, "elifdef");
            }
            if (v) { *top |= 1; return; }
        }
        S->indir = 0;
    }
}

static void RCC_define(RCC_State *S, uint32_t loc) {
    RCC_Macro *m = RCC_alloc(S, &S->perm, sizeof *m);
    RCC_Sym *name, *params[128];
    RCC_Tok t;
    int base = S->ntv, i, sys = S->inc[S->ninc - 1].f->sys;
    RCC_lex(S, &t);
    if (t.k != RCC_T_ID) RCC_error(S, loc, "expected a macro name");
    name = t.u.id;
    m->nparam = -1;
    if (*S->p == '(') {
        S->p++;
        m->nparam = 0;
        for (;;) {
            RCC_lex(S, &t);
            if (t.k == ')') break;
            if (m->nparam == 127) RCC_error(S, t.loc, "too many macro parameters");
            if (t.k == RCC_T_ELLIPSIS) {
                params[m->nparam++] = S->id_va_args;
                m->variadic = 1;
                RCC_since(S, t.loc, 1999, 2011, 1, "a macro with '...'");
            } else if (t.k == RCC_T_ID) {
                params[m->nparam++] = t.u.id;
            } else {
                RCC_error(S, t.loc, "expected a macro parameter");
            }
            RCC_lex(S, &t);
            if (t.k == RCC_T_ELLIPSIS) { m->variadic = 1; RCC_lex(S, &t); }
            if (t.k == ')') break;
            if (t.k != ',') RCC_error(S, t.loc, "expected ',' or ')'");
        }
    }
    for (;;) {
        RCC_lex(S, &t);
        if (t.k == RCC_T_NL) break;
        if (t.k == RCC_T_PASTE) m->haspaste = 1;
        if (sys) t.fl |= RCC_F_SYS;
        if (t.k == RCC_T_ID)
            for (i = 0; i < m->nparam; i++)
                if (params[i] == t.u.id) {
                    t.k = RCC_T_PARAM;
                    t.len = i;
                    if (S->ntv > base && S->tv[S->ntv - 1].k == '#') {
                        t.k = RCC_T_STRPARAM;
                        t.fl = S->tv[--S->ntv].fl;
                    }
                    break;
                }
        if (t.k == RCC_T_ID && m->variadic && t.u.id == S->id_va_opt) {
            RCC_since(S, t.loc, 2023, 2020, 1, "__VA_OPT__");
            m->hasopt = 1;
            t.k = RCC_T_PARAM;
            if (S->ntv > base && S->tv[S->ntv - 1].k == '#') { t.k = RCC_T_STRPARAM; t.fl = S->tv[--S->ntv].fl; }
            t.len = -1;
        }
        RCC_pushtok(S, &t);
    }
    m->body = RCC_taketoks(S, &S->perm, base, &m->nbody);
    if (name->macro && !name->macro->builtin) { /* redefinition must be identical */
        RCC_Macro *o = name->macro;
        int same = o->nparam == m->nparam && o->nbody == m->nbody;
        for (i = 0; same && i < m->nbody; i++) {
            const char *a, *b;
            int n = RCC_spell(&o->body[i], &a);
            same = o->body[i].k == m->body[i].k && (m->body[i].k >= RCC_T_PARAM || (n == RCC_spell(&m->body[i], &b) && !memcmp(a, b, (size_t)n)));
        }
        if (!same) RCC_warn(S, loc, "macro '%s' redefined", name->name);
    }
    name->macro = m;
}

/* Finds a file by path, reading it at most once. Missing files are cached. */
static RCC_File *RCC_open(RCC_State *S, const char *path, int dir) {
    RCC_Sym *y = RCC_intern(S, path);
    RCC_File *f;
    size_t n;
    char *b;
    for (f = S->files; f; f = f->next)
        if (f->path == y->name) return f->buf ? f : NULL;
    b = RCC_slurp(S, path, &n);
    if (b) {
        f = RCC_new_file(S, y->name, b, n);
    } else {
        f = RCC_alloc(S, &S->perm, sizeof *f);
        f->path = y->name;
    }
    f->dir = dir;
    f->next = S->files;
    S->files = f;
    return b ? f : NULL;
}

static const char *RCC_builtin_header(const char *name, int len);

/* Finds the file that #include or #embed names, or returns NULL. */
static RCC_File *RCC_findfile(RCC_State *S, uint32_t loc, const char *name, int len, int quoted, int next) {
    char path[2048];
    RCC_File *f = NULL, *cur = S->inc[S->ninc - 1].f;
    const char *src;
    int i = 0, n = 0;
    if (len > 1000) RCC_error(S, loc, "header name too long");
    if (*name == '/' || *name == '\\' || (len > 2 && name[1] == ':')) {
        snprintf(path, sizeof path, "%.*s", len, name);
        f = RCC_open(S, path, -1);
    } else if (quoted && !next) {
        for (i = 0; cur->path[i]; i++) if (cur->path[i] == '/' || cur->path[i] == '\\') n = i + 1;
        if (n < 1000) {
            snprintf(path, sizeof path, "%.*s%.*s", n, cur->path, len, name);
            f = RCC_open(S, path, cur->dir);
        }
    }
    i = next ? cur->dir + 1 : 0;
    /* Compiler-owned headers come right after the user's -I directories. */
    for (; !f; i++) {
        const char *d = i < S->nipath ? S->ipath[i] : NULL;
        if (!d) {
            if (i > S->nipath || !S->ipath) break;
            continue;
        }
        if (RCC_EXT_SKIPDIR(S, i)) continue;
        src = RCC_EXT_HEADER(S, i, name, len);
        if (!*d || src) { /* placeholder for the built-in headers */
            if (!src) src = RCC_builtin_header(name, len);
            if (!src) continue;
            snprintf(path, sizeof path, "<rcc>/%.*s", len, name);
            {
                RCC_Sym *y = RCC_intern(S, path);
                for (f = S->files; f && f->path != y->name; f = f->next) {}
                if (!f) {
                    size_t sz = strlen(src);
                    char *b = RCC_xrealloc(S, NULL, sz + 1);
                    memcpy(b, src, sz + 1);
                    f = RCC_new_file(S, y->name, b, sz);
                    f->dir = i;
                    f->next = S->files;
                    S->files = f;
                }
            }
            break;
        }
        snprintf(path, sizeof path, "%.900s/%.*s", d, len, name);
        f = RCC_open(S, path, i);
    }
    return f;
}

/* Has f been read under another name, such as a/../x.h, and said #pragma once? */
static int RCC_isrepeat(RCC_State *S, const RCC_File *f) {
    const RCC_File *o;
    for (o = S->files; o; o = o->next) if (o->once && o != f && o->size == f->size && RCC_samefile(o->path, f->path)) return 1;
    return 0;
}

static int RCC_include(RCC_State *S, uint32_t loc, const char *name, int len, int quoted, int next, int probe) {
    RCC_File *f = RCC_findfile(S, loc, name, len, quoted, next);
    if (probe) return f != NULL;
    if (!f) RCC_error(S, loc, "cannot find header '%.*s'", len, name);
    if (f->dir >= S->nuserinc) f->sys = 1;
    if (f->once || (f->guard && f->guard->macro)) return 1;
    if (RCC_isrepeat(S, f)) { f->once = 1; return 1; }
    RCC_push_file(S, f);
    return 1;
}

static int RCC_attrname(const RCC_Sym *y, const char *name);

/* #embed becomes a file with the numbers as text. t receives the token after its
   parameters. probe: only tells what __has_embed does. */
static int RCC_embed(RCC_State *S, uint32_t loc, RCC_Tok *t, int probe) {
    static const char *const names[] = {"limit", "prefix", "suffix", "if_empty"};
    RCC_Buf par[4], b = {0};
    const char *name;
    int q, n = RCC_header_name(S, &name, &q), k, d, known = 1, inif = S->inif;
    RCC_File *f = RCC_findfile(S, loc, name, n, q, 0);
    uint64_t limit = UINT64_MAX, i;
    memset(par, 0, sizeof par);
    for (RCC_pp(S, t); t->k == RCC_T_ID || t->k >= RCC_T_KW;) {
        for (k = 0; k < 4 && !RCC_attrname(t->u.id, names[k]); k++) {}
        RCC_pp(S, t);
        if (t->k != '(') k = 4;
        if (k == 4) {
            if (!probe) RCC_error(S, t->loc, "unknown parameter of #embed");
            for (known = 0; t->k == RCC_T_ID || t->k >= RCC_T_KW || t->k == ':'; RCC_pp(S, t)) {}
            if (t->k != '(') continue;
        }
        RCC_pp(S, t);
        if (!k) {
            RCC_IfVal v;
            S->inif = 1;
            if (t->k == RCC_T_ID) RCC_if_operator(S, t);
            v = RCC_if_expr(S, t, 0, 1);
            S->inif = inif;
            if (t->k != ')' || (v.v < 0 && !v.u)) RCC_error(S, t->loc, "invalid limit");
            limit = (uint64_t)v.v;
        }
        for (d = 1; t->k != ')' || --d; RCC_pp(S, t)) {
            const char *s;
            if (t->k == RCC_T_NL || t->k == RCC_T_EOF) RCC_error(S, t->loc, "expected ')'");
            if (t->k == '(') d++;
            if (t->k >= RCC_T_KW) t->k = RCC_T_ID;
            q = RCC_spell(t, &s);
            if (k < 4) { RCC_puts(S, &par[k], " "); RCC_put(S, &par[k], s, (size_t)q); }
        }
        RCC_pp(S, t);
    }
    if (f && f->size < limit) limit = f->size;
    if (!probe) {
        if (t->k != RCC_T_NL) RCC_error(S, t->loc, "unexpected token in #embed");
        if (!f) RCC_error(S, loc, "cannot find file '%.*s'", n, name);
        if (limit) RCC_put(S, &b, par[1].p, par[1].n);
        for (i = 0; i < limit; i++) { /* as short as possible: these can be large */
            int c = (unsigned char)f->buf[i];
            RCC_reserve(S, &b, 8);
            b.p[b.n++] = i ? ',' : ' ';
            if (c > 99) b.p[b.n++] = (char)('0' + c / 100);
            if (c > 9) b.p[b.n++] = (char)('0' + c / 10 % 10);
            b.p[b.n++] = (char)('0' + c % 10);
        }
        k = limit ? 2 : 3;
        RCC_put(S, &b, par[k].p, par[k].n);
        RCC_put(S, &b, "\n", 2);
        S->indir = 0;
        RCC_push_file(S, RCC_new_file(S, f->path, b.p, b.n - 1));
    }
    for (k = 0; k < 4; k++) free(par[k].p);
    return !f || !known ? 0 : limit ? 1 : 2;
}

static void RCC_pragma(RCC_State *S) {
    RCC_Tok t;
    RCC_lex(S, &t);
    if (t.k != RCC_T_ID) return;
    if (!strcmp(t.u.id->name, "once")) {
        S->inc[S->ninc - 1].f->once = 1;
    } else if (!strcmp(t.u.id->name, "GCC")) {
        RCC_lex(S, &t);
        if (t.k == RCC_T_ID && !strcmp(t.u.id->name, "system_header")) S->inc[S->ninc - 1].f->sys = 1;
    } RCC_EXT_PRAGMA(S, t.u.id->name) else if (!strcmp(t.u.id->name, "push_macro") || !strcmp(t.u.id->name, "pop_macro")) {
        int push = t.u.id->name[1] == 'u';
        RCC_SavedMacro **p, *m;
        RCC_Sym *y;
        RCC_lex(S, &t);
        RCC_lex(S, &t);
        if (t.k != RCC_T_STR) return;
        y = RCC_intern(S, RCC_strn(S, t.u.s + 1, (size_t)t.len - 2));
        if (push) {
            m = RCC_alloc(S, &S->perm, sizeof *m);
            m->sym = y;
            m->macro = y->macro;
            m->next = S->saved;
            S->saved = m;
        } else {
            for (p = &S->saved; *p && (*p)->sym != y; p = &(*p)->next) {}
            if (*p) { y->macro = (*p)->macro; *p = (*p)->next; }
        }
    } else if (!strcmp(t.u.id->name, "pack")) {
        RCC_lex(S, &t); /* '(' */
        for (;;) {
            RCC_pp(S, &t);
            if (t.k == RCC_T_ID && !strcmp(t.u.id->name, "push")) {
                RCC_GROW(S, S->packs, S->npacks, S->cpacks);
                S->packs[S->npacks++] = S->pack;
            } else if (t.k == RCC_T_ID && !strcmp(t.u.id->name, "pop")) {
                S->pack = S->npacks ? S->packs[--S->npacks] : 0;
            } else if (t.k == RCC_T_NUM) {
                S->pack = atoi(t.u.s);
            } else if (t.k == ')') {
                if (S->p[-2] == '(') S->pack = 0;
                break;
            } else if (t.k == RCC_T_NL) {
                break;
            }
        }
    }
}

static void RCC_directive(RCC_State *S) {
    RCC_Tok t;
    RCC_Inc *in = &S->inc[S->ninc - 1];
    const char *d, *e, *name;
    uint32_t loc;
    int v, guard0 = in->gs, n, q, incl = 0;
    if (in->gs != 1) in->gs = 3;
    S->indir = 1;
    RCC_lex(S, &t);
    loc = t.loc;
    if (t.k == RCC_T_NL) goto out;
    if (t.k == RCC_T_NUM) goto line;
    if (t.k != RCC_T_ID) RCC_error(S, loc, "invalid directive");
    d = t.u.id->name;
    if (!strcmp(d, "define")) {
        RCC_define(S, loc);
        goto out;
    }
    if (!strcmp(d, "include") || !strcmp(d, "include_next") || !strcmp(d, "import")) {
        n = RCC_header_name(S, &name, &q);
        e = S->p;
        while (*e && *e != '\n') e++;
        S->p = e;
        S->indir = 0;
        incl = 1;
        RCC_include(S, loc, name, n, q, d[7] == '_', 0);
        goto out;
    }
    if (!strcmp(d, "embed")) {
        RCC_since(S, loc, 2023, 2026, 1, "#embed");
        RCC_embed(S, loc, &t, 0);
        incl = 1;
        goto out;
    }
    if (!strcmp(d, "undef")) {
        RCC_lex(S, &t);
        if (t.k != RCC_T_ID) RCC_error(S, loc, "expected a macro name");
        t.u.id->macro = NULL;
        goto out;
    }
    if (!strcmp(d, "if") || !strcmp(d, "ifdef") || !strcmp(d, "ifndef")) {
        if (d[2]) {
            RCC_lex(S, &t);
            if (t.k != RCC_T_ID) RCC_error(S, loc, "expected a macro name");
            v = (t.u.id->macro != NULL) == (d[2] == 'd');
            if (t.u.id == S->id_has_include || t.u.id == S->id_has_next || t.u.id == S->id_has_attr || t.u.id == S->id_has_embed || t.u.id == S->id_has_cattr || t.u.id == S->id_has_builtin) v = d[2] == 'd';
            if (d[2] == 'n' && !guard0) { in->gs = 1; in->guard = t.u.id; }
        } else {
            v = RCC_eval_if(S);
        }
        RCC_GROW(S, S->ifs, S->nifs, S->cifs);
        S->ifs[S->nifs++] = v | (int)((loc - in->f->base) << 2);
        if (!v) { S->indir = 0; RCC_skip_false(S); }
        goto out;
    }
    if (!strcmp(d, "elif") || !strcmp(d, "else") || !strcmp(d, "elifdef") || !strcmp(d, "elifndef")) {
        if (S->nifs == in->ifbase) RCC_error(S, loc, "#%s without #if", d);
        if (S->nifs == in->ifbase + 1) in->gs = 3;
        if (S->ifs[S->nifs - 1] & 2) RCC_error(S, loc, "#%s after #else", d);
        if (d[2] == 's') S->ifs[S->nifs - 1] |= 2;
        S->indir = 0;
        RCC_skip_false(S);
        goto out;
    }
    if (!strcmp(d, "endif")) {
        if (S->nifs == in->ifbase) RCC_error(S, loc, "#endif without #if");
        S->nifs--;
        if (in->gs == 1 && S->nifs == in->ifbase) in->gs = 2;
        goto out;
    }
    if (!strcmp(d, "error") || !strcmp(d, "warning")) {
        for (e = S->p; *e && *e != '\n'; e++) {}
        if (*d == 'w') RCC_since(S, loc, 2023, 2023, 1, "#warning");
        if (*d == 'e') RCC_error(S, loc, "#error%.*s", (int)(e - S->p), S->p);
        RCC_warn(S, loc, "#warning%.*s", (int)(e - S->p), S->p);
        S->p = e;
        goto out;
    }
    if (!strcmp(d, "pragma")) { RCC_pragma(S); goto out; }
    if (!strcmp(d, "line")) {
        RCC_pp(S, &t);
        if (t.k != RCC_T_NUM) RCC_error(S, loc, "expected a line number");
    line:
        n = atoi(t.u.s);
        S->linedelta = n - RCC_line_at(S, loc, NULL) - 1;
        S->lineloc = loc;
        RCC_pp(S, &t);
        if (t.k == RCC_T_STR) S->linefile = RCC_strn(S, t.u.s + 1, (size_t)t.len - 2);
        else if (!S->linefile) S->linefile = in->f->path;
        goto out;
    }
    if (strcmp(d, "ident") && strcmp(d, "assert")) RCC_error(S, loc, "unknown directive '#%s'", d);
out:
    if (!incl) { /* ignore the rest of the line, but not a comment that spans lines */
        S->indir = 1;
        do RCC_lex(S, &t); while (t.k != RCC_T_NL);
    }
    S->indir = 0;
    S->bol = 1;
}

/* ---- literals ---- */

/* Parses an integer constant. Returns 0 if it is a floating constant.
   suffix: bit 0 = u, bits 1.. = number of l's. */
static int RCC_intconst(RCC_State *S, const RCC_Tok *t, uint64_t *v, int *suffix, int *dec) {
    const char *p = t->u.s, *e = p + t->len;
    int base = 10, d;
    uint64_t r = 0;
    *suffix = 0;
    if (*p == '0' && t->len > 1) {
        if (p[1] == 'x' || p[1] == 'X') { base = 16; p += 2; }
        else if (p[1] == 'b' || p[1] == 'B') { base = 2; p += 2; RCC_since(S, t->loc, 2023, 2014, 1, "a binary number"); }
        else base = 8;
    }
    if (base != 2) {
        const char *q;
        for (q = p; q < e; q++)
            if (*q == '.' || (base == 16 ? *q == 'p' || *q == 'P' : *q == 'e' || *q == 'E')) return 0;
    }
    for (; p < e; p++) {
        d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10
            : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : 99;
        if (d >= base) break;
        r = r * (uint64_t)base + (uint64_t)d;
    }
    for (; p < e; p++) {
        if (*p == 'u' || *p == 'U') *suffix |= 1;
        else if (*p == 'l' || *p == 'L') *suffix += 2;
        else if ((*p | 32) == 'w' && p + 1 < e && p[1] == (*p == 'w' ? 'b' : 'B') && !(*suffix & 14)) { RCC_since(S, t->loc, 2023, 9998, 1, "a number of type _BitInt"); *suffix |= 8; p++; }
        else if (*p == 'i' && e - p == 3) { *suffix += 4; break; } /* i64 */
        else RCC_error(S, t->loc, "invalid number '%.*s'", t->len, t->u.s);
    }
    if (*suffix >= 4 && *suffix < 8) RCC_since(S, t->loc, 1999, 2011, 1, "a number of type 'long long'");
    *dec = base == 10;
    *v = r;
    return 1;
}

/* Decodes one (possibly escaped) character of a literal. *raw is set if it is
   a byte value from an escape rather than a source character. */
static uint32_t RCC_getchar(RCC_State *S, const char **pp, int wide, int *raw, uint32_t loc) {
    const uint8_t *p = (const uint8_t *)*pp;
    uint32_t c = *p++;
    int n;
    *raw = 1;
    if (c != '\\') {
        *raw = 0;
        if (wide && c >= 0xc0) {
            n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1;
            c &= 0x3fu >> n;
            while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f);
        }
        *pp = (const char *)p;
        return c;
    }
    c = *p++;
    switch (c) {
    case 'n': c = 10; break;
    case 't': c = 9; break;
    case 'r': c = 13; break;
    case 'a': c = 7; break;
    case 'b': c = 8; break;
    case 'f': c = 12; break;
    case 'v': c = 11; break;
    case 'e': c = 27; break;
    case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7':
        c -= '0';
        for (n = 0; n < 2 && *p >= '0' && *p <= '7'; n++) c = c * 8 + *p++ - '0';
        break;
    case 'x': case 'u': case 'U': case 'o': {
        int brace = *p == '{' && c != 'U', base = c == 'o' ? 8 : 16;
        if (c == 'o' && !brace) RCC_error(S, loc, "expected '{' after '\\o'");
        n = c == 'x' || brace ? 99 : c == 'u' ? 4 : 8;
        if (c != 'x' && c != 'o') *raw = 0;
        if (brace) { RCC_since(S, loc, 9999, 2023, 0, "an escape with '{'"); p++; }
        for (c = 0; n--; p++) {
            if (*p >= '0' && *p < '0' + (base < 10 ? base : 10)) c = c * (uint32_t)base + *p - '0';
            else if (base > 10 && (*p | 32) >= 'a' && (*p | 32) <= 'f') c = c * 16 + (*p | 32) - 'a' + 10;
            else break;
        }
        if (brace && *p++ != '}') RCC_error(S, loc, "expected '}' at the end of the escape");
        break;
    }
    case 'N': if (*p == '{') RCC_error(S, loc, "characters by name are not supported"); /* fall through */
    case '\\': case '\'': case '"': case '?': break;
    default: RCC_warn(S, loc, "unknown escape '\\%c'", (int)c);
    }
    *pp = (const char *)p;
    return c;
}

/* kind: 0 plain, or 'L', 'u', 'U'; '8' for u8. */
static int RCC_litprefix(const RCC_Tok *t) {
    const char *s = t->u.s;
    if (*s == '"' || *s == '\'') return 0;
    return s[1] == '8' ? '8' : *s;
}

static int64_t RCC_charconst(RCC_State *S, const RCC_Tok *t, int *kind) {
    const char *p = t->u.s, *e = p + t->len - 1;
    uint32_t v = 0;
    int raw, n = 0, k = *kind = RCC_litprefix(t);
    p += k ? 2 : 1;
    if (p >= e) RCC_error(S, t->loc, "empty character constant");
    for (; p < e; n++) {
        uint32_t c = RCC_getchar(S, &p, k != 0, &raw, t->loc);
        v = k ? c : v << 8 | (c & 255);
    }
    if (k) return k == 'u' ? (int64_t)(uint16_t)v : (int64_t)(int32_t)v;
    if (n == 1 && !S->unsigned_char) return (signed char)v;
    return (int32_t)v;
}

/* ---- predefined macros and built-in headers ---- */

static const char RCC_predef[] =
    "#define __STDC__ 1\n#define __STDC_HOSTED__ 1\n"
    "#define __RCC__ 1\n"
    "#define __ATOMIC_RELAXED 0\n#define __ATOMIC_CONSUME 1\n#define __ATOMIC_ACQUIRE 2\n#define __ATOMIC_RELEASE 3\n#define __ATOMIC_ACQ_REL 4\n#define __ATOMIC_SEQ_CST 5\n"
    "#define __STDC_UTF_16__ 1\n#define __STDC_UTF_32__ 1\n"
    "#define __GNUC__ 4\n#define __GNUC_PATCHLEVEL__ 1\n"
    "#define __CHAR_BIT__ 8\n#define __SCHAR_MAX__ 127\n#define __SHRT_MAX__ 32767\n"
    "#define __INTMAX_MAX__ 9223372036854775807L\n#define __UINTMAX_MAX__ 18446744073709551615UL\n#define __INT_MAX__ 2147483647\n#define __LONG_LONG_MAX__ 9223372036854775807LL\n"
    "#define __INT8_MAX__ 127\n#define __INT16_MAX__ 32767\n#define __INT32_MAX__ 2147483647\n"
    "#define __UINT8_MAX__ 255\n#define __UINT16_MAX__ 65535\n#define __UINT32_MAX__ 4294967295U\n"
    "#define __SIZEOF_SHORT__ 2\n#define __SIZEOF_INT__ 4\n#define __SIZEOF_LONG_LONG__ 8\n"
    "#define __SIZEOF_POINTER__ 8\n#define __SIZEOF_SIZE_T__ 8\n#define __SIZEOF_PTRDIFF_T__ 8\n"
    "#define __SIZEOF_FLOAT__ 4\n#define __SIZEOF_DOUBLE__ 8\n"
    "#define __SCHAR_WIDTH__ 8\n#define __SHRT_WIDTH__ 16\n#define __INT_WIDTH__ 32\n#define __LONG_LONG_WIDTH__ 64\n#define __SIZE_WIDTH__ 64\n#define __PTRDIFF_WIDTH__ 64\n#define __INTPTR_WIDTH__ 64\n#define __INTMAX_WIDTH__ 64\n"
    "#define __ORDER_LITTLE_ENDIAN__ 1234\n#define __ORDER_BIG_ENDIAN__ 4321\n"
    "#define __BYTE_ORDER__ 1234\n#define __FLOAT_WORD_ORDER__ 1234\n#define __LITTLE_ENDIAN__ 1\n"
    "#define __INT8_TYPE__ signed char\n#define __INT16_TYPE__ short\n#define __INT32_TYPE__ int\n"
    "#define __UINT8_TYPE__ unsigned char\n#define __UINT16_TYPE__ unsigned short\n#define __UINT32_TYPE__ unsigned int\n"
    "#define __INT_LEAST8_TYPE__ signed char\n#define __INT_LEAST16_TYPE__ short\n#define __INT_LEAST32_TYPE__ int\n"
    "#define __UINT_LEAST8_TYPE__ unsigned char\n#define __UINT_LEAST16_TYPE__ unsigned short\n#define __UINT_LEAST32_TYPE__ unsigned int\n"
    "#define __CHAR16_TYPE__ unsigned short\n#define __CHAR32_TYPE__ unsigned int\n"
    "#define __FLT_RADIX__ 2\n#define __FLT_EVAL_METHOD__ 0\n#define __DECIMAL_DIG__ __LDBL_DECIMAL_DIG__\n"
    "#define __FLT_MANT_DIG__ 24\n#define __FLT_DIG__ 6\n#define __FLT_DECIMAL_DIG__ 9\n#define __FLT_EPSILON__ 1.19209290e-7F\n"
    "#define __FLT_MIN__ 1.17549435e-38F\n#define __FLT_MAX__ 3.40282347e+38F\n"
    "#define __FLT_MIN_EXP__ (-125)\n#define __FLT_MAX_EXP__ 128\n#define __FLT_MIN_10_EXP__ (-37)\n#define __FLT_MAX_10_EXP__ 38\n"
    "#define __DBL_MANT_DIG__ 53\n#define __DBL_DIG__ 15\n#define __DBL_DECIMAL_DIG__ 17\n#define __DBL_EPSILON__ 2.2204460492503131e-16\n"
    "#define __DBL_MIN__ 2.2250738585072014e-308\n#define __DBL_MAX__ 1.7976931348623157e+308\n"
    "#define __DBL_MIN_EXP__ (-1021)\n#define __DBL_MAX_EXP__ 1024\n#define __DBL_MIN_10_EXP__ (-307)\n#define __DBL_MAX_10_EXP__ 308\n"
    "#define __USER_LABEL_PREFIX__\n";

static const char *const RCC_headers[][2] = {
    {"stdatomic.h",
     "#pragma once\n#include <stdint.h>\n#include <stddef.h>\n#define __STDC_VERSION_STDATOMIC_H__ 202311L\n"
     "typedef enum { memory_order_relaxed, memory_order_consume, memory_order_acquire, memory_order_release, memory_order_acq_rel, memory_order_seq_cst } memory_order;\n"
     "typedef struct { unsigned char __v; } atomic_flag;\n#define ATOMIC_FLAG_INIT {0}\n"
     "#if __STDC_VERSION__ < 202311L\n#define ATOMIC_VAR_INIT(v) (v)\n#endif\n"
     "#define __A(t, n) typedef _Atomic(t) atomic_##n;\n"
     "__A(_Bool, bool) __A(char, char) __A(signed char, schar) __A(unsigned char, uchar) __A(short, short) __A(unsigned short, ushort) __A(int, int) __A(unsigned, uint)\n"
     "__A(long, long) __A(unsigned long, ulong) __A(long long, llong) __A(unsigned long long, ullong) __A(__CHAR16_TYPE__, char16_t) __A(__CHAR32_TYPE__, char32_t) __A(__WCHAR_TYPE__, wchar_t)\n"
     "#define __B(n) __A(int_##n##_t, int_##n##_t) __A(uint_##n##_t, uint_##n##_t)\n__B(least8) __B(least16) __B(least32) __B(least64) __B(fast8) __B(fast16) __B(fast32) __B(fast64)\n"
     "__A(intptr_t, intptr_t) __A(uintptr_t, uintptr_t) __A(size_t, size_t) __A(ptrdiff_t, ptrdiff_t) __A(intmax_t, intmax_t) __A(uintmax_t, uintmax_t)\n#undef __A\n#undef __B\n"
     "#if __STDC_VERSION__ >= 202311L\ntypedef _Atomic(unsigned char) atomic_char8_t;\n#define ATOMIC_CHAR8_T_LOCK_FREE 2\n#endif\n"
     "#define ATOMIC_BOOL_LOCK_FREE 2\n#define ATOMIC_CHAR_LOCK_FREE 2\n#define ATOMIC_CHAR16_T_LOCK_FREE 2\n#define ATOMIC_CHAR32_T_LOCK_FREE 2\n#define ATOMIC_WCHAR_T_LOCK_FREE 2\n"
     "#define ATOMIC_SHORT_LOCK_FREE 2\n#define ATOMIC_INT_LOCK_FREE 2\n#define ATOMIC_LONG_LOCK_FREE 2\n#define ATOMIC_LLONG_LOCK_FREE 2\n#define ATOMIC_POINTER_LOCK_FREE 2\n"
     "#define kill_dependency(y) (y)\n#define atomic_init(p, v) __atomic_store_n(p, v, 0)\n#define atomic_is_lock_free(p) __atomic_is_lock_free(sizeof *(p), p)\n"
     "#define atomic_thread_fence(o) __atomic_thread_fence(o)\n#define atomic_signal_fence(o) __atomic_signal_fence(o)\n"
     "#define atomic_store_explicit __atomic_store_n\n#define atomic_load_explicit __atomic_load_n\n#define atomic_exchange_explicit __atomic_exchange_n\n"
     "#define atomic_store(p, v) __atomic_store_n(p, v, 5)\n#define atomic_load(p) __atomic_load_n(p, 5)\n#define atomic_exchange(p, v) __atomic_exchange_n(p, v, 5)\n"
     "#define atomic_compare_exchange_strong_explicit(p, e, v, s, f) __atomic_compare_exchange_n(p, e, v, 0, s, f)\n#define atomic_compare_exchange_weak_explicit(p, e, v, s, f) __atomic_compare_exchange_n(p, e, v, 1, s, f)\n"
     "#define atomic_compare_exchange_strong(p, e, v) __atomic_compare_exchange_n(p, e, v, 0, 5, 5)\n#define atomic_compare_exchange_weak(p, e, v) __atomic_compare_exchange_n(p, e, v, 1, 5, 5)\n"
     "#define atomic_fetch_add_explicit __atomic_fetch_add\n#define atomic_fetch_sub_explicit __atomic_fetch_sub\n#define atomic_fetch_or_explicit __atomic_fetch_or\n#define atomic_fetch_xor_explicit __atomic_fetch_xor\n#define atomic_fetch_and_explicit __atomic_fetch_and\n"
     "#define atomic_fetch_add(p, v) __atomic_fetch_add(p, v, 5)\n#define atomic_fetch_sub(p, v) __atomic_fetch_sub(p, v, 5)\n#define atomic_fetch_or(p, v) __atomic_fetch_or(p, v, 5)\n#define atomic_fetch_xor(p, v) __atomic_fetch_xor(p, v, 5)\n#define atomic_fetch_and(p, v) __atomic_fetch_and(p, v, 5)\n"
     "#define atomic_flag_test_and_set_explicit __atomic_test_and_set\n#define atomic_flag_clear_explicit __atomic_clear\n#define atomic_flag_test_and_set(p) __atomic_test_and_set(p, 5)\n#define atomic_flag_clear(p) __atomic_clear(p, 5)\n"},
    {"stddef.h",
     "#ifndef _RCC_STDDEF_H\n#ifndef __need_wint_t\n#if !defined __need_size_t && !defined __need_ptrdiff_t && !defined __need_wchar_t && !defined __need_NULL\n"
     "#define _RCC_STDDEF_H\n#define offsetof(t, m) __builtin_offsetof(t, m)\ntypedef long double max_align_t;\n#endif\n"
     "#ifndef _SIZE_T_DEFINED\n#define _SIZE_T_DEFINED\ntypedef __SIZE_TYPE__ size_t;\n#endif\n"
     "#ifndef _PTRDIFF_T_DEFINED\n#define _PTRDIFF_T_DEFINED\ntypedef __PTRDIFF_TYPE__ ptrdiff_t;\n#endif\n"
     "#if __STDC_VERSION__ >= 202311L && !defined __cplusplus && defined _RCC_STDDEF_H\n#define __STDC_VERSION_STDDEF_H__ 202311L\ntypedef typeof(nullptr) nullptr_t;\n#define unreachable() __builtin_unreachable()\n#endif\n"
     "#if __cplusplus >= 201103L && defined _RCC_STDDEF_H\ntypedef decltype(nullptr) nullptr_t;\n#endif\n"
     "#ifndef _WCHAR_T_DEFINED\n#define _WCHAR_T_DEFINED\n#ifndef __cplusplus\ntypedef __WCHAR_TYPE__ wchar_t;\n#endif\n#endif\n"
     "#undef NULL\n#ifdef __cplusplus\n#define NULL __null\n#else\n#define NULL ((void *)0)\n#endif\n#endif\n"
     "#if defined __need_wint_t || defined _WIN32\n#ifndef _WINT_T\n#define _WINT_T\ntypedef __WINT_TYPE__ wint_t;\n#ifdef _WIN32\ntypedef unsigned short wctype_t;\n#endif\n#endif\n#endif\n"
     "#undef __need_size_t\n#undef __need_ptrdiff_t\n#undef __need_wchar_t\n#undef __need_NULL\n#undef __need_wint_t\n#endif\n"},
    {"stdarg.h",
     "#ifndef __GNUC_VA_LIST\n#define __GNUC_VA_LIST\ntypedef __builtin_va_list __gnuc_va_list;\n#endif\n"
     "#ifndef __need___va_list\n#ifndef _RCC_STDARG_H\n#define _RCC_STDARG_H\n"
     "#ifndef _VA_LIST_DEFINED\n#define _VA_LIST_DEFINED\ntypedef __builtin_va_list va_list;\n#endif\n"
     "#define va_start(a, ...) __builtin_va_start(a, 0)\n#define va_end(a) __builtin_va_end(a)\n"
     "#define va_arg(a, t) __builtin_va_arg(a, t)\n#define va_copy(d, s) __builtin_va_copy(d, s)\n#define __va_copy(d, s) __builtin_va_copy(d, s)\n"
     "#if __cplusplus > 202302L\n#define __STDC_VERSION_STDARG_H__ 202311L\n#endif\n"
     "#endif\n#endif\n#undef __need___va_list\n"},
    {"stdckdint.h",
     "#pragma once\n#define __STDC_VERSION_STDCKDINT_H__ 202311L\n#define ckd_add(r, a, b) ((_Bool)__builtin_add_overflow(a, b, r))\n"
     "#define ckd_sub(r, a, b) ((_Bool)__builtin_sub_overflow(a, b, r))\n#define ckd_mul(r, a, b) ((_Bool)__builtin_mul_overflow(a, b, r))\n"},
    {"stdbit.h",
     "#pragma once\n#define __STDC_VERSION_STDBIT_H__ 202311L\n#include <stdint.h>\n#include <stddef.h>\n"
     "#define __STDC_ENDIAN_LITTLE__ 1234\n#define __STDC_ENDIAN_BIG__ 4321\n#define __STDC_ENDIAN_NATIVE__ 1234\n#define __W (int)(sizeof x * 8)\n#define __F(n, s) static inline unsigned stdc_##n##_##s\n"
     "#define __T(T, s) __F(leading_zeros, s)(T x) { return x ? __builtin_clzll(x) - 64 + __W : __W; }\\\n"
     "__F(leading_ones, s)(T x) { return stdc_leading_zeros_##s((T)~x); }\\\n__F(trailing_zeros, s)(T x) { return x ? __builtin_ctzll(x) : __W; }\\\n"
     "__F(trailing_ones, s)(T x) { return stdc_trailing_zeros_##s((T)~x); }\\\n__F(first_leading_one, s)(T x) { return x ? stdc_leading_zeros_##s(x) + 1 : 0; }\\\n"
     "__F(first_leading_zero, s)(T x) { return stdc_first_leading_one_##s((T)~x); }\\\n__F(first_trailing_one, s)(T x) { return x ? __builtin_ctzll(x) + 1 : 0; }\\\n"
     "__F(first_trailing_zero, s)(T x) { return stdc_first_trailing_one_##s((T)~x); }\\\n__F(count_ones, s)(T x) { return __builtin_popcountll(x); }\\\n"
     "__F(count_zeros, s)(T x) { return stdc_count_ones_##s((T)~x); }\\\nstatic inline _Bool stdc_has_single_bit_##s(T x) { return x && !(x & (x - 1)); }\\\n"
     "__F(bit_width, s)(T x) { return x ? 64 - __builtin_clzll(x) : 0; }\\\nstatic inline T stdc_bit_floor_##s(T x) { return x ? (T)(1ull << (63 - __builtin_clzll(x))) : 0; }\\\n"
     "static inline T stdc_bit_ceil_##s(T x) { return x < 2 ? 1 : (T)(2ull << (63 - __builtin_clzll(x - 1ull))); }\n"
     "__T(unsigned char, uc) __T(unsigned short, us) __T(unsigned, ui) __T(unsigned long, ul) __T(unsigned long long, ull)\n#undef __T\n#undef __F\n#undef __W\n"
     "#define __SG(f, x) _Generic((x), unsigned char: f##_uc, unsigned short: f##_us, unsigned: f##_ui, unsigned long: f##_ul, default: f##_ull)(x)\n"
     "#define stdc_leading_zeros(x) __SG(stdc_leading_zeros, x)\n#define stdc_leading_ones(x) __SG(stdc_leading_ones, x)\n#define stdc_trailing_zeros(x) __SG(stdc_trailing_zeros, x)\n"
     "#define stdc_trailing_ones(x) __SG(stdc_trailing_ones, x)\n#define stdc_first_leading_zero(x) __SG(stdc_first_leading_zero, x)\n#define stdc_first_leading_one(x) __SG(stdc_first_leading_one, x)\n"
     "#define stdc_first_trailing_zero(x) __SG(stdc_first_trailing_zero, x)\n#define stdc_first_trailing_one(x) __SG(stdc_first_trailing_one, x)\n#define stdc_count_zeros(x) __SG(stdc_count_zeros, x)\n"
     "#define stdc_count_ones(x) __SG(stdc_count_ones, x)\n#define stdc_has_single_bit(x) __SG(stdc_has_single_bit, x)\n#define stdc_bit_width(x) __SG(stdc_bit_width, x)\n"
     "#define stdc_bit_floor(x) __SG(stdc_bit_floor, x)\n#define stdc_bit_ceil(x) __SG(stdc_bit_ceil, x)\n"},
    {"stdbool.h",
     "#pragma once\n#if !defined __cplusplus && __STDC_VERSION__ < 202311L\n#define bool _Bool\n#define true 1\n#define false 0\n#endif\n#define __bool_true_false_are_defined 1\n"},
    {"complex.h", /* glibc wants a newer GCC for CMPLX */
     "#include_next <complex.h>\n#if !defined __cplusplus && __STDC_VERSION__ >= 201112L && !defined CMPLX\n#define CMPLX(x, y) __builtin_complex((double)(x), (double)(y))\n"
     "#define CMPLXF(x, y) __builtin_complex((float)(x), (float)(y))\n#define CMPLXL(x, y) __builtin_complex((long double)(x), (long double)(y))\n#endif\n"},
    {"tgmath.h", /* __TP: the type an argument counts as */
     "#ifdef __cplusplus\n#if __has_include_next(<tgmath.h>)\n#include_next <tgmath.h>\n#endif\n#else\n#pragma once\n#include <math.h>\n#include <complex.h>\n"
     "#define __TP(x) _Generic((x), float: 0.F, long double: 0.L, float _Complex: 0.iF, double _Complex: 0.i, long double _Complex: 0.iL, default: 0.)\n"
     "#define __R(F, t) _Generic(t, float: F##f, long double: F##l, default: F)\n#define __R1(f, x) __R(f, __TP(x))(x)\n#define __R2(f, x, y) __R(f, __TP(x) + __TP(y))(x, y)\n"
     "#define __Z(F, c, t) _Generic(t, float: F##f, long double: F##l, float _Complex: c##f, double _Complex: c, long double _Complex: c##l, default: F)\n#define __Z1(f, x) __Z(f, c##f, __TP(x))(x)\n"
     "#define __C1(F, x) _Generic(__TP(x), float: F##f, float _Complex: F##f, long double: F##l, long double _Complex: F##l, default: F)(x)\n"
     "#define acos(x) __Z1(acos, x)\n#define asin(x) __Z1(asin, x)\n#define atan(x) __Z1(atan, x)\n#define acosh(x) __Z1(acosh, x)\n"
     "#define asinh(x) __Z1(asinh, x)\n#define atanh(x) __Z1(atanh, x)\n#define cos(x) __Z1(cos, x)\n#define sin(x) __Z1(sin, x)\n"
     "#define tan(x) __Z1(tan, x)\n#define cosh(x) __Z1(cosh, x)\n#define sinh(x) __Z1(sinh, x)\n#define tanh(x) __Z1(tanh, x)\n"
     "#define exp(x) __Z1(exp, x)\n#define log(x) __Z1(log, x)\n#define sqrt(x) __Z1(sqrt, x)\n"
     "#define carg(x) __C1(carg, x)\n#define cimag(x) __C1(cimag, x)\n#define conj(x) __C1(conj, x)\n#define cproj(x) __C1(cproj, x)\n"
     "#define creal(x) __C1(creal, x)\n"
     "#define cbrt(x) __R1(cbrt, x)\n#define ceil(x) __R1(ceil, x)\n#define erf(x) __R1(erf, x)\n#define erfc(x) __R1(erfc, x)\n"
     "#define exp2(x) __R1(exp2, x)\n#define expm1(x) __R1(expm1, x)\n#define floor(x) __R1(floor, x)\n#define ilogb(x) __R1(ilogb, x)\n"
     "#define lgamma(x) __R1(lgamma, x)\n#define llrint(x) __R1(llrint, x)\n#define llround(x) __R1(llround, x)\n#define log10(x) __R1(log10, x)\n"
     "#define log1p(x) __R1(log1p, x)\n#define log2(x) __R1(log2, x)\n#define logb(x) __R1(logb, x)\n#define lrint(x) __R1(lrint, x)\n"
     "#define lround(x) __R1(lround, x)\n#define nearbyint(x) __R1(nearbyint, x)\n#define rint(x) __R1(rint, x)\n#define round(x) __R1(round, x)\n"
     "#define tgamma(x) __R1(tgamma, x)\n#define trunc(x) __R1(trunc, x)\n"
     "#define atan2(x, y) __R2(atan2, x, y)\n#define copysign(x, y) __R2(copysign, x, y)\n#define fdim(x, y) __R2(fdim, x, y)\n"
     "#define fmax(x, y) __R2(fmax, x, y)\n#define fmin(x, y) __R2(fmin, x, y)\n#define fmod(x, y) __R2(fmod, x, y)\n#define hypot(x, y) __R2(hypot, x, y)\n"
     "#define nextafter(x, y) __R2(nextafter, x, y)\n#define remainder(x, y) __R2(remainder, x, y)\n"
     "#define fabs(x) __Z(fabs, cabs, __TP(x))(x)\n#define pow(x, y) __Z(pow, cpow, __TP(x) + __TP(y))(x, y)\n#define fma(x, y, z) __R(fma, __TP(x) + __TP(y) + __TP(z))(x, y, z)\n"
     "#define frexp(x, p) __R(frexp, __TP(x))(x, p)\n#define ldexp(x, n) __R(ldexp, __TP(x))(x, n)\n#define scalbn(x, n) __R(scalbn, __TP(x))(x, n)\n#define scalbln(x, n) __R(scalbln, __TP(x))(x, n)\n"
     "#define nexttoward(x, y) __R(nexttoward, __TP(x))(x, y)\n#define remquo(x, y, p) __R(remquo, __TP(x) + __TP(y))(x, y, p)\n#if __STDC_VERSION__ >= 202311L\n"
     "#define acospi(x) __R1(acospi, x)\n#define asinpi(x) __R1(asinpi, x)\n#define atanpi(x) __R1(atanpi, x)\n#define cospi(x) __R1(cospi, x)\n"
     "#define sinpi(x) __R1(sinpi, x)\n#define tanpi(x) __R1(tanpi, x)\n#define exp10(x) __R1(exp10, x)\n#define exp10m1(x) __R1(exp10m1, x)\n"
     "#define exp2m1(x) __R1(exp2m1, x)\n#define log10p1(x) __R1(log10p1, x)\n#define log2p1(x) __R1(log2p1, x)\n#define logp1(x) __R1(logp1, x)\n"
     "#define rsqrt(x) __R1(rsqrt, x)\n#define roundeven(x) __R1(roundeven, x)\n#define nextup(x) __R1(nextup, x)\n#define nextdown(x) __R1(nextdown, x)\n"
     "#define llogb(x) __R1(llogb, x)\n"
     "#define atan2pi(x, y) __R2(atan2pi, x, y)\n#define fmaximum(x, y) __R2(fmaximum, x, y)\n#define fminimum(x, y) __R2(fminimum, x, y)\n"
     "#define fmaximum_mag(x, y) __R2(fmaximum_mag, x, y)\n#define fminimum_mag(x, y) __R2(fminimum_mag, x, y)\n"
     "#define fmaximum_num(x, y) __R2(fmaximum_num, x, y)\n#define fminimum_num(x, y) __R2(fminimum_num, x, y)\n"
     "#define fmaximum_mag_num(x, y) __R2(fmaximum_mag_num, x, y)\n#define fminimum_mag_num(x, y) __R2(fminimum_mag_num, x, y)\n"
     "#define powr(x, y) __R2(powr, x, y)\n"
     "#endif\n#endif\n"},
    {"x86intrin.h", "#pragma once\n"}, /* there are no vector types, but <windows.h> includes these */
    {"emmintrin.h", "#pragma once\n"},
    {"mm_malloc.h",
     "#pragma once\n#ifdef _WIN32\n#define _mm_malloc(n, a) __mingw_aligned_malloc(n, a)\n#define _mm_free(p) __mingw_aligned_free(p)\n"
     "#else\n#include <stdlib.h>\n#define _mm_malloc(n, a) aligned_alloc(a, n)\n#define _mm_free(p) free(p)\n#endif\n"},
    {"stdalign.h", "#pragma once\n#if !defined __cplusplus && __STDC_VERSION__ < 202311L\n#define alignas _Alignas\n#define alignof _Alignof\n#define __alignas_is_defined 1\n#define __alignof_is_defined 1\n#endif\n"},
    {"stdnoreturn.h", "#pragma once\n#ifndef __cplusplus\n#define noreturn _Noreturn\n#endif\n"},
    {"iso646.h",
     "#pragma once\n#ifndef __cplusplus\n#define and &&\n#define and_eq &=\n#define bitand &\n#define bitor |\n#define compl ~\n#define not !\n"
     "#define not_eq !=\n#define or ||\n#define or_eq |=\n#define xor ^\n#define xor_eq ^=\n#endif\n"},
    {"float.h",
     "#pragma once\n#define FLT_RADIX 2\n#define FLT_EVAL_METHOD 0\n#define FLT_ROUNDS 1\n#define DECIMAL_DIG __DECIMAL_DIG__\n"
     "#define FLT_MANT_DIG __FLT_MANT_DIG__\n#define FLT_DIG __FLT_DIG__\n#define FLT_EPSILON __FLT_EPSILON__\n#define FLT_MIN __FLT_MIN__\n#define FLT_MAX __FLT_MAX__\n"
     "#define FLT_MIN_EXP __FLT_MIN_EXP__\n#define FLT_MAX_EXP __FLT_MAX_EXP__\n#define FLT_MIN_10_EXP __FLT_MIN_10_EXP__\n#define FLT_MAX_10_EXP __FLT_MAX_10_EXP__\n"
     "#define DBL_MANT_DIG __DBL_MANT_DIG__\n#define DBL_DIG __DBL_DIG__\n#define DBL_EPSILON __DBL_EPSILON__\n#define DBL_MIN __DBL_MIN__\n#define DBL_MAX __DBL_MAX__\n"
     "#define DBL_MIN_EXP __DBL_MIN_EXP__\n#define DBL_MAX_EXP __DBL_MAX_EXP__\n#define DBL_MIN_10_EXP __DBL_MIN_10_EXP__\n#define DBL_MAX_10_EXP __DBL_MAX_10_EXP__\n"
     "#define LDBL_MANT_DIG __LDBL_MANT_DIG__\n#define LDBL_DIG __LDBL_DIG__\n#define LDBL_EPSILON __LDBL_EPSILON__\n#define LDBL_MIN __LDBL_MIN__\n#define LDBL_MAX __LDBL_MAX__\n"
     "#define LDBL_MIN_EXP __LDBL_MIN_EXP__\n#define LDBL_MAX_EXP __LDBL_MAX_EXP__\n#define LDBL_MIN_10_EXP __LDBL_MIN_10_EXP__\n#define LDBL_MAX_10_EXP __LDBL_MAX_10_EXP__\n"
     "#define FLT_DECIMAL_DIG 9\n#define DBL_DECIMAL_DIG 17\n#define LDBL_DECIMAL_DIG __LDBL_DECIMAL_DIG__\n#define FLT_TRUE_MIN 1.40129846e-45F\n#define DBL_TRUE_MIN 4.9406564584124654e-324\n"
     "#define LDBL_TRUE_MIN (LDBL_MIN * LDBL_EPSILON)\n#define FLT_HAS_SUBNORM 1\n#define DBL_HAS_SUBNORM 1\n#define LDBL_HAS_SUBNORM 1\n"
     "#if __STDC_VERSION__ >= 202311L\n#define __STDC_VERSION_FLOAT_H__ 202311L\n#define FLT_NORM_MAX FLT_MAX\n#define DBL_NORM_MAX DBL_MAX\n#define LDBL_NORM_MAX LDBL_MAX\n"
     "#define FLT_IS_IEC_60559 1\n#define DBL_IS_IEC_60559 1\n#define LDBL_IS_IEC_60559 1\n#undef INFINITY\n#undef NAN\n#define INFINITY (__builtin_inff())\n#define NAN (__builtin_nanf(\"\"))\n#endif\n"},
    {"limits.h",
     "#pragma once\n#define CHAR_BIT 8\n#define SCHAR_MIN (-128)\n#define SCHAR_MAX 127\n#define UCHAR_MAX 255\n"
     "#ifdef __CHAR_UNSIGNED__\n#define CHAR_MIN 0\n#define CHAR_MAX 255\n#else\n#define CHAR_MIN (-128)\n#define CHAR_MAX 127\n#endif\n"
     "#define SHRT_MIN (-32768)\n#define SHRT_MAX 32767\n#define USHRT_MAX 65535\n#define INT_MIN (-INT_MAX - 1)\n#define INT_MAX 2147483647\n#define UINT_MAX 4294967295U\n"
     "#define LONG_MIN (-LONG_MAX - 1L)\n#define LONG_MAX __LONG_MAX__\n#define ULONG_MAX (LONG_MAX * 2UL + 1UL)\n"
     "#define LLONG_MIN (-LLONG_MAX - 1LL)\n#define LLONG_MAX 9223372036854775807LL\n#define ULLONG_MAX 18446744073709551615ULL\n"
     "#define LONG_LONG_MIN LLONG_MIN\n#define LONG_LONG_MAX LLONG_MAX\n#define ULONG_LONG_MAX ULLONG_MAX\n"
     "#if __STDC_VERSION__ >= 202311L\n#define __STDC_VERSION_LIMITS_H__ 202311L\n#define BITINT_MAXWIDTH 64\n#define BOOL_WIDTH 1\n#define BOOL_MAX 1\n#define CHAR_WIDTH 8\n#define SCHAR_WIDTH 8\n#define UCHAR_WIDTH 8\n#define SHRT_WIDTH 16\n#define USHRT_WIDTH 16\n#define INT_WIDTH 32\n#define UINT_WIDTH 32\n"
     "#define LONG_WIDTH (__SIZEOF_LONG__ * 8)\n#define ULONG_WIDTH (__SIZEOF_LONG__ * 8)\n#define LLONG_WIDTH 64\n#define ULLONG_WIDTH 64\n#endif\n"
     "#if __RCC_NEXT_LIMITS\n#define _GCC_LIMITS_H_\n#include_next <limits.h>\n#endif\n"}};

static const char *RCC_builtin_header(const char *name, int len) {
    size_t i;
    for (i = 0; i < sizeof RCC_headers / sizeof *RCC_headers; i++)
        if (strlen(RCC_headers[i][0]) == (size_t)len && !memcmp(RCC_headers[i][0], name, (size_t)len)) return RCC_headers[i][1];
    return NULL;
}

/* Builds the text of all target-dependent predefined macros. */
static void RCC_target_defs(RCC_State *S, RCC_Buf *b) {
    static const char *const oses[] = {
        "#define __linux__ 1\n#define __linux 1\n#define __unix__ 1\n#define __unix 1\n#define __gnu_linux__ 1\n#define __ELF__ 1\n#define __RCC_NEXT_LIMITS 1\n",
        "#define __APPLE__ 1\n#define __MACH__ 1\n#define __APPLE_CC__ 6000\n#define __DYNAMIC__ 1\n#define __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ 110000\n"
        "#define __RCC_NEXT_LIMITS 1\n#define __has_feature(x) 0\n#define __has_extension(x) 0\n#define TARGET_OS_MAC 1\n#define __STDC_NO_THREADS__ 1\n",
        "#define _WIN32 1\n#define _WIN64 1\n#define WIN32 1\n#define __MINGW32__ 1\n#define __MINGW64__ 1\n#define __MSVCRT__ 1\n#define __declspec(x) __attribute__((x))\n"
        "#define __cdecl\n#define __stdcall\n#define __fastcall\n#define _cdecl\n#define _stdcall\n#define __USE_MINGW_ANSI_STDIO 1\n#define __STDC_NO_THREADS__ 1\n#define __RCC_NEXT_LIMITS 0\n"};
    int l64 = S->longsize == 8;
    static const struct { short year; const char *def; } vs[] = {{1995, "199409"}, {1999, "199901"}, {2011, "201112"}, {2017, "201710"}, {2023, "202311"}};
    int i;
    RCC_puts(S, b, RCC_predef);
    if (!RCC_CXX(S)) for (i = 0; i < 5; i++) if (S->std == vs[i].year) { RCC_puts(S, b, "#define __STDC_VERSION__ "); RCC_puts(S, b, vs[i].def); RCC_puts(S, b, "L\n"); }
    if (!RCC_CXX(S)) RCC_puts(S, b, S->std < 1999 ? "#define __GNUC_GNU_INLINE__ 1\n" : "#define __GNUC_STDC_INLINE__ 1\n");
    if (S->std >= (RCC_CXX(S) ? 2026 : 2023)) RCC_puts(S, b, "#define __STDC_EMBED_NOT_FOUND__ 0\n#define __STDC_EMBED_FOUND__ 1\n#define __STDC_EMBED_EMPTY__ 2\n");
    if (!S->gnu) RCC_puts(S, b, "#define __STRICT_ANSI__ 1\n");
    RCC_puts(S, b, oses[S->os]);
    if (S->gnu && S->os == RCC_LINUX) RCC_puts(S, b, "#define linux 1\n#define unix 1\n");
    RCC_puts(S, b, S->arch == RCC_X64 ? "#define __x86_64__ 1\n#define __x86_64 1\n#define __amd64__ 1\n#define __amd64 1\n#define __SSE__ 1\n#define __SSE2__ 1\n#define __k8__ 1\n"
                                       : "#define __aarch64__ 1\n#define __AARCH64EL__ 1\n#define __ARM_ARCH 8\n#define __ARM_64BIT_STATE 1\n");
    /* system headers describe vector registers as 128-bit integers, which rcc does not have otherwise */
    if (S->arch == RCC_ARM64) RCC_puts(S, b, "#define __u128 __uint128_t\n#define __uint128_t struct { unsigned long long __v[2] __attribute__((aligned(16))); }\n");
    if (S->arch == RCC_ARM64 && S->os == RCC_MACOS) RCC_puts(S, b, "#define __arm64__ 1\n#define __arm64 1\n");
    if (S->unsigned_char) RCC_puts(S, b, "#define __CHAR_UNSIGNED__ 1\n");
    RCC_puts(S, b, l64 ? "#define _LP64 1\n#define __LP64__ 1\n#define __LONG_MAX__ 9223372036854775807L\n#define __SIZEOF_LONG__ 8\n#define __LONG_WIDTH__ 64\n#define __SIZE_TYPE__ long unsigned int\n"
                         "#define __PTRDIFF_TYPE__ long int\n#define __INTPTR_TYPE__ long int\n#define __UINTPTR_TYPE__ long unsigned int\n"
                       : "#define __LONG_MAX__ 2147483647L\n#define __SIZEOF_LONG__ 4\n#define __LONG_WIDTH__ 32\n#define __SIZE_TYPE__ long long unsigned int\n"
                         "#define __PTRDIFF_TYPE__ long long int\n#define __INTPTR_TYPE__ long long int\n#define __UINTPTR_TYPE__ long long unsigned int\n");
    RCC_puts(S, b, l64 && S->os == RCC_LINUX ? "#define __INT64_TYPE__ long int\n#define __UINT64_TYPE__ long unsigned int\n#define __INTMAX_TYPE__ long int\n#define __UINTMAX_TYPE__ long unsigned int\n#define __INT64_C(c) c##L\n#define __UINT64_C(c) c##UL\n#define __INT64_MAX__ 9223372036854775807L\n#define __UINT64_MAX__ 18446744073709551615UL\n"
                                             : "#define __INT64_TYPE__ long long int\n#define __UINT64_TYPE__ long long unsigned int\n#define __INT64_MAX__ 9223372036854775807LL\n#define __UINT64_MAX__ 18446744073709551615ULL\n");
    RCC_puts(S, b, l64 ? "#define __SIZE_MAX__ 18446744073709551615UL\n#define __PTRDIFF_MAX__ 9223372036854775807L\n#define __INTPTR_MAX__ 9223372036854775807L\n#define __UINTPTR_MAX__ 18446744073709551615UL\n"
                       : "#define __SIZE_MAX__ 18446744073709551615ULL\n#define __PTRDIFF_MAX__ 9223372036854775807LL\n#define __INTPTR_MAX__ 9223372036854775807LL\n#define __UINTPTR_MAX__ 18446744073709551615ULL\n");
    if (S->os == RCC_MACOS) RCC_puts(S, b, "#define __INTMAX_TYPE__ long int\n#define __UINTMAX_TYPE__ long unsigned int\n");
    if (S->os == RCC_WINDOWS) RCC_puts(S, b, "#define __INTMAX_TYPE__ long long int\n#define __UINTMAX_TYPE__ long long unsigned int\n#define __WCHAR_TYPE__ unsigned short\n#define __WINT_TYPE__ unsigned short\n#define __SIZEOF_WCHAR_T__ 2\n");
    else RCC_puts(S, b, S->unsigned_char ? "#define __WCHAR_TYPE__ unsigned int\n#define __WINT_TYPE__ unsigned int\n#define __SIZEOF_WCHAR_T__ 4\n"
                                         : "#define __WCHAR_TYPE__ int\n#define __WINT_TYPE__ unsigned int\n#define __SIZEOF_WCHAR_T__ 4\n");
    RCC_puts(S, b, S->ld64 ? "#define __SIZEOF_LONG_DOUBLE__ 8\n#define __LDBL_MANT_DIG__ 53\n#define __LDBL_DIG__ 15\n#define __LDBL_DECIMAL_DIG__ 17\n#define __LDBL_EPSILON__ 2.2204460492503131e-16L\n#define __LDBL_MIN__ 2.2250738585072014e-308L\n"
                             "#define __LDBL_MAX__ 1.7976931348623157e+308L\n#define __LDBL_MIN_EXP__ (-1021)\n#define __LDBL_MAX_EXP__ 1024\n#define __LDBL_MIN_10_EXP__ (-307)\n#define __LDBL_MAX_10_EXP__ 308\n"
                   : S->arch == RCC_X64 ? "#define __SIZEOF_LONG_DOUBLE__ 16\n#define __LDBL_MANT_DIG__ 64\n#define __LDBL_DIG__ 18\n#define __LDBL_DECIMAL_DIG__ 21\n#define __LDBL_EPSILON__ 1.08420217248550443401e-19L\n#define __LDBL_MIN__ 3.36210314311209350626e-4932L\n"
                             "#define __LDBL_MAX__ 1.18973149535723176502e+4932L\n#define __LDBL_MIN_EXP__ (-16381)\n#define __LDBL_MAX_EXP__ 16384\n#define __LDBL_MIN_10_EXP__ (-4931)\n#define __LDBL_MAX_10_EXP__ 4932\n"
                   : "#define __SIZEOF_LONG_DOUBLE__ 16\n#define __LDBL_MANT_DIG__ 113\n#define __LDBL_DIG__ 33\n#define __LDBL_DECIMAL_DIG__ 36\n#define __LDBL_EPSILON__ 1.92592994438723585305597794258492732e-34L\n#define __LDBL_MIN__ 3.36210314311209350626267781732175260e-4932L\n"
                             "#define __LDBL_MAX__ 1.18973149535723176508575932662800702e+4932L\n#define __LDBL_MIN_EXP__ (-16381)\n#define __LDBL_MAX_EXP__ 16384\n#define __LDBL_MIN_10_EXP__ (-4931)\n#define __LDBL_MAX_10_EXP__ 4932\n");
    /* mingw's headers use standard inline functions from GCC 4.3 on; glibc's use _Float128 */
    RCC_puts(S, b, S->os == RCC_WINDOWS ? "#define __GNUC_MINOR__ 3\n" : "#define __GNUC_MINOR__ 2\n");
    if (S->opt) RCC_puts(S, b, "#define __OPTIMIZE__ 1\n#define __NO_MATH_ERRNO__ 1\n"); else RCC_puts(S, b, "#define __NO_INLINE__ 1\n");
    if (S->pic) RCC_puts(S, b, "#define __PIC__ 2\n#define __pic__ 2\n");
    RCC_EXT_DEFS(S, b)
    if (S->defs.n) RCC_put(S, b, S->defs.p, S->defs.n);
}

/* Starts preprocessing a translation unit: forgets the macros of the last one
   and runs the predefined ones. */
static void RCC_pp_start(RCC_State *S, const char *path, char *buf, size_t size) {
    static const char *const names[] = {"__LINE__", "__FILE__", "__COUNTER__", "__DATE__", "__TIME__"};
    RCC_Buf b = {0};
    RCC_Sym *y;
    RCC_File *f;
    int i;
    for (i = 0; i <= S->msyms; i++)
        for (y = S->syms[i]; y; y = y->next) { y->macro = NULL; y->decl = NULL; y->tag = NULL; y->labelfn = 0; y->later = 0; }
    if (!RCC_CXX(S)) RCC_stdkeywords(S);
    for (f = S->files; f; f = f->next) { f->guard = NULL; f->once = 0; }
    for (i = 0; i < 5; i++) {
        y = RCC_intern(S, names[i]);
        y->macro = RCC_alloc(S, &S->perm, sizeof *y->macro);
        y->macro->builtin = (uint8_t)(i + 1);
        y->macro->nparam = -1;
    }
    S->ninc = S->nctx = S->nifs = S->ntv = S->indir = S->inif = S->haspeek = S->counter = 0;
    S->pack = S->npacks = S->linedelta = 0;
    S->linefile = NULL;
    S->replay = NULL;
    S->saved = NULL;
    f = RCC_new_file(S, RCC_strn(S, path, strlen(path)), buf, size);
    f->dir = -1;
    RCC_push_file(S, f);
    RCC_target_defs(S, &b);
    RCC_putz(S, &b, "");
    f = RCC_new_file(S, "<predefined>", b.p, b.n - 1);
    f->sys = 1;
    RCC_push_file(S, f);
}

/* Writes the preprocessed source, for -E. */
static void RCC_pp_print(RCC_State *S, FILE *o) {
    RCC_Tok t;
    const char *s;
    int first = 1, n;
    for (;;) {
        RCC_pp(S, &t);
        if (t.k == RCC_T_EOF) break;
        if (t.k >= RCC_T_KW) t.k = RCC_T_ID;
        if (t.fl & RCC_F_BOL && !first) fputc('\n', o);
        else if (!first && t.fl & RCC_F_SPACE) fputc(' ', o);
        n = RCC_spell(&t, &s);
        fwrite(s, 1, (size_t)n, o);
        first = 0;
    }
    fputc('\n', o);
}
