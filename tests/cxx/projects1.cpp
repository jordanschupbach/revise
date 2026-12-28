/* Things that fmt, json, pugixml and doctest rely on: values, clean-ups, exceptions */
#include <stdexcept>
#include <stdio.h>
#include <string.h>
#include <string>
#include <utility>

namespace s1 {
struct D { unsigned char t; void *p; D(int e) : t(e), p(0) {} D() : t(0), p(0) {} };
struct B {}; struct J : B { D m = {}; J(int v) : m(v) { } J(J &&o) noexcept : m(std::move(o.m)) { puts("move"); } ~J() { printf("~%d\n", (int)m.t); }
 J &operator=(J o) { using std::swap; swap(m.t, o.m.t); swap(m.p, o.m.p); B::operator=(std::move(o)); return *this; } };
void f(J &r, int v) { r = J(v); } void g(J &r, int v) { r = v; }
int test() { J r(1); f(r, 2); printf("%d\n", r.m.t); g(r, 3); printf("%d\n", r.m.t);  return 0; }
}

namespace n1 {
int reg(const char *s) { puts(s); return 0; } static int consume(const int *, int) { return 0; }
static const int a = reg("a"); static int b = reg("b"); namespace { const int c = reg("c"); } const int d = reg("d"); static const int e __attribute__((unused)) = consume(&e, reg("e")); static const int f = consume(&f, 0); namespace { const int g = consume(&g, reg("g")); struct S { S() { puts("S"); } } s; static const S s2; }
int test() { puts("main");  return 0; }
}

namespace z2 {
struct os { int i; os &operator<<(const void *) { i = 1; return *this; } }; struct ss : os {}; os &operator<<(os &o, const char *) { o.i = 0; return o; }
int test() { ss s; s << "abc"; return s.i; }
}

namespace p1 {
template <class A> constexpr bool sv = true; template <bool> struct Eq { static int f() { return 1; } }; template <> struct Eq<true> { static int f() { return 2; } };
int test() { const bool s = (0 || sv<int>) && 1; return Eq<s>::f(); }
}

namespace o1 {
template <class A, class B> constexpr bool same_v = false; template <class A> constexpr bool same_v<A, A> = true; enum byte : unsigned char {}; template <class T> struct isi { enum { v = 0 }; }; template <> struct isi<int> { enum { v = 1 }; }; template <class A, class B> struct mc { enum { v = 1 }; };
template <bool> struct Eq { static int f() { return 1; } }; template <> struct Eq<true> { static int f() { return 2; } };
template <class T> int eq() { const bool s = ((isi<T>::v || __is_pointer(T) || same_v<T, byte>) && mc<T, T>::v); return Eq<s>::f(); }
struct J { int a; }; int test() { return eq<int>() * 9 + eq<J>() * 3 + eq<byte>(); }
}

namespace u1 {
template <class T, class = void> struct Ad; template <template <class T, class = void> class S> struct J { template <class U> auto g(U u) -> decltype(S<U>::f(u)) { return S<U>::f(u); } }; using CJ = J<Ad>; template <class T, class> struct Ad { static int f(T t) { return t; } }; template <class T> struct Ad2; int test() { return CJ().g(5) - 5; }
}

namespace u2 {
template <class T, class> struct Ad; template <template <class T, class = void> class S> struct J { template <class U> int g(U u) { return S<U>::f(u); } }; using CJ = J<Ad>; template <class T, class> struct Ad { static int f(T t) { return t; } }; int test() { return CJ().g(5) - 5; }
}

namespace e1 {
constexpr int f(int x) { return x; } template <int N> struct K { enum { v = N }; };
int test() { /* const variables with constexpr initializers are constants */ const int s = f(3); int a[s]; static_assert(s == 3, ""); int r = [] { return s; }(); switch (3) { case s: r++; } return K<s>::v * 100 + sizeof a / 4 * 10 + r; }
}

namespace e2 {
struct A { int v; A(int x) : v(x) {} ~A() { printf("~%d ", v); v = 0; } explicit operator bool() { return v; } };
int test() { /* goto into the else branch keeps the variable of the condition */ if (A a = A(1)) { A b(2); try { throw 1; } catch (int) { A c(3); goto l; } } else l: printf("{%d}\n", a.v);
 if (A a = A(1)) { A b(2); goto m; } else m: printf("{%d}\n", a.v); if (A a = A(1)) goto n; else { n: printf("n{%d}\n", a.v); }
 { A x(5); { A y(6); goto o; } o: printf("o\n"); } return 0; }
}

namespace e3 {
struct J { int m; J(int v) : m(v) {} J(J &&o) : m(o.m) {} ~J() { printf("~%d ", m); } void operator+=(J o) { o.m = 55; } J &operator=(J o) { std::swap(m, o.m); return *this; } }; void f(J &r) { r += J(2); r = J(3); }
int test() { /* a parameter of an assignment operator is destroyed, not a copy of it */ J r(1); f(r); return r.m; }
}

namespace e4 {
struct J { int v; J() : v(0) {} template <class T> J(T &&x) noexcept(noexcept(T(x))) : v(x) {} J(const J &o) noexcept : v(o.v) {} J &operator=(J o) { v = o.v; return *this; } }; bool g(int x) { if (x) throw std::out_of_range("range"); return true; }
int test() { /* the arguments of a noexcept function may throw */ J a; try { a = g(1); } catch (std::out_of_range &e) { puts(e.what()); } a = g(0); return a.v; }
}

namespace e5 {
int test() { const char *p = "a-b-c"; return strstr(p, "b") - p + (strpbrk(p, "-") - p) * 10 + (strrchr(p, '-') - p) * 100; }
}

namespace e6 {
struct P { std::string s; P() {} P(std::string x) : s(std::move(x)) {} }; struct Ag { int a; }; struct Q { int k; Q(const Ag &a, std::string s) : k(a.a + s.size()) {} };
int test() { P p{{"abc"}}; Q q{{4}, {"xy"}}; return p.s.size() * 10 + q.k; }
}

namespace e7 {
template <class T> int f(T) { return 1; } struct S { static int g(long) { return 2; } }; template <class T, class = decltype(&T::g)> int h(int) { return 3; } template <class> int h(...) { return 4; }
int test() { using P = decltype(&S::g); P p = &S::g; return p(1) * 100 + h<S>(0) * 10 + h<int>(0); }
}

int main() {
    printf("s1 %d\n", s1::test());
    printf("n1 %d\n", n1::test());
    printf("z2 %d\n", z2::test());
    printf("p1 %d\n", p1::test());
    printf("o1 %d\n", o1::test());
    printf("u1 %d\n", u1::test());
    printf("u2 %d\n", u2::test());
    printf("e1 %d\n", e1::test());
    printf("e2 %d\n", e2::test());
    printf("e3 %d\n", e3::test());
    printf("e4 %d\n", e4::test());
    printf("e5 %d\n", e5::test());
    printf("e6 %d\n", e6::test());
    printf("e7 %d\n", e7::test());
}
