/* flags: -std=c++20 */
/* Template parameters whose type follows from a value, packs in deduction, and
   declarations that begin with auto or an attribute. */
#include <cstdio>
#include <new>
#include <tuple>

/* the type of a value parameter is deduced from the argument */
template <long N> struct A {};
template <class T> struct C;
template <class T, T N> struct C<A<N>> { using type = T; static constexpr T n = N; };
template <class T, T N> long bound(T, int (&)[N]) { return (long)N; }
template <auto> struct X;
template <class R, class... P, R (*F)(P...)> struct X<F> { static R call(P... p) { return F(p...); } };
static int add(int a, int b) { return a + b; }
struct M { int x; double y; int f(int i) { return i + x; } int g(int i) { return i * x; } };
template <auto...> struct All;
template <class T, class... U, U T::*... P> struct All<P...> { static double sum(const T &t) { return (0.0 + ... + (t.*P)); } };
template <auto...> struct Fns;
template <class... P, int (M::*...F)(P)> struct Fns<F...> { static int sum(M m) { return (0 + ... + (m.*F)(2)); } };

/* the more special pattern of auto */
template <auto V> struct Kind { static constexpr int n = 0; };
template <auto *P> struct Kind<P> { static constexpr int n = 1; };
template <auto **P> struct Kind<P> { static constexpr int n = 2; };
static int gi = 7;
static int *gp = &gi;

/* references as arguments and defaults */
template <const auto &V> struct Name;
template <int N, const char (&S)[N]> struct Name<S> { static constexpr int len = N; };
inline constexpr char sample[] = "Sample";
template <class T, int &R = gi> int byref(T t) { return R + t; }

/* packs */
template <class... F> struct Over : F... { Over(F... f) : F(f)... {} using F::operator()...; };
struct Pack { template <class... T> static int count(T... t) { return sizeof...(t); } };
static auto inner = [](auto... v) { auto f = [](auto, auto... v) { return sizeof...(v); }; return f(v...); };
template <class... T> struct alignas(T...) Widest { char c; };

static int arr[3] = {1, 2, 3};
struct P { int a, b; };
struct Zero { constexpr operator int() const { return 0; } };
struct alignas(2 * __STDCPP_DEFAULT_NEW_ALIGNMENT__) Big { int i; };
alignas(Big) static char buf[sizeof(Big)];

int main() {
    int a4[4] = {};
    printf("%ld %ld\n", C<A<2>>::n, bound(1, a4));
    printf("%d %.1f %d\n", X<&add>::call(1, 2), All<&M::x, &M::y>::sum(M{1, 2.5}), Fns<&M::f, &M::g>::sum(M{3, 0}));
    printf("%d %d %d\n", Kind<3>::n, Kind<&gi>::n, Kind<&gp>::n);
    printf("%d %d\n", Name<sample>::len, byref(1));
    Over o{[](int) { return 1; }, [](auto *) { return 2; }};
    printf("%d %d %d %d\n", o(1), o(""), Pack::count(), (int)inner(1, 2, 3));
    printf("%d %d\n", (int)alignof(Widest<char, short, double>), (int)alignof(Widest<char>));

    [[maybe_unused]] auto [a, b] = P{1, 2};
    alignas(32) auto [c, d] = P{3, 4};
    auto(*p)[3] = &arr;
    auto(&r)[3] = arr;
    printf("%d %d %d\n", b + d, (*p)[1], r[2]);
    for ([[maybe_unused]] auto [k, v] : {P{5, 6}}) printf("%d\n", k);
    std::tuple<int, char> t(8, 'c');
    auto [t0, t1] = t;
    decltype(auto) u = t0;
    static_assert(__is_same(decltype(u), int));
    printf("%d %c\n", u, t1);
    if constexpr (constexpr int z = Zero{}) puts("no"); else puts("yes");
    printf("%d\n", (::new ((void *)buf) Big{9})->i);
}
