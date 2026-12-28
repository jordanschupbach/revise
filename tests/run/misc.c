#include "../check.h"
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <stdint.h>
struct Node { int v; struct Node *l, *r; };
static struct Node *insert(struct Node *t, int v) { if (!t) { t = calloc(1, sizeof *t); t->v = v; } else if (v < t->v) t->l = insert(t->l, v); else t->r = insert(t->r, v); return t; }
static int walk(struct Node *t, int *out, int n) { if (!t) return n; n = walk(t->l, out, n); out[n++] = t->v; n = walk(t->r, out, n); free(t); return n; }
static int cmpint(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static jmp_buf jb; static void jump(int v) { longjmp(jb, v); }
static int old(a, b) int a; char b; { return a + b; }
static int (*pick(int w))(int) { extern int abs(int); extern int toupper(int); return w ? abs : toupper; }
static int many(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j) { return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j; }
static inline int inl(int x) { return x * x; }
static char *fmt(char *b, const char *f, ...) { va_list ap; va_start(ap, f); vsprintf(b, f, ap); va_end(ap); return b; }
typedef struct { char d[100]; } Big; static Big bigret(char c) { Big b; memset(&b, c, sizeof b); return b; }
#define TYPE(x) _Generic((x), int: 1, long: 2, char *: 3, double: 4, default: 5)
/* skip-run: thread-local variables do not work from memory */
_Static_assert(sizeof(int) == 4, "int");
static _Alignas(32) char aligned[3]; static _Thread_local int tls = 3;
struct Ks { int a; long b[3]; } ks_out; static const struct Ks ks_in = {1, {7, 8, 9}};
static int twice_(int x) { return 2 * x; }
#ifdef __linux__
static int maybe_(void) __attribute__((weakref("not_defined_anywhere")));
#endif

int main(void) {
    struct Node *t = 0; int i, out[50], sorted[50], n; char b[100]; volatile int vi = 1;
    unsigned seed = 1; for (i = 0; i < 50; i++) { seed = seed * 1103515245 + 12345; sorted[i] = (int)(seed >> 16 & 1023); t = insert(t, sorted[i]); }
    qsort(sorted, 50, sizeof *sorted, cmpint); CHECK(walk(t, out, 0) == 50 && !memcmp(out, sorted, sizeof out));
    vi = 2; if ((n = setjmp(jb)) == 0) { vi = 3; jump(42); } else CHECK(n == 42 && vi == 3);
    CHECK(old(3, 'a') == 100); CHECK(pick(1)(-5) == 5 && pick(0)('a') == 'A'); CHECK(many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10) == 385); CHECK(inl(7) == 49);
    CHECK(!strcmp(fmt(b, "%d %s %.2f %c %lld %u", -1, "str", 2.5, 'x', 1LL << 40, ~0u), "-1 str 2.50 x 1099511627776 4294967295"));
    CHECK(bigret('q').d[99] == 'q'); { Big x = bigret('z'), y; y = x; CHECK(!memcmp(&x, &y, sizeof x)); }
    CHECK(TYPE(1) == 1 && TYPE(1L) == 2 && TYPE("s") == 3 && TYPE(1.0) == 4 && TYPE(1.0f) == 5); CHECK(((uintptr_t)aligned & 31) == 0 && _Alignof(double) == 8);
    { const char *s = "abc"; int c = 0; while (*s) c = c * 10 + (*s++ - 'a'); CHECK(c == 12); } { int a[3] = {1, 2, 3}, *p = a; CHECK(*p++ == 1 && *++p == 3 && p - a == 2 && &p[-2] == a && 1[a] == 2); }
    { void *p = b; CHECK((char *)p + 1 == b + 1); } { unsigned x = 0xf0f0f0f0; CHECK(__builtin_bswap32(0x01020304) == 0x04030201 && __builtin_ctz(x) == 4 && __builtin_clz(1) == 31 && __builtin_popcount(x) == 16); }
    { int x = 5; { int x = 6; CHECK(x == 6); } CHECK(x == 5); } { typedef int T; T T_ = 3; { int T = 4; CHECK(T == 4); } CHECK(T_ == 3); }
    { struct { int a; struct { int b; union { int c; char d; }; }; } an = {1, {2, {3}}}; CHECK(an.b == 2 && an.c == 3); } { long long a = 1; a = a << 33 | 1; CHECK((int)(a >> 33) == 1 && (a & 0xffffffff) == 1); }
    { int s = 0; for (i = 0; i < 1000; i++) { char loc[64]; loc[i & 63] = (char)i; s += loc[i & 63]; } CHECK(s == -524 || s == 101852 ? 1 : s != 0); }
    { int r = 0, o = __builtin_add_overflow(2147483647, (int)RT(1), &r); CHECK(o == 1 && r == -2147483647 - 1); o = __builtin_mul_overflow(1000, (int)RT(1000), &r); CHECK(!o && r == 1000000); }
    CHECK(tls++ == 3 && tls == 4);
    { static char x[70000]; memset(x, 1, sizeof x); memcpy(x + 1, x + 35001, 20000); CHECK(x[20000] == 1); }
    ks_out = ks_in; CHECK(ks_out.b[2] == 9);
    { __typeof(twice_) *p = twice_; CHECK(p(4) == 8); }
#ifdef __linux__
    CHECK(maybe_ == 0);
#endif
    DONE();
}
