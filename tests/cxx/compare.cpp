// flags: -std=c++20
#include <compare>
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
static const char *nm(std::strong_ordering o) { return o < 0 ? "less" : o > 0 ? "greater" : "equal"; }
static const char *nm(std::weak_ordering o) { return o < 0 ? "wless" : o > 0 ? "wgreater" : "wequiv"; }
static const char *nm(std::partial_ordering o) { return o < 0 ? "pless" : o > 0 ? "pgreater" : o == 0 ? "pequiv" : "unordered"; }
struct A { int x; short y; char z[3]; auto operator<=>(const A &) const = default; };
struct B : A { double d; auto operator<=>(const B &) const = default; };
struct C { int a, b; bool operator==(const C &) const = default; };
struct D { std::string s; std::vector<int> v; friend auto operator<=>(const D &, const D &) = default; };
struct L { int v; bool operator<(const L &o) const { return v < o.v; } bool operator==(const L &o) const { return v == o.v; } };
struct M { L l; std::weak_ordering operator<=>(const M &) const = default; };
struct E { int v; std::strong_ordering operator<=>(int o) const { return v <=> o; } bool operator==(int o) const { return v == o; } };
struct F { int v; friend bool operator==(const F &a, long b) { return a.v == b; } };
struct Old { int v; bool operator==(const Old &o) { return v == o.v; } };
struct G { int v; bool operator==(const G &) const = default; bool operator<(const G &) const = default; std::strong_ordering operator<=>(const G &o) const { return o.v <=> v; } bool operator!=(const G &) const = default; };
struct H { int v; bool operator==(const H &) const; }; bool H::operator==(const H &) const = default;
template<class T> struct P { T a; T b; friend bool operator==(const P &, const P &) = default; auto operator<=>(const P &) const = default; };
enum class Color { red, green }; enum Un { u1 = 3, u2 };
struct Arr { int m[2][2]; bool operator==(const Arr &) const = default; };
struct Bits { unsigned a : 3; unsigned : 5; unsigned b : 7; auto operator<=>(const Bits &) const = default; };
struct N { D d; constexpr static int k = 3; bool operator==(const N &) const = default; };
struct NoCmp {}; struct Del { NoCmp n; bool operator==(const Del &) const = default; };
template<class T> concept Eq = requires(T a, T b) { a == b; };
static_assert(Eq<C> && !Eq<Del> && Eq<N> && !Eq<NoCmp> && Eq<A>);
constexpr C c1{1, 2}, c2{1, 3};
static_assert(c1 != c2 && c1 == C{1, 2});
static_assert(A{1, 2, "a"} < A{1, 2, "b"});
static_assert(noexcept(c1 == c2));
static_assert((1 <=> 2) < 0 && (2.0 <=> 1.0) > 0 && ('a' <=> 'a') == 0);
static_assert(std::is_eq(3 <=> 3));
static_assert(std::is_same_v<decltype(P<double>{} <=> P<double>{}), std::partial_ordering>);
static_assert(std::is_same_v<decltype(1 <=> 2), std::strong_ordering>);
int calls; static int next() { return ++calls; }
int main() {
    A a{1, 2, "ab"}, b{1, 2, "ac"};
    printf("%s %s %d%d%d%d%d%d\n", nm(a <=> b), nm(b <=> a), a < b, a <= b, a > b, a >= b, a == b, a != b);
    B x, y; x.x = y.x = 1; x.y = y.y = 2; x.z[0] = y.z[0] = 0; x.z[1] = y.z[1] = 0; x.z[2] = y.z[2] = 0; x.d = 1.0; y.d = 0.0 / 0.0;
    printf("%s %s %d%d%d\n", nm(x <=> y), nm(x <=> x), x < y, x == y, x == x);
    D d{"abc", {1, 2}}, e{"abc", {1, 3}};
    printf("%s %d%d%d\n", nm(d <=> e), d < e, d == e, d == d);
    printf("%s %d\n", nm(M{{2}} <=> M{{1}}), M{{2}} >= M{{1}});
    E v{5};
    printf("%d%d%d%d%d %s\n", v < 6, 6 > v, 5 == v, 5 != v, 4 < v, nm(3 <=> v));
    F f{7};
    printf("%d%d%d%d\n", f == 7, 7 == f, f != 7, 8 != f);
    Old o1{1}, o2{1};
    printf("%d%d\n", o1 == o2, o1 != o2);
    G g{1}, h{2};
    printf("%d%d%d%d\n", g < h, g > h, g == h, g != h);
    printf("%d\n", H{1} == H{1});
    P<int> p{1, 2}, q{1, 3};
    printf("%d%d%d\n", p < q, p == q, p != q);
    Color r = Color::red, s = Color::green; Un u = u1;
    printf("%s %s %s\n", nm(r <=> s), nm(u <=> 3), nm(u2 <=> u));
    Arr m{{{1, 2}, {3, 4}}}, n = m; n.m[1][1] = 5;
    printf("%d%d\n", m == n, m == m);
    Bits i{1, 2}, j{1, 3};
    printf("%s\n", nm(i <=> j));
    int k = next() <=> next() < 0; printf("%d %d\n", k, calls);
    int ar[3]; int *pa = ar, *pb = ar + 1; const int *pc = ar;
    printf("%s %s\n", nm(pa <=> pb), nm(pa <=> pc));
    std::map<std::string, int> m1{{"a", 1}}, m2{{"a", 2}};
    printf("%s %d\n", nm(m1 <=> m2), m1 == m2);
    unsigned uu = 3; printf("%s %s %s\n", nm(uu <=> 4u), nm(uu <=> 2), nm(1.5f <=> 1));
    printf("%s %s\n", nm(std::string("a") <=> "b"), nm(std::pair{1, 2.0} <=> std::pair{1, 1.0}));
    printf("%s\n", nm(std::compare_three_way{}(1, 2)));
}
