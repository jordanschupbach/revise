/* what the optimizer rewrites, checked against the same thing written so that
   it cannot be optimized */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "../check.h"

/* ---- division by constants ---- */
static const int vals[] = {0, 1, -1, 2, -2, 3, 5, 6, 7, 9, 10, -10, 99, 100, 101, 640, 641, 65535, 65536, 0x7ffffffe, 0x7fffffff, -0x7fffffff, -0x7fffffff - 1, 0x12345678, -0x12345678};
#define DIVS(d) do { volatile int vd = (d); volatile unsigned ud = (unsigned)(d); volatile long long ld = (d); for (i = 0; i < n; i++) { \
    int x = vals[i]; unsigned u = (unsigned)x; long long l = (long long)x * 65537; \
    if ((d) == -1 && x == -0x7fffffff - 1) continue; \
    CHECK(x / (d) == x / vd); CHECK(x % (d) == x % vd); CHECK(u / (unsigned)(d) == u / ud); CHECK(u % (unsigned)(d) == u % ud); \
    CHECK(l / (d) == l / ld); CHECK(l % (d) == l % ld); CHECK((u + 1) / (unsigned)(d) == (u + 1) / ud); } } while (0)
static void division(void) {
    int i, n = sizeof vals / sizeof *vals;
    DIVS(1); DIVS(-1); DIVS(2); DIVS(-2); DIVS(3); DIVS(-3); DIVS(5); DIVS(6); DIVS(7); DIVS(-7); DIVS(8); DIVS(9); DIVS(10); DIVS(11); DIVS(12);
    DIVS(25); DIVS(26); DIVS(28); DIVS(60); DIVS(100); DIVS(125); DIVS(625); DIVS(641); DIVS(1000); DIVS(1024); DIVS(3600); DIVS(65536); DIVS(65537);
    DIVS(1000000); DIVS(0x7fffffff); DIVS(-0x7fffffff - 1); DIVS(0x55555555);
}

/* ---- memory: values must not survive stores that may change them ---- */
struct pair { int a, b; }; struct big { struct pair p[3]; double d; char c[7]; };
static int through(int *p, int *q) { int x = *p; *q = x + 1; return *p; }
static int partial(void) { union { unsigned u; unsigned char c[4]; } u; u.u = 0x01020304; u.c[0] = 9; return (int)(u.u & 0xff) + u.c[0]; }
static double pun(double d) { long long l; memcpy(&l, &d, 8); l ^= (long long)1 << 62; memcpy(&d, &l, 8); return d; }
static int idx(int *a, int i, int j) { a[i] = 1; a[j] = 2; return a[i]; }
static int global = 3; static void bump(void) { global++; }
static int calls(void) { int x = global; bump(); return global - x; }
static struct pair swap(struct pair p) { struct pair r; r.a = p.b; r.b = p.a; return r; }
static struct big fill(struct big b, int n) { b.p[1] = swap(b.p[1]); b.d += n; b.c[6] = (char)n; return b; }
static void memory(void) {
    int x = 5, y = 5, a[4] = {0}, local = 1, *p = &local; struct big b = {{{1, 2}, {3, 4}, {5, 6}}, 1.5, "abcdef"}, c;
    CHECK(through(&x, &x) == 6); CHECK(through(&x, &y) == 6); CHECK(y == 7); CHECK(partial() == 18); CHECK(pun(pun(1.25)) == 1.25);
    CHECK(idx(a, 1, 1) == 2); CHECK(idx(a, 1, 2) == 1); CHECK(calls() == 1); *p = 7; CHECK(local == 7);
    c = fill(b, 'z'); CHECK(c.p[1].a == 4 && c.p[1].b == 3 && b.p[1].a == 3); CHECK(c.d == 1.5 + 'z' && c.c[6] == 'z' && !b.c[6]); CHECK(!memcmp(c.c, "abcdefz", 7));
}

/* ---- loops: hoisted code must not run too early or too often ---- */
static int guarded(const int *p, int n) { int i, s = 0; for (i = 0; i < n; i++) if (p) s += *p; return s; }
static int divs(int a, int b, int n) { int i, s = 0; for (i = 0; i < n; i++) if (b) s += a / b; return s; }
static int growing(int *n, int *a) { int i, s = 0; for (i = 0; i < *n; i++) { s += i; if (i == 2) *n = 5; a[0] = s; } return s; }
static int nested(int n) { int i, j, k, s = 0; for (i = 0; i < n; i++) for (j = i; j < n; j++) { for (k = 0; k < 3; k++) s += (n * 7) ^ (i * j); if (s & 1) continue; if (s > 100000) break; s += 2; } return s; }
static int swaps(int n) { int a = 1, b = 2, c = 3, t; while (n-- > 0) { t = a; a = b; b = c; c = t; } return a * 100 + b * 10 + c; }
static unsigned gcd(unsigned a, unsigned b) { while (b) { unsigned t = a % b; a = b; b = t; } return a; }
static int until(const char *s) { const char *p = s; do if (*p == ',') goto out; while (*++p); return -1; out: return (int)(p - s); }
static void loops(void) {
    int n = 3, a[1];
    CHECK(guarded(NULL, 3) == 0); CHECK(guarded(&n, 3) == 9); CHECK(divs(1, 0, 4) == 0); CHECK(divs(9, 2, 4) == 16); CHECK(growing(&n, a) == 10); CHECK(a[0] == 10);
    CHECK(nested(9) == 6683); CHECK(swaps(0) == 123 && swaps(1) == 231 && swaps(2) == 312 && swaps(300) == 123); CHECK(gcd(1071, 462) == 21); CHECK(until("ab,c") == 2 && until("abc") == -1);
}

