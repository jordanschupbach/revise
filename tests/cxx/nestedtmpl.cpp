// flags: -std=c++20
/* Members of class templates that are defined outside of them, several levels deep. */
#include <cstdio>
#include <utility>
namespace later {
template <class R> struct G { int h; explicit G(int h) noexcept : h(h) {} G(const G &) = delete; G(G &&o) noexcept : h(std::exchange(o.h, 0)) {} ~G() { printf("~%d ", h); } };
template <class R> struct Pe { template <class T> struct Aw; auto f(G<R> &&r) noexcept { return Aw{std::move(r)}; } };
template <class R> template <class T> struct Pe<R>::Aw { T g; Aw(T x) noexcept : g(std::move(x)) {} int h() const { return g.h; } };
void run() { Pe<int> p; G<int> a(3); auto x = p.f(std::move(a)); printf("%d\n", x.h()); }
}
template<class T> struct A { template<class U> struct B { ~B(); int f(); template<class V> int g(V); struct C { int h(); }; static int s; B(); };
  template<class U> struct B<U *> { ~B(); int f(); static int s; }; };
template<class T> template<class U> int A<T>::B<U>::f() { return sizeof(T) * 10 + sizeof(U); }
template<class T> template<class U> A<T>::B<U>::B() { puts("B"); }
template<class T> template<class U> A<T>::B<U>::~B() { puts("~B"); }
template<class T> template<class U> A<T>::B<U *>::~B() { puts("~B*"); }
template<class T> template<class U> int A<T>::B<U *>::f() { return sizeof(T) * 100 + sizeof(U); }
template<class T> template<class U> int A<T>::B<U *>::s = sizeof(U) + 3;
template<class T> template<class U> int A<T>::B<U>::s = sizeof(U) + 7;
template<class T> template<class U> template<class V> int A<T>::B<U>::g(V) { return sizeof(T) * 100 + sizeof(U) * 10 + sizeof(V); }
template<class T> template<class U> int A<T>::B<U>::C::h() { return sizeof(T) - sizeof(U); }
template<long double L> long double q() { return L * 2; } template<float F> float r() { return F + 1; }
int main() { later::run(); { A<int>::B<char> b; A<int>::B<char *> c; A<long>::B<short>::C d; printf("%d %d %d %d %d %d\n", b.f(), c.f(), b.g(1.0), d.h(), b.s, c.s); } printf("%Lg %Lg %g\n", q<1.5L>(), q<3.0L>(), r<2.5f>()); }
