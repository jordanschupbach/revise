/* Memory, buffers, interning and diagnostics. */

static void RCC_die(RCC_State *S, const char *msg) {
    if (S->diag) S->diag(S->diaguser, msg);
    else fprintf(stderr, "%s\n", msg);
    S->nerrors++;
    if (S->err) longjmp(*S->err, 1);
    abort();
}

/* Is the stack nearly full? What nests in the source nests in the compiler, too. */
static int RCC_deep(const RCC_State *S) {
    char here;
    uintptr_t a = (uintptr_t)&here;
    return (a > S->stack ? a - S->stack : S->stack - a) > RCC_STACK;
}

static void *RCC_xrealloc(RCC_State *S, void *p, size_t n) {
    p = realloc(p, n);
    if (!p) RCC_die(S, RCC_PROG ": out of memory");
    return p;
}

static void *RCC_grow(RCC_State *S, void *p, int *cap, int elem) {
    int c = *cap ? *cap * 2 : 32;
    p = RCC_xrealloc(S, p, (size_t)c * (size_t)elem);
    memset((char *)p + (size_t)*cap * (size_t)elem, 0, (size_t)(c - *cap) * (size_t)elem);
    *cap = c;
    return p;
}

/* Returns zeroed memory that lives until the arena is reset. */
static void *RCC_alloc(RCC_State *S, RCC_Arena *A, size_t n) {
    char *r;
    n = RCC_ALIGN(n, (size_t)16);
    if ((size_t)(A->end - A->p) < n) {
        size_t cap = n > 65536 ? n : 65536;
        RCC_Chunk *c;
        if (A->head && A->head->cap < 1 << 20 && cap < A->head->cap * 2) cap = A->head->cap * 2;
        c = RCC_xrealloc(S, NULL, cap + 16);
        c->next = A->head;
        c->cap = cap;
        A->head = c;
        A->p = (char *)c + 16;
        A->end = A->p + cap;
    }
    r = A->p;
    A->p += n;
    return memset(r, 0, n);
}

/* Empties an arena, keeping its newest (largest) chunk for reuse. */
static void RCC_reset(RCC_Arena *A) {
    RCC_Chunk *c = A->head, *n;
    if (!c) return;
    for (n = c->next; n; n = c->next) { c->next = n->next; free(n); }
    A->p = (char *)c + 16;
    A->end = A->p + c->cap;
}

static void RCC_release(RCC_Arena *A) {
    RCC_reset(A);
    free(A->head);
    memset(A, 0, sizeof *A);
}

/* Makes room for n more bytes and returns where they go. */
static char *RCC_reserve(RCC_State *S, RCC_Buf *b, size_t n) {
    if (b->n + n > b->cap) {
        size_t c = b->cap ? b->cap * 2 : 1024;
        while (c < b->n + n) c *= 2;
        b->p = RCC_xrealloc(S, b->p, c);
        b->cap = c;
    }
    return b->p + b->n;
}

static size_t RCC_put(RCC_State *S, RCC_Buf *b, const void *p, size_t n) {
    size_t at = b->n;
    char *d = RCC_reserve(S, b, n);
    if (p && n) memcpy(d, p, n);
    else if (n) memset(d, 0, n);
    b->n += n;
    return at;
}

static size_t RCC_puts(RCC_State *S, RCC_Buf *b, const char *s) { return RCC_put(S, b, s, strlen(s)); }
static size_t RCC_putz(RCC_State *S, RCC_Buf *b, const char *s) { return RCC_put(S, b, s, strlen(s) + 1); }

static void RCC_putint(RCC_State *S, RCC_Buf *b, uint64_t v, int n) {
    char *d = RCC_reserve(S, b, 8);
    int i;
    for (i = 0; i < n; i++) d[i] = (char)(v >> (8 * i));
    b->n += (size_t)n;
}

static void RCC_padto(RCC_State *S, RCC_Buf *b, size_t n) {
    if (b->n < n) RCC_put(S, b, NULL, n - b->n);
}

static uint64_t RCC_rd(const void *p, int n) {
    const uint8_t *s = p;
    uint64_t v = 0;
    while (n--) v = v << 8 | s[n];
    return v;
}

static void RCC_wr(void *p, uint64_t v, int n) {
    uint8_t *d = p;
    int i;
    for (i = 0; i < n; i++) d[i] = (uint8_t)(v >> (8 * i));
}

