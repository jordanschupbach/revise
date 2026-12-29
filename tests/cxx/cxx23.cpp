// flags: -std=c++23
/* What came with C++23. */
#include <cstdio>
#include <expected>
#include <string>
#include <utility>
#include <vector>

namespace pthist {
struct A { int v = 1; auto &get(this auto &self) { return self.v; } int f(this A a, int x) { a.v += x; return a.v; } template<class S> auto &&fw(this S &&s) { return std::forward<S>(s).v; } int g() { return f(5); } }; struct B : A { int w = 9; };
struct Fib { int operator()(this const auto &self, int n) { return n < 2 ? n : self(n - 1) + self(n - 2); } };
void run() { A a; a.get() = 4; const A c; printf("%d %d %d %d\n", a.f(3), a.v, c.get(), a.g()); auto fact = [](this auto self, int n) -> int { return n ? n * self(n - 1) : 1; }; printf("%d %d\n", fact(5), Fib{}(10)); B b; b.get() = 7; printf("%d %d\n", b.v, B{}.fw()); auto pf = &A::f; printf("%d\n", pf(a, 1)); }
}
namespace psub {
struct M { int d[6]{1, 2, 3, 4, 5, 6}; int &operator[](int i, int j) { return d[i * 3 + j]; } int operator[]() { return 77; } }; struct S { static int operator()(int x) { return x + 1; } static int operator[](int a, int b) { return a - b; } };
void run() { M m; m[1, 2] = 60; printf("%d %d %d %d\n", m[1, 2], m[], S{}(3), S{}[9, 2]); auto l = [](int x) static { return x; }; printf("%d %d\n", l(4), auto(5)); }
}
namespace pmisc23 {
constexpr int sw(int x) { static constexpr int t[] = {1, 2, 3}; goto end; end: return t[x]; }
void run() { auto n = 10uz; static_assert(__is_same(decltype(n), decltype(sizeof 0))); std::vector v{1, 2}; auto c = auto(v); auto d = auto{v}; c.push_back(3); printf("%d %d %d\n", (int)c.size(), (int)v.size(), sw(1)); if (true) { goto out; } out: }
template<class T> void bad() { if constexpr (sizeof(T) == 1) static_assert(false, "x"); } template void bad<int>();
#ifdef A
#elifndef B
#endif
struct X { X *operator->(); }; [[assume(1 == 1)]]; using T = int; void g() { for (using U = int; U u : {1, 2}) printf("%d", u); label: int k = 0; (void)k; auto l = [] [[nodiscard]] () { return 1; }; (void)l(); auto m = [] mutable { return 2; }; (void)m(); const char *s = "\x{41}\o{102}\u{43}"; puts(s); }
}
int main() { pthist::run(); psub::run(); pmisc23::run(); }
