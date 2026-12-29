// flags: -std=c++20
#include <stdio.h>
#include <string.h>
#include <type_traits>
consteval int sq(int x) { return x * x; }
consteval int twice(int x) { return sq(x) + sq(x); }
constexpr int maybe(int x) { return std::is_constant_evaluated() ? x : -x; }
struct P { int a, b; consteval P(int x) : a(x), b(x * 2) {} P(int x, int y) : a(x), b(y) {} constexpr int sum() const { return a + b; } };
struct Fmt { const char *s; size_t n; consteval Fmt(const char *p) : s(p), n(0) { while (p[n]) n++; } };
static void show(Fmt f) { printf("%s has %d\n", f.s, (int)f.n); }
template<class T> consteval T add(T a, T b) { return a + b; }
constinit int g = sq(7);
struct B { virtual constexpr int f() const { return 1; } virtual constexpr ~B() {} int q = 3; };
struct D : B { int r; constexpr D(int x) : r(x) {} constexpr int f() const override { return r * 10 + q; } };
constexpr int viaptr(int x) { B *b = new D(x); int r = b->f(); delete b; return r; }
constexpr int arr(int n) { int *p = new int[n]{}; int s = 0; for (int i = 0; i < n; i++) p[i] = i; for (int i = 0; i < n; i++) s += p[i]; delete[] p; return s; }
struct R { int *p; constexpr R(int v) : p(new int(v)) {} constexpr ~R() { delete p; } };
constexpr int res(int v) { R a(v), b(v + 1); return *a.p * *b.p; }
constexpr D gd(4);
constexpr const B &gb = gd;
static_assert(gb.f() == 43);
static_assert(viaptr(5) == 53);
static_assert(arr(10) == 45);
static_assert(res(6) == 42);
constexpr int tr(int x) { try { if (x < 0) throw 1; return x + 1; } catch (...) { return -1; } }
static_assert(tr(3) == 4);
union U { int i; float f; };
constexpr int un() { U u{1}; u.f = 2.0f; return u.f == 2.0f; }
static_assert(un());
enum class Color { red, green = 5, blue };
struct UE { using enum Color; static int get(Color c) { switch (c) { case red: return 1; case green: return 2; case blue: return 3; } return 0; } };
namespace nn { enum E { e1 = 11, e2 }; }
const char *pick(const char *) { return "char"; }
const char *pick(const char8_t *) { return "char8_t"; }
int main() {
    int v = sq(5);
    printf("%d %d %d\n", v, twice(3), sq(sq(3)));
    P p = 4, q(1, 2);
    printf("%d %d %d\n", p.sum(), q.sum(), P(9).b);
    show("hello");
    printf("%d %g\n", add(3, 4), add(1.5, 2.25));
    printf("%d\n", g);
    int n = 3;
    printf("%d %d\n", maybe(n), viaptr(n));
    constexpr int m = maybe(4);
    printf("%d %d %d %d\n", m, arr(n), res(n), tr(-n));
    using enum Color;
    using enum nn::E;
    printf("%d %d %d %d\n", UE::get(blue), (int)green, e2, (int)UE::red);
    const char8_t *s = u8"h\u00e9";
    char8_t c = u8'x';
    printf("%s %s %d %d %d\n", pick(s), pick("a"), (int)sizeof(u8"h\u00e9"), c, s[1]);
    static_assert(!std::is_same_v<char8_t, unsigned char> && std::is_unsigned_v<char8_t>);
    char8_t ar[] = u8"abc";
    printf("%d\n", (int)sizeof ar);
    auto l = [](int x) consteval { return x + 1; };
    printf("%d\n", l(4));
    const B *bb = &gd;
    printf("%d\n", bb->f());
}
