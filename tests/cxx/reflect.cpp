/* flags: -std=c++26 -freflection */
#include <cstdio>
/* the operator ^^ and splices, without the library */
using info = decltype(^^int);
struct S { int a; int f() { return 7; } static int s; template <class T> T g(T t) { return t; } };
struct D : S { int b; enum E { e1 = 4 }; };
int S::s = 11;
int v = 3;
namespace N { int w = 4; template <int I> int g() { return I; } template <class T> struct Q { T t; }; int f(int) { return 1; } }
namespace M = N;
template <class T> using Al = T *;
template <class T> constexpr int size = sizeof(T);

template <info R> int spl() { return [: R :]; }
template <class T> typename [: ^^T :] id(T t) { return t; }
template <class T> constexpr info of = ^^T;
template <info... R> int sum() { return (0 + ... + [: R :]); }
template <info R> struct Holder { typename [: R :] x; };

static_assert((^^int == ^^int) && (^^int != ^^long));
static_assert((^^N == ^^N) && (^^N != ^^::));
static_assert((of<int> == ^^int) && (of<S> == ^^S));
static_assert(^^Al<int> != ^^int *);
static_assert(info{} == info());
static_assert(__is_same(typename [: ^^Al<int> :], int *));
static_assert(__is_same([: ^^D :]::E, D::E));
static_assert(!__is_same(Holder<^^int>, Holder<^^long>));

consteval info member(int i) { return i ? ^^D::b : ^^S::a; }
consteval info pick(bool b) { return b ? ^^int : ^^double; }

struct Base2 { int z = 9; };
struct Der : [: ^^Base2 :] { [: ^^Base2 :] m; };

int main() {
    D d{};
    d.a = 5;
    d.b = 6;
    typename [: ^^int :] i = 1;
    std::printf("%d %d %d %d %d\n", i, [: ^^v :], d.[: ^^S::a :], [: ^^N::w :], d.[: ^^S::f :]());
    std::printf("%d %d %d\n", spl<^^v>(), id(8), [: ^^N :]::w);
    std::printf("%d %d\n", template [: ^^N::g :]<9>(), typename [: ^^N::Q :]<int>{10}.t);
    int S::*p = &[: ^^S::a :];
    int (S::*q)() = &[: ^^S::f :];
    std::printf("%d %d %d\n", d.*p, (d.*q)(), *&[: ^^S::s :]);
    std::printf("%d %d\n", d.[: member(0) :], d.[: member(1) :]);
    std::printf("%d %d\n", d.template [: ^^S::g :]<char>(65), template [: ^^size :]<short>);
    std::printf("%d %d %d\n", sum<^^v, ^^N::w>(), [: ^^D::e1 :], (int)[: ^^D :]::e1);
    std::printf("%d %d\n", (int)sizeof(typename [: pick(true) :]) == sizeof(int), (int)sizeof(typename [: pick(false) :]) == sizeof(double));
    std::printf("%d %d %d\n", Der{}.z, Der{}.m.z, [: ^^M :]::f(0));
    [: ^^v :] = 20;
    v++;
    std::printf("%d\n", v);
    Holder<^^short> h{12};
    std::printf("%d %d\n", h.x, (int)sizeof h);
    constexpr int local = 3;
    constexpr info r = ^^local;
    std::printf("%d\n", [: r :]);
}
