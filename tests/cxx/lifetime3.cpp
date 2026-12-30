/* flags: -std=c++17 */
#include <cstdio>
#include <initializer_list>
/* how long temporary objects live, and which constructor a list or a binding calls */
struct L { int n; int a[2]; L(int n) : n(n) {} ~L() { std::printf("~%d ", n); } int *p() { return a; } };
struct A { int x; const int &r; };
struct H { int *p; ~H() { std::printf("~H "); } };
template <class T> using id = T;
struct Q { Q() = default; Q(const Q &) = default; Q(std::initializer_list<Q>) { std::printf("list "); } };

/* explicit copies, inherited constructors */
struct X { int n; X() : n(1) {} explicit X(const X &x) : n(x.n + 10) {} template <class T> X(const T &x) : n(x.n + 100) {} };
struct M { static int moves; M() {} M(M &&) { moves++; } M(const M &) = delete; }; int M::moves;
struct B { M m; int k; B(M v, int k) : m(static_cast<M &&>(v)), k(k) {} };
struct D : B { using B::B; };

/* lists of lists that are static */
typedef std::initializer_list<int> I1;
typedef std::initializer_list<I1> I2;
static I2 fixed = {{42, 2, 9}, {5, 1}, {}};
constexpr I2 known = {{1, 2}, {3}};
static int five = 5;
static I2 later = {{five, 2}, {five + 1}};
static void show(const char *name, const I2 &l) { std::printf("%s:", name); for (auto &a : l) { std::printf(" %d", (int)a.size()); for (int i : a) std::printf(",%d", i); } std::puts(""); }

/* an alias whose argument is a template parameter */
template <template <class> class T> using Bool = T<bool>;
template <class T> struct Foo { template <template <class> class U> int method(Bool<U> *b); };
template <class T> template <template <class> class U> int Foo<T>::method(Bool<U> *b) { return 1; }

int main() {
    int q = L(1).n + L(2).n; std::puts("sum");
    int r = q ? L(3).n : L(4).n; std::puts("condition");
    A a = {L(5).n, five}; std::puts("value member");
    {
        A b = {1, L(6).n}; std::puts("reference member");
        A c = {1, q ? L(7).n : L(8).n}; std::puts("condition in a member");
        const int &x = q ? L(9).n : L(10).n; std::puts("condition");
        L &&y = id<L[3]>{11, 12, 13}[r - 2]; std::printf("array %d\n", y.n);
        const int &z = *H{&five}.p; std::printf("pointer %d\n", z);
    }
    std::puts("");
    Q list = Q{Q()}, copy = Q(Q()); std::puts("");
    X xs[2];
    auto [e, f] = xs; auto [g, h](xs); auto [i, j]{xs};
    std::printf("%d %d %d\n", e.n, g.n, j.n);
    M m; D d(static_cast<M &&>(m), 4); std::printf("%d moves, %d\n", M::moves, d.k);
    show("fixed", fixed); show("known", known); show("later", later);
    I2 local = {{8, 9}, {10}}; show("local", local);
    Foo<char> foo; (void)foo; (void)a; (void)list; (void)copy;
}
