/* Things that fmt, json, pugixml and doctest rely on: overloads, deduction, access */
#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdio.h>
#include <type_traits>
#include <variant>

namespace h1 {
namespace { template <class C> struct np : std::numpunct<C> { protected: C do_decimal_point() const override { return '?'; } }; }
int test() { auto l = std::locale(std::locale(), new np<char>()); return std::use_facet<std::numpunct<char>>(l).decimal_point() - '?'; }
}

namespace h2 {
struct th { th() {} th(th &&) { throw 3; } th(const th &) = default; };
int test() { std::variant<std::monostate, th> v; try { th t; v.emplace<1>(std::move(t)); } catch (int) {} return !v.valueless_by_exception(); }
}

namespace h3 {
template <class F> struct A; struct DD { template <class F> operator A<F>() const { return A<F>(5); } }; template <class R, class... X> struct A<R(X...)> { int k; A() : k(1) {} explicit A(int n) : k(n) {} template <class G, int (*)[sizeof(typename G::nope)] = nullptr> A(G) {} }; DD dd() { return DD(); }
struct T { A<int(long)> a; T() : a(dd()) {} }; int test() { T t; return t.a.k - 5; }
}

namespace h4 {
struct B { protected: ~B() {} }; struct C : B {};
static_assert(!std::is_destructible<B>::value && std::is_destructible<C>::value, ""); int test() { return 0; }
}

namespace h5 {
struct M { M() {} template <class T> M &operator<<(const T &) { return *this; } }; struct AH { AH(int, const char *) {} void operator=(const M &) const {} }; struct AR { bool b; explicit operator bool() const { return b; } const char *msg() const { return ""; } };
struct Eq { template <class A, class B> static AR C(const char *, const char *, const A &a, const B &b) { return AR{a == b}; } };
struct TB { virtual void Body() = 0; virtual ~TB() {} }; struct X : TB { void Body() override; int q = 3; };
void X::Body() { int c = 0; auto f = [&]() { int value = 41; while (c < 2) { if (value != 42) { c++; switch (0) case 0: default: if (const AR ar = (Eq::C("v", "42", value, 42))) ; else AH(1, ar.msg()) = M(); break; } } }; f(); auto g = [&]() { return q + [&] { return q; }(); }; q = c + g(); }
int test() { X x; x.Body(); return x.q - 7; }
}

namespace h6 {
template <bool B, class... T> struct St { int k = 2; }; template <class... T> struct Vb : St<false, T...> {}; template <class... T> struct V : private Vb<T...> { using Q = Vb<T...>; int g(); };
template <unsigned long N, bool B, class... T, class... A> int em(St<B, T...> &s, A &&...a) { return s.k + N + sizeof...(a); } template <class... T> int V<T...>::g() { return em<1>(*this, 3, 4); }
int test() { V<int, char> v; return v.g() - 5; }
}

namespace i1 {
int test() { std::tm t = {}; std::ostringstream os; os << std::put_time(&t, "%H"); return os.str() != "00"; }
}

namespace i2 {
template <class F> struct ptr_ {}; template <class T, class... A> const void *p(T (*f)(A...)) { return (const void *)f; } void fn(int, double) {}
int test() { return !p(fn); }
}

namespace i3 {
template <class T> struct A { A() {} A(const A &) {} A(A &&) {} template <class F> explicit A(const A<F> &) {} int k = 1; }; struct D { template <class F> operator A<F>() const { return A<F>(); } };
template <class T> struct A2 { A2() {} int k = 1; }; struct D2 { template <class F> operator A2<F>() const { return A2<F>(); } };
int test() { D2 d2; A2<int> a2(d2); D d; A<int> a(d); return a.k + a2.k - 2; }
}

namespace k1 {
template <class T> const void *bc(const T &f) { return *(const void *const *)&f; } template <class T> const void *ptr(T p) { return bc(p); } void fn(int, double) {}
int test() { return ptr(fn) != (const void *)fn; }
}

namespace k2 {
template <bool B, class T = void> struct en {}; template <class T> struct en<true, T> { typedef T type; };
template <class To, class From, typename en<sizeof(To) == sizeof(From), int>::type = 0> To bc(const From &f) { return *(const To *)&f; } template <class To, class From, typename en<(sizeof(To) > sizeof(From)), int>::type = 0> To bc(const From &f) { return 0; }
template <class T> const void *ptr(T p) { return bc<const void *>(p); } struct S {}; void fn(int, double, S) {}
int test() { int x; return ptr(fn) != (const void *)fn || ptr(&x) != &x; }
}

namespace k3 {
template <class T> int k(const T &) { return sizeof(T); } template <class To, class F> int m(const F &) { return sizeof(F); } struct S {}; void fn(int, double, S) {} void go(int); void go(long); template <class T> void tf(T) {}
int test() { return k(&fn) - 8 + m<int>(&fn) - 8 + m<int>(&tf<int>) - 8; }
}

namespace k4 {
namespace a { template <class T, class = decltype(sizeof(T) == 8)> int m(const T &) { return sizeof(T); } template <class To, class F> int m(const F &f) { return sizeof(F); }  } struct S {}; void fn(int, double, S) {}
int test() { return a::m<const void *>(&fn) - 8; }
}

namespace k5 {
void fn(int, double) {} template <class F> const void *g(F f) { return (const void *)f; } int test() { const void *p = g<const void*>((const void *)&fn), *q = g(fn), *r = g(&fn); return p != q || q != r; }
}

int main() {
    printf("h1 %d\n", h1::test());
    printf("h2 %d\n", h2::test());
    printf("h3 %d\n", h3::test());
    printf("h4 %d\n", h4::test());
    printf("h5 %d\n", h5::test());
    printf("h6 %d\n", h6::test());
    printf("i1 %d\n", i1::test());
    printf("i2 %d\n", i2::test());
    printf("i3 %d\n", i3::test());
    printf("k1 %d\n", k1::test());
    printf("k2 %d\n", k2::test());
    printf("k3 %d\n", k3::test());
    printf("k4 %d\n", k4::test());
    printf("k5 %d\n", k5::test());
}
