/* One list of functions over many argument types. ABI_IMPL provides them. */
#include <stdarg.h>
#include <string.h>
struct C1 { char a; }; struct S3 { char a, b, c; }; struct S5 { char a[5]; }; struct I2 { int a, b; }; struct L2 { long long a, b; };
struct F1 { float a; }; struct F2 { float a, b; }; struct F3 { float a, b, c; }; struct F4 { float a, b, c, d; }; struct D2 { double a, b; }; struct D4 { double a, b, c, d; };
struct Mix { int i; double d; }; struct Mix2 { float f; int i; double d; }; struct Big { int x[5]; }; struct LD { long double l; }; struct Nest { struct F1 f; struct { short s; char c; } n; };
union U { double d; long long l; }; struct Arr { float f[2]; }; struct P { void *p; struct C1 c; }; struct __attribute__((aligned(16))) A16 { long long a, b; }; struct Half { _Alignas(16) char c; }; struct Bf { unsigned a : 3, b : 10; int c : 7; };
#define ABI_LIST(X) X(C1, struct C1) X(S3, struct S3) X(S5, struct S5) X(I2, struct I2) X(L2, struct L2) X(F1, struct F1) X(F2, struct F2) X(F3, struct F3) \
    X(F4, struct F4) X(D2, struct D2) X(D4, struct D4) X(Mix, struct Mix) X(Mix2, struct Mix2) X(Big, struct Big) X(LD, struct LD) X(Nest, struct Nest) \
    X(U, union U) X(Arr, struct Arr) X(P, struct P) X(Bf, struct Bf) X(A16, struct A16) X(Half, struct Half) X(ch, signed char) X(us, unsigned short) X(in, int) X(ll, long long) X(fl, float) X(db, double) X(ld, long double) \
    X(cf, float _Complex) X(cd, double _Complex) X(cld, long double _Complex) X(ci, int _Complex)
/* one: a value alone. mid: between scalars. many: enough to run out of registers. ret: result with a hidden pointer or registers */
#define ABI_DECL(N, T) T one_##N(T a); int mid_##N(int i, T a, double d, T b, long long l); T many_##N(int i1, double d1, T a, T b, T c, int i2, T d, double d2, T e, float f, T g, int i3);
ABI_LIST(ABI_DECL)
#ifdef ABI_IMPL
#define ABI_DEF(N, T) \
    T one_##N(T a) { return a; } \
    int mid_##N(int i, T a, double d, T b, long long l) { T x; memcpy(&x, &b, sizeof x); return i == 11 && d == 2.5 && l == 1234567890123LL && !abi_same(&a, &x, #N); } \
    T many_##N(int i1, double d1, T a, T b, T c, int i2, T d, double d2, T e, float f, T g, int i3) { \
        static T bad; if (i1 != 1 || d1 != 1.5 || i2 != 2 || d2 != 2.5 || f != 3.5f || i3 != 3 || abi_same(&a, &b, #N) || abi_same(&c, &d, #N) || abi_same(&e, &g, #N) || abi_same(&a, &g, #N)) return bad; return e; }
#define abi_same(p, q, n) abi_cmp(p, q, n)
static int abi_cmp(const void *a, const void *b, const char *n) { return memcmp(a, b, !strcmp(n, "C1") || !strcmp(n, "Half") || !strcmp(n, "ch") ? 1 : !strcmp(n, "us") ? 2 : !strcmp(n, "S3") ? 3 : !strcmp(n, "S5") ? 5 : !strcmp(n, "P") ? 9 : !strcmp(n, "ld") || !strcmp(n, "LD") || !strcmp(n, "cld") ? 8 : 4); }
ABI_LIST(ABI_DEF)
#endif
#ifndef ABI_ONLY_IMPL
#define ABI_FILL(p, n) do { size_t k_; memset(p, 0, n); for (k_ = 0; k_ < (n); k_++) ((unsigned char *)(p))[k_] = (unsigned char)(k_ % 8 == 7 ? 0x40 : k_ + 1); } while (0)
#define ABI_CALL(N, T) { static T v, r; T (*volatile f1)(T) = one_##N; T (*volatile f2)(int, double, T, T, T, int, T, double, T, float, T, int) = many_##N; \
    if (!strcmp(#N, "ld") || !strcmp(#N, "LD") || !strcmp(#N, "cld")) { *(long double *)(void *)&v = 1.25L; } else ABI_FILL(&v, sizeof v); \
    r = f1(v); CHECK(!abi_cmp(&r, &v, #N)); CHECK(mid_##N(11, v, 2.5, v, 1234567890123LL)); \
    memset(&r, 0, sizeof r); r = f2(1, 1.5, v, v, v, 2, v, 2.5, v, 3.5f, v, 3); CHECK(!abi_cmp(&r, &v, #N)); }
#ifndef ABI_IMPL
static int abi_cmp(const void *a, const void *b, const char *n) { return memcmp(a, b, !strcmp(n, "C1") || !strcmp(n, "Half") || !strcmp(n, "ch") ? 1 : !strcmp(n, "us") ? 2 : !strcmp(n, "S3") ? 3 : !strcmp(n, "S5") ? 5 : !strcmp(n, "P") ? 9 : !strcmp(n, "ld") || !strcmp(n, "LD") || !strcmp(n, "cld") ? 8 : 4); }
#endif
static void abi_calls(void) { ABI_LIST(ABI_CALL) }
#endif