static char *RCC_strn(RCC_State *S, const char *s, size_t n) {
    char *d = RCC_alloc(S, &S->perm, n + 1);
    memcpy(d, s, n);
    return d;
}

static char *RCC_fmt(RCC_State *S, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    return RCC_strn(S, tmp, strlen(tmp));
}

/* ---- identifiers ---- */

#define RCC_HASH0 2166136261u
#define RCC_HASH(h, c) (((h) ^ (uint8_t)(c)) * 16777619u)

static RCC_Sym *RCC_intern_h(RCC_State *S, const char *s, int len, uint32_t h) {
    RCC_Sym *y;
    int i;
    for (y = S->syms[h & (uint32_t)S->msyms]; y; y = y->next)
        if (y->hash == h && y->len == len && !memcmp(y->name, s, (size_t)len)) return y;
    if (S->nsyms++ > S->msyms) { /* rehash */
        int m = S->msyms * 2 + 1;
        RCC_Sym **t = RCC_xrealloc(S, NULL, (size_t)(m + 1) * sizeof *t), *n;
        memset(t, 0, (size_t)(m + 1) * sizeof *t);
        for (i = 0; i <= S->msyms; i++)
            for (y = S->syms[i]; y; y = n) {
                n = y->next;
                y->next = t[y->hash & (uint32_t)m];
                t[y->hash & (uint32_t)m] = y;
            }
        free(S->syms);
        S->syms = t;
        S->msyms = m;
    }
    y = RCC_alloc(S, &S->perm, sizeof *y + (size_t)len);
    y->hash = h;
    y->len = len;
    memcpy(y->name, s, (size_t)len);
    y->next = S->syms[h & (uint32_t)S->msyms];
    S->syms[h & (uint32_t)S->msyms] = y;
    return y;
}

/* Like RCC_intern, but never adds the name. */
static RCC_Sym *RCC_findsym(RCC_State *S, const char *s, int n) {
    uint32_t h = RCC_HASH0;
    RCC_Sym *y;
    int i;
    for (i = 0; i < n; i++) h = RCC_HASH(h, s[i]);
    for (y = S->syms[h & (uint32_t)S->msyms]; y; y = y->next) if (y->hash == h && y->len == n && !memcmp(y->name, s, (size_t)n)) return y;
    return NULL;
}

static RCC_Sym *RCC_intern(RCC_State *S, const char *s) {
    uint32_t h = RCC_HASH0;
    int n;
    for (n = 0; s[n]; n++) h = RCC_HASH(h, s[n]);
    return RCC_intern_h(S, s, n, h);
}

/* ---- diagnostics ---- */

static RCC_File *RCC_file_at(RCC_State *S, uint32_t loc) {
    int lo = 0, hi = S->nfilev;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (S->filetab[mid]->base <= loc) lo = mid;
        else hi = mid;
    }
    return S->nfilev && loc ? S->filetab[lo] : NULL;
}

/* Locations are byte offsets, so lines are only counted when one is needed.
   The last answer is cached because __LINE__ asks for increasing positions. */
static int RCC_line_at(RCC_State *S, uint32_t loc, RCC_File **pf) {
    RCC_File *f = RCC_file_at(S, loc);
    const char *p, *end;
    int n = 1;
    if (pf) *pf = f;
    if (!f) return 0;
    p = f->buf;
    end = f->buf + (loc - f->base);
    if (S->linefilep == f && S->lineptr <= end) { p = S->lineptr; n = S->lineno; }
    while ((p = memchr(p, '\n', (size_t)(end - p))) != NULL) { p++; n++; }
    S->linefilep = f;
    S->lineptr = end;
    S->lineno = n;
    return n;
}

