// small things that were wrong once
#include <type_traits>
#include <vector>
#include <stdio.h>
int three() { return 3; }
__typeof(three) *pthree = three;                       // the type of a function, not of its set of overloads
#if defined __linux__
static int maybe() __attribute__((weakref("not_defined_anywhere")));
int have() { return maybe != nullptr; }
#else
int have() { return 0; }
#endif
struct Outer { struct In; template <class T> struct TIn; int k = 4; };
struct Outer::In { int v = 5; static int s(); };       // member classes that are defined outside
template <class T> struct Outer::TIn { T v = 6; T twice(); };
int Outer::In::s() { return In().v + 1; }
template <class T> T Outer::TIn<T>::twice() { return 2 * v; }
namespace names { struct value { static int get() { return 7; } }; }
int before(int value) { using namespace names; return value + value::get(); } // only classes count before ::
struct Shape { virtual auto area() const -> int { return 1; } virtual ~Shape() {} };
struct Square : Shape { int a; Square(int a) : a(a) {} auto area() const -> int override { return a * a; } };
template <class T> struct Num { T t; Num(T t) : t(t) {} };
template <> Num<int>::Num(int k) : t(k + 100) {}       // a specialized constructor
auto adder(int n) { int m = n * 2; return [n, m](int k) { return n + m + k; }; }
auto nested(int n) { return [=] { return [=] { return n + 1; }; }; }
struct Priv { private: int x; Priv(int); public: Priv() {} };
struct Fin final { virtual void f() {} };
template <class T> struct Stat { static int s, u; static int f() { return s; } }; template <class T> int Stat<T>::s = 1; template <class T> int Stat<T>::u;
template <> int Stat<int>::s; template <> int Stat<int>::s = 3; template <> int Stat<char>::s = 5; // the first is only a declaration
template <int N> struct Fact { enum { v = N * Fact<N - 1>::v }; };
template <> struct Fact<0> { enum { v = 1 }; };
int *many(int n) { return new int[] {n, n + 1, n + 2}; }
struct Zero { int a[4]; const char *p; } zero;
int main() {
    printf("%d %d\n", pthree(), have());
    printf("%d %d %d %d\n", Outer().k, Outer::In().v, Outer::In::s(), Outer::TIn<int>().twice());
    printf("%d\n", before(1));
    Square q(5); const Shape &s = q;
    printf("%d %d %d\n", s.area(), Num<int>(1).t, (int)Num<char>(1).t);
    printf("%d %d\n", adder(1)(10), nested(8)()());
    printf("%d%d%d%d\n", std::is_constructible<Priv, int>::value, std::is_default_constructible<Priv>::value, std::is_final<Fin>::value, std::is_final<Shape>::value);
    printf("%d %d %d %d\n", Stat<int>::f(), Stat<char>::f(), Stat<long>::f(), Stat<int>::u);
    int *p = many(4); printf("%d %d %d %d\n", (int)Fact<5>::v, p[0], p[2], zero.a[3] + (zero.p == 0)); delete[] p;
}
