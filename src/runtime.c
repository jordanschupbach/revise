/* Functions that compiled code calls and that not every system has where rcc can
   find them. They are compiled from here when a program needs them. */

/* Complex * and /, as in Annex G of the C standard: T is the type, and N the name. */
static const char RCC_cplxsrc[] =
    "#define X(x) ((x) - (x) != 0 && (x) == (x))\n" /* infinite */
    "#define F(x) ((x) - (x) == 0)\n"
    "#define C(x, y) (__builtin_signbit(y) ? -(T)(x) : (T)(x))\n"
    "#define Z(x) if (x != x) x = C(0, x);\n"
    "#define A(x) (x < 0 ? -x : x)\n"
    "__attribute__((visibility(\"hidden\"))) T _Complex N(T a, T b, T c, T d) {\n"
    "    T x, y, inf = __builtin_inf();\n"
    "#ifdef DIV\n"
    "    T m = A(c) > A(d) ? A(c) : A(d), r, a0 = a, b0 = b, c0 = c, d0 = d;\n"
    "    if (F(m) && m > BIG) { a /= 4; b /= 4; c /= 4; d /= 4; }\n"
    "    else if (m < 1 / BIG * 65536 && m != 0) { T k = (T)(1ull << 63) * 2; a *= k; b *= k; c *= k; d *= k; }\n"
    "    if (A(c) < A(d)) { r = c / d; m = c * r + d; x = (a * r + b) / m; y = (b * r - a) / m; }\n"
    "    else { r = d / c; m = d * r + c; x = (b * r + a) / m; y = (b - a * r) / m; }\n"
    "    if (x != x && y != y) {\n"
    "        a = a0; b = b0; c = c0; d = d0;\n"
    "        if (c == 0 && d == 0 && (a == a || b == b)) { x = C(inf, c) * a; y = C(inf, c) * b; }\n"
    "        else if ((X(a) || X(b)) && F(c) && F(d)) { a = C(X(a), a); b = C(X(b), b); x = inf * (a * c + b * d); y = inf * (b * c - a * d); }\n"
    "        else if ((X(c) || X(d)) && F(a) && F(b)) { c = C(X(c), c); d = C(X(d), d); x = 0 * (a * c + b * d); y = 0 * (b * c - a * d); }\n"
    "    }\n"
    "#else\n"
    "    x = a * c - b * d; y = a * d + b * c;\n"
    "    if (x != x && y != y) {\n"
    "        int r = 0;\n"
    "        T p = a * c, q = b * d, s = a * d, t = b * c;\n"
    "        if (X(a) || X(b)) { a = C(X(a), a); b = C(X(b), b); Z(c) Z(d) r = 1; }\n"
    "        if (X(c) || X(d)) { c = C(X(c), c); d = C(X(d), d); Z(a) Z(b) r = 1; }\n"
    "        if (!r && (X(p) || X(q) || X(s) || X(t))) { Z(a) Z(b) Z(c) Z(d) r = 1; }\n"
    "        if (r) { x = inf * (a * c - b * d); y = inf * (a * d + b * c); }\n"
    "    }\n"
    "#endif\n"
    "    return __builtin_complex(x, y);\n"
    "}\n";

/* What libatomic does with objects that no instruction can handle. */
static const char RCC_atomsrc[] =
    "typedef unsigned char C;\nstatic C L;\n"
    "static void G(void) { while (__atomic_exchange_n(&L, 1, 5)) {} }\nstatic void U(void) { __atomic_store_n(&L, 0, 3); }\n"
    "static void M(volatile C *d, volatile C *s, __SIZE_TYPE__ n) { while (n--) *d++ = *s++; }\n#define F __attribute__((visibility(\"hidden\")))\n"
    "F void __atomic_load(__SIZE_TYPE__ n, C *p, C *r, int m) { G(); M(r, p, n); U(); }\n"
    "F void __atomic_store(__SIZE_TYPE__ n, C *p, C *v, int m) { G(); M(p, v, n); U(); }\n"
    "F void __atomic_exchange(__SIZE_TYPE__ n, C *p, C *v, C *r, int m) { G(); while (n--) { C o = *p; *p++ = *v++; *r++ = o; } U(); }\n"
    "F _Bool __atomic_compare_exchange(__SIZE_TYPE__ n, C *p, C *e, C *v, int m, int f) {\n"
    "    __SIZE_TYPE__ i = 0;\n    G();\n    while (i < n && p[i] == e[i]) i++;\n"
    "    if (i == n) M(p, v, n); else M(e, p, n);\n    U();\n    return i == n;\n}\n";

static void RCC_dosource(RCC_State *S, const char *path, const char *src);

static int RCC_missing(RCC_State *S, const char *name) {
    const RCC_Sym *y = RCC_intern(S, name);
    return y->link && S->lsym[y->link - 1].sec == RCC_SEC_UNDEF && S->lsym[y->link - 1].refd;
}

/* Compiles src, which finds defs defined but nothing from the command line. */
static void RCC_ownsource(RCC_State *S, const char *path, const char *defs, const char *src) {
    RCC_Buf old = S->defs;
    memset(&S->defs, 0, sizeof S->defs);
    RCC_puts(S, &S->defs, defs);
    RCC_dosource(S, path, src);
    free(S->defs.p);
    S->defs = old;
}

/* Called once everything of the program is there. */
static void RCC_runtime(RCC_State *S) {
    static const char *const types[] = {"sfloat\0001e37f", "ddouble\0001e307", "xlong double\0001e4930L", "tlong double\0001e4930L"};
    static const char *const at[] = {"load", "store", "exchange", "compare_exchange"};
    int i;
    for (i = 0; i < 4; i++)
        if (RCC_missing(S, RCC_fmt(S, "%s__atomic_%s", S->os == RCC_MACOS ? "_" : "", at[i]))) { RCC_ownsource(S, "<atomic>", "", RCC_atomsrc); break; }
    for (i = 0; i < 8; i++) {
        const char *t = types[i / 2], *n = RCC_fmt(S, "%s__%s%cc3", S->os == RCC_MACOS ? "_" : "", i & 1 ? "div" : "mul", *t);
        if (RCC_missing(S, n)) RCC_ownsource(S, "<complex>", RCC_fmt(S, "#define T %s\n#define BIG %s\n#define N %s\n%s", t + 1, t + strlen(t) + 1, n + (S->os == RCC_MACOS), i & 1 ? "#define DIV\n" : ""), RCC_cplxsrc);
    }
}
