// flags: -std=c++20
/* Constants of type long double, which are in the format of the target. */
#include <cstdio>
constexpr long double x = 1.5L; struct A { long double a; int b; }; constexpr A k{2.5L, 3}; static long double z = x * 2;
int main() { const long double *p = &x; const A *q = &k; printf("%Lg %Lg %d %Lg\n", *p, q->a, q->b, z); }
template<long double L> struct Q { static long double f() { return L; } }; constexpr long double sq(long double v) { long double a[2] = {v, v * v}; return a[1] + a[0]; } constexpr long double w = sq(-3.25L), tiny = 1e-300L, inf = __builtin_infl();
struct R { R() { printf("%Lg %Lg %Lg %Lg %Lg\n", w, *&tiny, *&inf, Q<0.1L>::f(), Q<-2.0L>::f()); } } r;
constexpr int cmpx(long double a, long double b) { return (a < b) + 2 * (a <= b) + 4 * (a > b) + 8 * (a >= b) + 16 * (a == b) + 32 * (a != b); }
constexpr int c1 = cmpx(1, 2), c2 = cmpx(2, 2), c3 = cmpx(3, 2); constexpr double dd = (double)(sq(1.5L) / 3); constexpr long li = (long)(sq(-7) - 0.5L); constexpr long double fl = 3 + 0.5f; constexpr float ff = (float)sq(0.5L);
struct R2 { R2() { printf("%d %d %d %g %ld %Lg %g\n", c1, c2, c3, dd, li, fl, ff); } } r2;
