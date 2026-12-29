// flags: -std=c++20
// things libc++'s headers do that libstdc++'s do not
#include <stdio.h>
#include <stddef.h>
#include <type_traits>
#include <utility>
#include <memory>
// explicit(condition) in a template
template <class T> struct A { T t; template <class U> explicit(!__is_convertible(U, T)) A(U u) : t((T)u) {} };
template <class T> struct __attribute__((aligned(alignof(T)))) Al { char c; };
// explicit instantiation of constructors and of the destructor, before the class is used
template <class C> struct S { C c; S(C x) : c(x) {} S(const S &o) : c(o.c + 1) {} S(const S &o, int k) : c(o.c + k) {} ~S() {} int g() { return c; } };
extern template S<int>::S(S<int> const &);
template S<int>::S(S<int> const &);
template S<int>::S(S<int> const &, int);
template S<int>::~S();
// empty members share the address of others, which clearing or assigning them must not change
struct E {}; struct Z {}; struct E2 { E2 &operator=(const E2 &) = default; };
struct N { [[no_unique_address]] int *p; [[no_unique_address]] E e; [[no_unique_address]] Z z; [[no_unique_address]] E2 e2; N(int *q) : p(q), e(), z(), e2() {} void r() { e = E(); z = Z{}; E2 x; e2 = x; e2 = E2(); } };
E mk() { return E(); }
struct B { [[no_unique_address]] unsigned char c = 77; [[no_unique_address]] E e = mk(); };
struct C : E { int k; C(int k) : k(k) { *(E *)this = E(); static_cast<E &>(*this) = mk(); } };
// packs written out, followed by deduced ones
template <size_t... I> using is = std::integer_sequence<size_t, I...>;
struct M {
    template <class F, class... V, size_t... I> static constexpr auto m(is<I...>) { return (sizeof...(V) + ... + I); }
    template <class F, class... V, size_t... I, size_t... J, class... L> static constexpr auto m(is<I...>, is<J...>, L... l) { return (0 + ... + m<F, V...>(is<I..., J>{}, l...)); }
    template <class F, class... V> static constexpr auto q() { return m<F, V...>(is<>{}, std::make_index_sequence<sizeof(V)>{}...); }
};
// the address of functions whose return type is deduced
template <int... I> struct D { template <class F> static constexpr decltype(auto) d(F f) { return f(I...); } };
template <class F, int... I> constexpr auto mk1() { return D<I...>::template d<F>; }
template <class F, int... I> constexpr auto mk2() { return &D<I...>::template d<F>; }
template <class F> decltype(auto) plain(F f) { return f(1); }
template <class T> T *ad(T &x) { return &x; } template <class T> T *ad(const T &&) = delete;
// bodies outside of the class, for members that differ only in a condition
template <class T> struct O {
    template <class I, std::enable_if_t<sizeof(I) == 4, int> = 0> int f(I);
    template <class I, std::enable_if_t<sizeof(I) == 8, int> = 0> int f(I);
    template <class I> std::enable_if_t<sizeof(I) == 4, int> g(I);
    template <class I> std::enable_if_t<sizeof(I) == 8, int> g(I);
    void h(std::unique_ptr<FILE, int (*)(FILE *)> p) { p.release(); std::unique_ptr<FILE, int (*)(FILE *)> q(stdout, fclose); q.release(); }
};
template <class T> template <class I, std::enable_if_t<sizeof(I) == 8, int>> int O<T>::f(I) { return 8; }
template <class T> template <class I, std::enable_if_t<sizeof(I) == 4, int>> int O<T>::f(I) { return 4; }
template <class T> template <class I> std::enable_if_t<sizeof(I) == 8, int> O<T>::g(I) { return 80; }
template <class T> template <class I> std::enable_if_t<sizeof(I) == 4, int> O<T>::g(I) { return 40; }
// _Pragma with a macro inside
#define STR(x) STR2(x)
#define STR2(x) #x
_Pragma(STR(GCC diagnostic ignored "-Wunused"))
#if defined __has_include_next && defined __has_builtin
#if __has_builtin(__type_pack_element)
template <size_t N, class... T> using el = __type_pack_element<N, T...>;
static_assert(std::is_same<el<1, int, char, long>, char>::value, "");
#endif
#endif
int main() {
    printf("%d%d %d\n", std::is_convertible<int, A<long>>::value, std::is_convertible<void *, A<long>>::value, (int)alignof(Al<double>));
    { S<int> a(1), b(a), c(b, 5); printf("%d %d %d\n", a.g(), b.g(), c.g()); }
    { int i; N a(&i); printf("%d", a.p == &i); a.r(); printf("%d", a.p == &i); N b = a; printf("%d", b.p == &i); B d; printf(" %d", d.c); d.e = mk(); printf(" %d", d.c); C k(5); printf(" %d\n", k.k); }
    { O<char> o; o.h({nullptr, fclose}); printf("%d %d %d %d\n", o.f(1), o.f(1LL), o.g(1), o.g(1LL)); }
    printf("%d\n", (int)M::q<int, short, int>());
    auto l = [](int x) { return x + 41; }; auto p = mk1<decltype(l), 1>(); auto q = mk2<decltype(l), 2>(); int (*r)(decltype(l)) = plain; auto s = plain<decltype(l)>; auto &t = plain<decltype(l)>;
    printf("%d %d %d %d %d %d\n", p(l), q(l), r(l), s(l), t(l), ad(plain<decltype(l)>)(l));
}