static void RCC_report(RCC_State *S, uint32_t loc, const char *kind, const char *fmt, va_list ap) {
    char m[2048];
    RCC_File *f;
    int line = RCC_line_at(S, loc, &f), n = 0;
    if (f) {
        const char *at = f->buf + (loc - f->base), *b = at, *e = at;
        while (b > f->buf && b[-1] != '\n') b--;
        while (*e && *e != '\n') e++;
        if (S->linefile && loc > S->lineloc) line += S->linedelta;
        n = snprintf(m, 512, "%s:%d:%d: ", S->linefile && loc > S->lineloc ? S->linefile : f->path,
                     line, (int)(at - b) + 1);
        n += snprintf(m + n, 16, "%s: ", kind);
        n += vsnprintf(m + n, 900, fmt, ap);
        if (e - b < 200 && at - b < 200) { /* the source line, and a caret under it */
            n += snprintf(m + n, 260, "\n  %.*s\n  ", (int)(e - b), b);
            for (; b < at; b++) m[n++] = (char)(*b == '\t' ? '\t' : ' ');
            m[n++] = '^';
            m[n] = 0;
        }
    } else {
        n = snprintf(m, 64, RCC_PROG ": %s: ", kind);
        vsnprintf(m + n, 1500, fmt, ap);
    }
    if (S->diag) S->diag(S->diaguser, m);
    else fprintf(stderr, "%s\n", m);
}

static void RCC_reportf(RCC_State *S, uint32_t loc, const char *kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    RCC_report(S, loc, kind, fmt, ap);
    va_end(ap);
}

static void RCC_error(RCC_State *S, uint32_t loc, const char *fmt, ...) {
    va_list ap;
    int y = loc == S->tok.loc && (S->tok.k == RCC_T_ID || S->tok.k == RCC_K___rcc_later) ? S->tok.u.id->later : 0;
    RCC_EXT_ERROR(S);
    va_start(ap, fmt);
    if (y) RCC_reportf(S, loc, "error", "'%s' needs -std=c%s%02d or later", S->tok.u.id->name, RCC_CXX(S) ? "++" : "", y % 100);
    else RCC_report(S, loc, "error", fmt, ap);
    va_end(ap);
    S->nerrors++;
    if (S->err) longjmp(*S->err, 1);
    abort();
}

/* Is this in a system header, or from a macro of one? */
static int RCC_insys(RCC_State *S, uint32_t loc) {
    RCC_File *f = RCC_file_at(S, loc);
    return !f || f->sys || (S->tok.fl & RCC_F_SYS && S->tok.loc == loc);
}

static void RCC_warn(RCC_State *S, uint32_t loc, const char *fmt, ...) {
    va_list ap;
    if (S->nowarn || (loc && RCC_insys(S, loc))) return; /* others wrote the system's headers */
    va_start(ap, fmt);
    RCC_report(S, loc, S->werror ? "error" : "warning", fmt, ap);
    va_end(ap);
    S->nwarn++;
    if (S->werror) S->nerrors++;
}

static void RCC_pututf8(RCC_State *S, RCC_Buf *b, uint32_t c) {
    int n = c < 0x80 ? 0 : c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    RCC_putint(S, b, n ? ((0xf0u << (3 - n)) & 0xff) | c >> 6 * n : c, 1);
    while (n--) RCC_putint(S, b, 0x80 | (c >> 6 * n & 63), 1);
}

/* Refuses what version c of C, or cxx of C++, introduced if an older one is in
   use. ext: GCC had it as an extension before, so the GNU modes allow it. */
static void RCC_since(RCC_State *S, uint32_t loc, int c, int cxx, int ext, const char *what) {
    int y = RCC_CXX(S) ? cxx : c;
    if (S->std < y && !(ext && S->gnu) && !RCC_insys(S, loc)) RCC_error(S, loc, "%s needs -std=c%s%02d or later", what, RCC_CXX(S) ? "++" : "", y % 100);
}

/* Reads a whole file into malloc'd memory with a trailing NUL. */
static char *RCC_slurp(RCC_State *S, const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    char *b;
    size_t n = 0, cap = 0, k;
    long len;
    if (!f) return NULL;
    if (!fseek(f, 0, SEEK_END) && (len = ftell(f)) > 0 && len < 0x7fffffff) cap = (size_t)len;
    rewind(f);
    b = RCC_xrealloc(S, NULL, cap + 2);
    while ((k = fread(b + n, 1, cap + 1 - n, f)) > 0) {
        n += k;
        if (n > cap) { cap = cap * 2 + 4096; b = RCC_xrealloc(S, b, cap + 2); }
    }
    if (ferror(f)) { free(b); b = NULL; } /* e.g. a directory */
    fclose(f);
    if (b) b[n] = b[n + 1] = 0;
    *size = n;
    return b;
}
