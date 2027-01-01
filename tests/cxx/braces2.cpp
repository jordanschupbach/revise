// which constructor or aggregate a list means, declarations that look like functions, and other corners found with datamunge
// flags: -std=c++20
#include <cstdio>
#include <utility>
#include <vector>
#include <complex>
#include <memory>
#include <cstddef>
enum class F { a, b };
struct Pc { F f; double p; };
struct Pq { Pc c; explicit Pq(Pc x) : c(x) {} };
struct Opt { int k = 0; };
struct Mat { int n; explicit Mat(const std::vector<std::vector<double>> &v, const Opt &o = {}) : n((int)v.size() + o.k) {} };
struct Cfg { int a = 0, b = 0, c = 0; int s() const { return a + b + c; } };
struct Ro { double ls = 1; bool fit = true; };
struct Rbf { double l; explicit Rbf(double a = 1, double b = 2) : l(a + b) {} explicit Rbf(const Ro &o) : l(o.ls) {} };
struct Pp { std::vector<double> o, d; };
int f(Pp) { return 1; }
int f(const std::vector<double> &) { return 2; }
struct Nest { Cfg c; int d; };
namespace n {
struct V { double x = 0, y = 0; V() = default; V(double a, double b) : x(a), y(b) {} };
struct Arc { double s; Arc(V a, V b, double r) : s(a.x + b.x + r) {} };
}
struct H { // a pack in this->f<X>()
    template <int I> int get() const { return I; }
    template <class G, int... X> auto ap(G &&g, std::integer_sequence<int, X...>) -> decltype(g(this->get<X>()...)) { return g(this->get<X>()...); }
};
namespace s { struct P { int v; }; }
struct Fig { int x; };
Fig plot(const s::P &p);
namespace d { // a friend, declared again later
Fig plot(const s::P &p) { return {p.v}; }
class L { public: s::P p; friend Fig plot(const L &l) { return d::plot(l.p); } };
Fig plot(const L &l);
}
static int adds; // our own function with a name like a built-in
template <class T> void __atomic_mine(T *p) { ++adds; ++*p; }
std::complex<long double> twice(std::complex<long double> z) { return {2 * z.real(), 2 * z.imag()}; }
int main() {
    std::printf("%g %g %d %d %g %d %d\n", Pc({F::a, 0.5}).p, Pq({F::a, 0.5}).c.p, Mat({{2}}).n, Cfg({31, 8, 32}).s(), Rbf({.ls = 0.8, .fit = false}).l, f({0, 1}), Nest({1, 2, 3, 4}).d);
    n::Arc arc(n::V(), n::V(1, 0), 2.0);
    std::printf("%g\n", arc.s);
    auto z = [] { return 3; };
    auto t = [](int a, int b) { return a - b; };
    std::printf("%d %d\n", H().ap(z, std::integer_sequence<int>()), H().ap(t, std::integer_sequence<int, 7, 2>()));
    const d::L l{{42}};
    std::printf("%d\n", d::plot(l).x);
    int c = 0, sum = 0;
    __atomic_mine(&c);
    std::shared_ptr<int> p = std::make_shared<int>(5), q = p;
    std::printf("%d %d %ld\n", c, adds, p.use_count());
    std::size_t i = 5;
    int w = 2;
    for (std::size_t j = i > std::size_t(w) ? i - w : 0; j < i; ++j) sum += (int)j;
    std::printf("%d\n", sum);
    auto y = twice({1.5L, -2});
    std::printf("%Lg %Lg\n", y.real(), y.imag());
}
