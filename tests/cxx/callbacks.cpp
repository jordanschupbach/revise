// lambdas and function templates as callbacks, and class objects as template arguments
#include <algorithm>
#include <random>
#include <string>
#include <variant>
#include <vector>
#include <stdio.h>
template <class F> int guard(F &&f) noexcept { f(); return 0; }

// names that an enclosing lambda without captures cannot see are not captured by the inner one
struct Order {
    std::vector<int> order; int base = 3;
    void with(int (*f)(int *, std::size_t, int)) { f(order.data(), order.size(), 1); }
    void go() { with([](int *order, std::size_t count, int seed) { return guard([&] { std::seed_seq s{static_cast<unsigned>(seed), 2u}; std::mt19937_64 r(s); std::shuffle(order, order + count, r); }); }); }
    int call(int (*p)(int *, int)) { int x = 1; p(&x, 2); return x; }
    int add() { return call([](int *o, int base) { return guard([&] { *o += base; }); }); }
};
struct R { int n; };
static int nested() {
    R r{1}; { R &reader = r; (void)reader; } R reader = r;
    struct T { void *u; int (*b)(void *); } t{&r, [](void *u) noexcept { return guard([&] { auto &reader = *static_cast<R *>(u); reader.n += 1; }); }};
    t.b(t.u);
    auto draw = [&] { return reader.n + r.n; };
    const auto nd = [](void *c, int *v) noexcept { return guard([&] { *v = (*static_cast<decltype(draw) *>(c))(); }); };
    int v = 0; nd(&draw, &v);
    return v;
}

// a noexcept function template where a plain function pointer is wanted
struct Table { int (*start)(void *, unsigned long); void *u; };
template <class X> int start(void *u, unsigned long n) noexcept { return static_cast<X *>(u)->n += (int)n; }
struct Spec { int a, b; };
struct State { Spec spec; template <auto M> static int value(void *s, unsigned long x) noexcept { return static_cast<State *>(s)->spec.*M + (int)x; } };

// a parameter of class type whose conversion is constant
template <unsigned long N> struct IC { constexpr operator unsigned long() const noexcept { return N; } };
template <unsigned long N> int get(int x) { return (int)N + x; }
template <class I> int pick(I i, int x) { return get<i>(x) * 10 + get<i + 1>(x); }
struct Z {}; template <int N> int which(int) { return N; } template <class T> int which(int) { return -1; }

// the values of an unscoped enumeration decide what is narrowing
enum E { A, B }; struct O { int m; signed char n; };
static O narrow(bool r) { return O{r ? A : B, B}; }

int main() {
    Order o; o.order = {1, 2, 3}; o.go(); std::sort(o.order.begin(), o.order.end());
    printf("%d %d %d\n", o.order[0], o.add(), nested());
    R r{1}; const Table t{start<R>, &r}; int (*p)(void *, unsigned long) = start<R>; p(&r, 4); printf("%d\n", t.start(t.u, 2));
    State s{{1, 2}}; Table d{}; d = {&State::value<&Spec::b>, &s}; printf("%d\n", d.start(d.u, 1));
    printf("%d %d %d\n", pick(IC<2>{}, 5), which<Z>(0), which<IC<3>{}>(0));
    using V = std::variant<std::monostate, double, std::string>; V a = 1.0, b = std::string("x"), c = 2.0;
    printf("%d %d %d %d\n", a < b, a == b, a < c, c != V(2.0)); printf("%d\n", narrow(false).m);
}
