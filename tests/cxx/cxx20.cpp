// flags: -std=c++20
/* What came with C++20, except for what has a test of its own. */
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <memory>
#include <ranges>
#include <set>
#include <source_location>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace pnua {
struct E {}; struct E2 {}; struct A { [[no_unique_address]] E e; int x; }; struct B { int x; [[no_unique_address]] E e; [[no_unique_address]] E2 f; char c; };
struct C { [[no_unique_address]] E a; [[no_unique_address]] E b; char c; }; struct T { int i; char c; T(); }; struct D { [[no_unique_address]] T t; char d; };
void run() { printf("%d %d %d %d\n", (int)sizeof(A), (int)sizeof(B), (int)sizeof(C), (int)sizeof(D)); }
}
namespace plikely {
int f(int x) { if (x) [[likely]] return 1; else [[unlikely]] return 2; } [[nodiscard("why")]] int g(); void run() { printf("%d\n", f(1)); }
}
namespace pagg {
struct A { int a, b = 7; double c; }; struct B : A { int d; };
void run() { A a(1, 2, 3.5); A b(4); B c(A{1, 2, 3}, 9); int ar[](1, 2, 3); int as[4](5, 6); auto p = std::make_unique<A>(1, 2, 3.0); A *q = new A(8, 9); printf("%d %d %g %d %d %g %d %d %d %d %d %d\n", a.a, a.b, a.c, b.a, b.b, b.c, c.d, (int)(sizeof ar / 4), as[1], as[3], p->b, q->b); delete q; }
}
namespace ppackcap {
template<class... T> auto f(T... t) { return [...u = std::move(t)] { return (u + ... + 0); }; }
template<class... T> int g(T &&...t) { return [&...u = t]() { return (u++ + ...); }(); }
void run() { int a = 1, b = 2; int q = g(a, b); printf("%d %d %d %d\n", f(1, 2, 3)(), q, a, b); }
}
namespace plambdas {
auto cmp = [](int a, int b) { return a > b; };
using L = decltype([] { return 5; }); template<class T> struct X { T t; };
struct S { int v = 3; auto f() { return [=, this] { return v; }; } };
void run() { std::set<int, decltype(cmp)> s{1, 2, 3}; printf("%d\n", *s.begin()); decltype(cmp) c2, c3 = cmp; c2 = c3; X<L> x; printf("%d %d\n", x.t(), L{}()); std::unique_ptr<int, decltype([](int *p) { printf("del\n"); delete p; })> u(new int(4)); auto t = []<class T, int N>(T (&a)[N]) { return N; }; int ar[6]; printf("%d %d\n", t(ar), S{}.f()()); }
}
namespace pnttp {
template<size_t N> struct Str { char s[N]; constexpr Str(const char (&a)[N]) { for (size_t i = 0; i < N; i++) s[i] = a[i]; } };
template<Str S> void show() { printf("%s %d\n", S.s, (int)sizeof S.s); }
template<double D> double half() { return D / 2; }
struct P { int x, y; constexpr bool operator==(const P &) const = default; }; template<P p> struct Q { static constexpr int v = p.x * 10 + p.y; };
template<auto V> struct W { static constexpr auto v = V; };
template<Str S> auto operator""_s() { return sizeof S.s; }
void run() { show<"hello">(); show<"hi">(); printf("%g %g\n", half<3.0>(), half<-0.5>()); printf("%d %d\n", Q<P{1, 2}>::v, Q<P{3, 4}>::v); printf("%d %g\n", W<P{5, 6}>::v.y, W<2.5>::v); printf("%d\n", (int)"abc"_s); static_assert(__is_same(Q<P{1, 2}>, Q<P{1, 2}>) && !__is_same(W<1.0>, W<1.5>)); }
}
namespace pctad {
template<class T, class U> struct A { T a; U b; }; template<class... T> struct O : T... { using T::operator()...; };
template<class T> using V = std::vector<T>; template<class T> struct N { T v; N(T x) : v(x) {} }; template<class T> using NP = N<T *>;
void run() { A a{1, 2.5}; printf("%d %g %d\n", a.a, a.b, (int)sizeof a); O o{[](int) { return 1; }, [](double) { return 2; }}; printf("%d %d\n", o(1), o(1.0)); V v{1, 2, 3}; printf("%d\n", (int)v.size()); int i = 4; NP n(&i); printf("%d\n", *n.v); A c(3, 'c'); printf("%c\n", c.b); }
}
namespace pmisc {
namespace a::inline b::c { int v = 3; } struct BF { int a : 3 = 2; int b : 4 {5}; }; template<class T> struct M { typedef T type; }; template<class T> T::size_type sz(const T &t) { return t.size(); }
template<class T> auto conv(T x) -> M<T>::type { return x; } struct Ex { explicit(sizeof(int) == 4) Ex(int) {} };
int arrsum(const int (&a)[]) { return a[0] + a[1]; } int al(int (&&)[2]) { return 2; } struct Des { int a, b, c = 9; };
void run() { for (std::vector v{1, 2}; int x : v) printf("%d ", x); printf("%d\n", a::c::v); BF b; printf("%d %d %d\n", b.a, b.b, (int)sz(std::string("abc"))); int ar[2] = {4, 5}; printf("%d\n", arrsum(ar)); Des d{.a = 1, .c = 3}; printf("%d %d %d\n", d.a, d.b, d.c); printf("%d\n", conv(4)); int *p = new int[]{1, 2, 3}; printf("%d\n", p[2]); delete[] p; static_assert(-1 << 2 == -4); static_assert(__cpp_aggregate_bases); auto [x, y] = std::pair{1, 2}; auto l = [x, &y] { return x + y; }; printf("%d %s\n", l(), __cplusplus == 202002L ? "20" : "?"); }
}
namespace psrc {
static void f(std::source_location l = std::source_location::current()) { printf("%d %d %s\n", (int)l.line(), (int)l.column(), l.function_name()); }
void run() { f(); f(); static_assert(std::bit_cast<uint32_t>(1.0f) == 0x3f800000); printf("%d %d %d\n", std::popcount(7u), std::countl_zero((uint8_t)1), (int)std::bit_ceil(5u)); printf("%x\n", (unsigned)std::rotl(0x80000001u, 1)); }
}
namespace pranges {
void run() { std::vector v{5, 3, 1, 4, 2}; std::ranges::sort(v); for (int x : v | std::views::filter([](int i) { return i % 2; }) | std::views::transform([](int i) { return i * i; })) printf("%d ", x); for (int x : std::views::iota(1, 10) | std::views::take(3) | std::views::reverse) printf("%d ", x); std::span<int> s(v); printf("%d\n", s.subspan(1, 2)[1]); }
}
namespace pformat {
void run() { std::string s = std::format("{:>5}|{:x}|{:.3f}|{}", 42, 255, 3.14159, "hi"); puts(s.c_str()); }
}
namespace pcxstring {
constexpr int f() { std::vector<int> v{3, 1, 2}; std::sort(v.begin(), v.end()); std::string s = "hello world, a longer string than fits"; return v[0] * 100 + v[2] * 10 + (int)s.size(); } static_assert(f() > 0); void run() { printf("%d\n", f()); }
}
int main() { pnua::run(); plikely::run(); pagg::run(); ppackcap::run(); plambdas::run(); pnttp::run(); pctad::run(); pmisc::run(); psrc::run(); pranges::run(); pformat::run(); pcxstring::run(); }