/* ---- many values at once, so that some live in memory ---- */
static double mix(double a, double b, double c, double d, double e, double f, double g, double h, double i, double j, int k, int l, int m, int n, int o, int p, int q, int r) {
    double s = 0; int t = 0, u;
    for (u = 0; u < 3; u++) {
        s += a * b + c * d + e * f + g * h + i * j; t += k * l + m * n + o * p + q * r;
        a += k; b += l; c += m; d += n; e += o; f += p; g += q; h += r; i += t; j += u;
        k ^= r; l += q; m -= p; n += o; o ^= n; p += m; q -= l; r += k; printf("%s", "");
    }
    return s + t + a + b + c + d + e + f + g + h + i + j + k + l + m + n + o + p + q + r;
}
static void pressure(void) { volatile double one = 1; double x = mix(one, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18); CHECK(x == mix(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18)); CHECK(x == 37621); }

/* ---- conditions, narrow types, recursion, jumps ---- */
static int narrow(int x) { signed char c = (signed char)x; unsigned short u = (unsigned short)x; c++; u += 2; return c + u; }
static int cmpf(double a, double b) { return (a < b) + 2 * (a <= b) + 4 * (a == b) + 8 * (a != b) + 16 * (a > b) + 32 * (a >= b) + 64 * !(a < b); }
static int pickf(double a, double b) { return a < b ? 1 : a > b ? 2 : a == b ? 3 : 4; }
static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static int even(unsigned n); static int odd(unsigned n) { return n ? even(n - 1) : 0; } static int even(unsigned n) { return n ? odd(n - 1) : 1; }
static jmp_buf env;
static int jumps(int n) { int i = 0, before = n * 2, after; after = n; if (setjmp(env) == 0) { i = 1; longjmp(env, 1); } return before + after + (i >= 0); }
static void misc(void) {
    volatile double nan = 0; double z = 0; nan = nan / nan;
    CHECK(narrow(127) == 1); CHECK(narrow(65535) == 1); CHECK(narrow(-2) == -1); CHECK(cmpf(1, 2) == 11 && cmpf(2, 1) == 120 && cmpf(1, 1) == 102 && cmpf(nan, 1) == 72);
    CHECK(pickf(1, 2) == 1 && pickf(2, 1) == 2 && pickf(z, z) == 3 && pickf(nan, z) == 4); CHECK(fib(15) == 610); CHECK(even(10) && !even(7)); CHECK(jumps(5) == 16);
}
/* ---- small objects in registers ---- */
typedef struct { int a, b; } Two;
typedef struct { float x, y, z; } Vec;
typedef struct { char c; short s; int i; double d; } Mix;
typedef union { long long l; double d; int i[2]; unsigned char c[8]; struct { signed o : 18; unsigned p : 14; int q; } f; } Bits;
typedef struct { long double l; int k; } Wide;
static Two two(int a, int b) { Two t; t.a = a; t.b = b; return t; }
static Two swap2(Two t) { return two(t.b, t.a); }
static Vec add(Vec a, Vec b) { Vec r; r.x = a.x + b.x; r.y = a.y + b.y; r.z = a.z + b.z; return r; }
static Mix mixed(Mix m) { Mix n = m; n.c++; n.s = (short)(n.s * 2); n.i += n.c; n.d = n.i; return n; }
static Two gone(Two *p) { Two a = *p, b = a; b.a++; *p = b; return a; }
static Wide wide(Wide w) { Wide v = w; v.l *= 2; v.k++; return v; }
static int bytes(int n) { Bits b, c; int i, t = 0; b.l = 0; for (i = 0; i < n; i++) { b.c[i & 7] = (unsigned char)(i + 1); c = b; t += c.i[i & 1]; } return t; }
static int computed(const Bits *p) { /* nothing is in registers here */
    static void *const go[] = {&&one, &&end}; Bits b; int n = 0;
one: b = *p++; n += b.f.q; goto *go[b.f.o]; end: return n;
}
static int kept(int n) { int a[4] = {5, 6, 7, 8}, t = 0; const int *p; for (p = a; p != a + 4; p++) t += *p * n; return t; }
static void objects(void) {
    Two t = swap2(two(3, 4)); Vec v = {1, 2, 3}; Mix m = {'a', 300, 7, 0}; Bits b[3]; Wide w = {1.5L, 2}; Two z = {0, 0};
    int i; CHECK(t.a == 4 && t.b == 3); t = gone(&t); CHECK(t.a == 4 && t.b == 3); gone(&t); CHECK(t.a == 5 && t.b == 3); CHECK(z.a == 0 && z.b == 0);
    for (i = 0; i < 3; i++) v = add(v, v); CHECK(v.x == 8 && v.y == 16 && v.z == 24); m = mixed(mixed(m)); CHECK(m.c == 'c' && m.s == 1200 && m.i == 7 + 'b' + 'c' && m.d == m.i);
    b[0].d = 1; CHECK(b[0].l == 0x3ff0000000000000 && b[0].i[1] == 0x3ff00000 && b[0].c[7] == 0x3f); for (i = 0; i < 3; i++) { b[i].f.o = i == 2; b[i].f.p = 0; b[i].f.q = i + 5; } CHECK(computed(b) == 18);
    w = wide(wide(w)); CHECK(w.l == 6 && w.k == 4); CHECK(bytes(3) == 0x1 + 0x201 * 0 + 0x30201); CHECK(kept(2) == 52);
}
int main(void) { objects(); division();
 memory(); loops(); pressure(); misc(); DONE(); }
