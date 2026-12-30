/* flags: -std=c++20 */
#include <cstdio>
/* __builtin_constant_p, whose argument never runs */
int g = 4;
const int k = 5;
template <int N> struct I { static const int v = N; };
constexpr int f(int p) { return __builtin_constant_p(p) ? 1 : 2; }
constexpr int inner(int p) { constexpr int z = __builtin_constant_p(p); const int q = 3; return z * 10 + __builtin_constant_p(q); }
template <class T> int tm(T a) { static_assert(!__builtin_constant_p(a)); return __builtin_constant_p(sizeof(a)); }
int main(int argc, char **) {
    constexpr bool x = __builtin_constant_p(argc), y = __builtin_constant_p(3), z = __builtin_constant_p(g + 1);
    static_assert(!x && y && !z);
    static_assert(I<__builtin_constant_p(argc)>::v == 0);
    int a[1 + __builtin_constant_p(argc)];
    static_assert(sizeof a == sizeof(int));
    auto l = [](int p) { constexpr int n = __builtin_constant_p(p); return n; };
    constexpr int c = f(3);
    int d = __builtin_constant_p(g++), e = __builtin_constant_p(k);
    std::printf("%d %d %d %d %d %d %d\n", c, d, e, g, l(1), inner(1), tm(2));
    switch (argc - argc) { case __builtin_constant_p(argc): std::puts("zero"); }
}
