// flags: -std=c++23
/* Smaller C++20 and C++23 rules: ranking of array conversions, destroying delete, arrays with
   values in parentheses, std::source_location, addresses in constant expressions. */
#include <compare>
#include <concepts>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <source_location>
#include <tuple>
#include <type_traits>

int f1(int const (&)[1]) { return 1; }
int f1(int const (&)[2]) { return 2; }
int f1(int const (&)[]) { return 3; }
int f2(int (&&)[]) { return 1; }
int f2(double (&&)[]) { return 2; }
int f2(int (&&)[2]) { return 3; }
int f3(int (&)[]) { return 1; }
int f3(int (&)[1]) { return 2; }

struct Killed {
    int i = 5;
    ~Killed() { printf("~Killed %d\n", i); }
    void operator delete(Killed *p, std::destroying_delete_t) { printf("delete %d\n", p->i); p->~Killed(); ::operator delete(p); }
};
struct Base { virtual ~Base() {} };
struct Derived : Base {
    ~Derived() { puts("~Derived"); }
    void operator delete(Derived *p, std::destroying_delete_t) { puts("delete Derived"); p->~Derived(); ::operator delete(p); }
};

struct Agg { int a, b, c; };
const Agg &ra(1, 2);
int sized[](1, 2, 3), braced[]({}, {});
static_assert(sizeof sized == 3 * sizeof(int) && sizeof braced == 2 * sizeof(int));

template <class T> concept Class = std::is_class_v<T>;
template <class T> concept Hollow = Class<T> && std::is_empty_v<T>;
template <class T> struct S {
    void f() requires Class<T> { puts("general"); }
    void f() requires Hollow<T> { puts("empty"); }
    int g(this S, auto) requires Class<T> { return 1; }
    static int g(auto) { return 2; }
};
struct Empty {};
struct Full { int i; };
template <> void S<Empty>::f() { puts("own empty"); }
template <> void S<Full>::f() { puts("own full"); }

namespace N { struct A {}; template <class T> int found(T) { return 7; } }

int call(auto fp() -> auto) { return fp(); }
int forty() { return 40; }

void where(std::source_location l = std::source_location::current()) { printf("%u:%u %s\n", l.line(), l.column(), l.function_name()); }
struct Placed { std::source_location at = std::source_location::current(); int i; };

struct Def {
    int v;
    Def &operator=(this Def &, const Def &) = default;
    bool operator==(this const Def &, const Def &) = default;
    auto operator<=>(this const Def &, const Def &) = default;
};

template <class... T> auto &at(auto &a, T... i) { return a[i...]; }
struct Grid { int v[4] = {1, 2, 3, 4}; int &operator[](int x, int y) { return v[x + 2 * y]; } int &operator[]() { return v[0]; } };

std::tuple<int, Killed> make(int i) { return {i, Killed{i}}; }
auto [ga, gb] = make(1);
int count() { static auto [n, k] = std::pair(1, 2L); static auto [m, l] = std::pair(5, 6L); return n++ * 100 + m++; }

struct P { int a; struct { int b; short c; }; long d; };
struct Q { const int a; struct { int b; short c; }; int d; };
static_assert(std::is_corresponding_member(&P::c, &Q::c) && !std::is_corresponding_member(&P::d, &Q::d) && !std::is_corresponding_member(&P::a, &Q::b));
static_assert(std::is_pointer_interconvertible_with_class(&P::a) && !std::is_pointer_interconvertible_with_class(&P::b));
static_assert(std::is_layout_compatible_v<const Full, Full> && !std::is_layout_compatible_v<P, Q>);
enum class Color { red, green };
static_assert(std::is_eq(Color::red <=> Color::red) && std::is_lt(Color::red <=> Color::green));

template <int... I> int pack() { static Full f(I...); Full g(I...); return f.i + g.i; }

const int *temporaries(const int &r) { return &r; }
struct Range { int v[3]; const int *begin() const { return v; } const int *end() const { return v + 3; } const Range &self() const { return *this; } ~Range() { puts("~Range"); } };

int main() {
    int one[1] = {1};
    printf("%d %d %d %d %d %d %d\n", f1({1}), f1({1, 2}), f1({}), f2({1}), f2({1.0}), f2({1, 2}), f3(one));
    delete new Killed;
    Base *b = new Derived;
    delete b;
    int *p = new int[](1, 2, 3);
    char *s = new char[]("text");
    printf("%d %s %d %d\n", p[2], s, ra.b, ra.c);
    delete[] p;
    delete[] s;
    S<Empty>().f(); S<Full>().f();
    printf("%d %d %d %d\n", S<Full>().g(1), S<int>().g(1), found<N::A>(N::A()), call(forty));
    where();
    Placed pl = {};
    printf("%u:%u\n", pl.at.line(), pl.at.column());
    [] { where(); }();
    Def d1{1}, d2{2};
    printf("%d %d", d1 == d2, d1 < d2);
    d1 = d2;
    printf(" %d\n", d1.v);
    Grid g;
    printf("%d %d %d %d\n", at(g), at(g, 1, 1), at(one, 0), gb.i);
    for (int i = 0; i < 3; i++) printf("%d ", count());
    printf("%d %d\n", pack<>(), pack<4>());
    int local[2];
    constexpr int known = 3;
    static_assert(&local[1] > &local[0] && !(&known < &known) && *&known == 3);
    auto ce = [](int n) consteval { return n + known + std::is_constant_evaluated(); };
    int x = 1;
    [x, ce](this auto) { static_assert(std::same_as<decltype(x), int>); printf("%d\n", ce(4) + x); }();
    [=] { static_assert(std::same_as<decltype((x)), const int &>); printf("%d\n", x); }();
    for (int i : Range{{1, 2, 3}}.self()) printf("%d\n", i);
}
