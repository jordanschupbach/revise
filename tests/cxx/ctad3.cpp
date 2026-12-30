/* flags: -std=c++20 */
/* Deduction of class template arguments: copies and derived classes, guides of
   member templates, types of the class in its constructors, aggregates, aliases. */
#include <cstdio>
#include <initializer_list>
#include <type_traits>
#define SAME(e, ...) static_assert(std::is_same_v<decltype(e), __VA_ARGS__>)

template <class T> struct A { T i; A() {} A(int, T) {} };
struct D : A<int> {} d;
A a1(d);
SAME(a1, A<int>);

template <class T> struct W { W(T) {} W(const W &) {} };
template <class T> W(W<T>) -> W<W<T>>;
W w1(42);
W w2 = w1;
SAME(w2, W<W<int>>);
std::initializer_list il{1, 2, 3};
SAME(il, std::initializer_list<int>);

template <class T> struct In { struct B { struct C {}; }; enum class E : char { X, Y }; In(T, typename B::C, E = E::Y) {} };
In in1(0, {});
SAME(in1, In<int>);
template <class T> struct Def { template <class U> static constexpr bool ok = U(); template <class U, bool V = ok<U>> Def(T, U) { v = V; } bool v; };
Def def1('c', 1);
SAME(def1, Def<char>);
template <class T> struct Out { template <class U> struct B { template <class V> B(V) {} }; B(T) -> B<T *>; };
Out<int>::B ob(0);
SAME(ob, Out<int>::B<int *>);
SAME((new A{1, 1L}), A<long> *);

struct Inner { int i = 0; };
template <class T = void> struct Agg { Inner s{}; };
Agg g1{.s = {.i = 1}};
SAME(g1, Agg<void>);
template <class T, int N> struct Arr { T a[N]; };
Arr r1 = {"foo"};
SAME(r1, Arr<char, 4>);
template <class T> struct Two { T a[2][2]; };
Two t1{1, 2, 3, 4}, t2{{{1, 2}, {3, 4}}};
SAME(t1, Two<int>);
SAME(t2, Two<int>);

template <class T, class U> struct P { U u; };
template <class T> using PI = P<int, T>;
PI p1{2.5};
SAME(p1, P<int, double>);
template <class T, bool B = false> struct F { F(T) {} };
template <class T> F(T) -> F<T>;
template <class T> using FT = F<T, true>;
FT f1{0};
SAME(f1, F<int, true>);
template <class T, int N> struct V { V(...) {} };
template <class T, class... U> V(T, U...) -> V<T, sizeof...(U)>;
template <class T, int N = 0> using V0 = V<T, N>;
V0 v1(0, 0, 0);
SAME(v1, V<int, 2>);
template <class T> struct Q { template <class U> Q(U) {} };
template <class U> Q(U) -> Q<U *>;
template <class T> requires(sizeof(T) > 1) using QA = Q<T>;
QA q1(1);
SAME(q1, Q<int *>);

int main() { std::printf("%d %d %s %d %.1f\n", def1.v, g1.s.i, r1.a, t2.a[1][0], p1.u); }
