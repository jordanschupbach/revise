/* flags: -std=c++23 */
/* C++23: deduction through inherited constructors, and moving from what is returned */
#include <cstdio>
#include <memory>
#include <type_traits>
#include <tuple>
template <class T, class U> constexpr bool same = std::is_same_v<T, U>;
template <class T = int> struct X {}; X x1;
template <class T = int> struct Z : X<T> { using X<T>::X; int k; }; Z z1; Z z2{};
template <class T> struct B { B(T) { puts("B"); } }; B(bool) -> B<char>;
template <class T> struct C : B<T> { using B<T>::B; };
template <class T> struct D : B<T> { using B<T>::B; D(T) : B<T>(T()) { puts("D"); } };
template <class T, class U, class V> struct F { F(T, U, V) {} };
template <class T, class U> struct G : F<U, T, int> { using F<U, T, int>::F; };
struct M { int v; M(int v) : v(v) {} M(M &&o) : v(o.v) { o.v = -1; } M(const M &) = delete; };
M a(M &&m) { return m; }
M b(M m) { return m; }
std::unique_ptr<int> c(std::unique_ptr<int> &&p) { return p; }
int &&d(int &&x) { return x; }
decltype(auto) e(int x) { return (x); }
decltype(auto) f(int x) { return x; }
decltype(auto) h(M &&m) { return m; }
static_assert(same<decltype(e(1)), int &&> && same<decltype(f(1)), int> && same<decltype(h(M(1))), M &&>);
static_assert(same<decltype(C(42)), C<int>> && same<decltype(C(true)), C<char>> && same<decltype(G(true, 'a', 1)), G<char, bool>>);
/* temporaries of a structured binding live until all names are bound */
struct T { const char *n; T(const char *n) : n(n) { printf("+%s ", n); } ~T() { printf("-%s ", n); } };
struct P { P() { printf("+P "); } P(const P &) = delete; ~P() { printf("-P "); } template <std::size_t I> int get() const { T t("get"); return I; } };
template <> struct std::tuple_size<P> { static const int value = 2; };
template <std::size_t I> struct std::tuple_element<I, P> { using type = int; };
P mk(const T &) { return P(); }
/* other corners */
namespace N { inline namespace I { namespace In { int one = 1; } } namespace In { int two = 2; } } int both = N::I::In::two;
struct L { using In = L; long long l; signed char c = -1; }; struct L1 : L { char d; }; static_assert(sizeof(L1) == 16);
template <class T> struct R { static int x; }; template <class T> int R<T>::x = [] { int i = 41; return i + 1; }();
struct V { int v = 4; }; template <V v> constexpr int val = v.v;
struct Key { virtual int k(); virtual ~Key() {} }; int Key::k() { return 9; }
/* what libc++ does */
#ifdef __clang__
#define RCC_CX __builtin_complex
#elif defined __has_builtin && __has_builtin(__builtin_complex)
#define RCC_CX __builtin_complex
#else
#define RCC_CX(r, i) ((r) + (i) * 1.0i)
#endif
class Prv { Prv(const Prv &); public: Prv() {} }; template <class T> struct Cc : std::integral_constant<bool, __is_constructible(T, const T &)> {}; static_assert(!Cc<Prv>::value && Cc<L>::value);
template <class A, class B> struct Impl { A a; B b; Impl(A a, B b) : a(a), b(b) {} }; template <class A> using Al = Impl<A, int>; struct Us : Al<long> { using Al<long>::Al; };
int main() {
    Us us(5, 6); double re = 3, im = 4; _Complex double z = RCC_CX(re, im); printf("%ld %d %g %g\n", us.a, us.b, __real__ z, __imag__ z);
    M m(3); M n = a(static_cast<M &&>(m)); D dd(4);
    printf("%d %d %d %d %d\n", m.v, n.v, b(M(5)).v, *c(std::make_unique<int>(7)), z2.k);
    { auto [x, y] = mk(T("a")); printf("%d%d ", x, y); }
    { const auto &[x, y] = mk(T("b")); printf("%d%d\n", x, y); }
    L l; decltype(l)::In k; using A = decltype(l); A q; Key key;
    printf("%d %d %d %d %d %d\n", both, R<int>::x, val<{}> + val<{5}>, k.c, q.c, key.k());
}
