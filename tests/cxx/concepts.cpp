// flags: -std=c++20
extern "C" int printf(const char *, ...);
template <class T, class U> inline constexpr bool same_v = false;
template <class T> inline constexpr bool same_v<T, T> = true;
template <class T, class U> concept same = same_v<T, U>;
template <class T> concept integral = same<T, int> || same<T, long> || same<T, char> || same<T, unsigned>;
template <class T> concept small = sizeof(T) < 4;
template <class T> concept small_integral = integral<T> && small<T>;
template <class T> concept sized = requires(T t, const T c) { typename T::value_type; { t.size() } -> same<int>; { c.empty() } noexcept -> same<bool>; requires sizeof(T) > 1; };
struct V { using value_type = int; int a; int size() { return a; } bool empty() const noexcept { return !a; } };
struct W { using value_type = int; int a; int size() { return a; } bool empty() const { return !a; } };

template <class T> int f(T) { return 0; }
template <integral T> int f(T) { return 1; }
template <small_integral T> int f(T) { return 2; }
template <class T> requires sized<T> int f(T t) { return 3 + t.size(); }
template <class T> int g(T t) requires (sizeof(T) == 8) { return 8; }
template <class T> int g(T t) requires (sizeof(T) == 4) { return 4; }
template <class T> int g(T t) requires requires { t.a; } && (sizeof(T) != 4) { return 100; }
int h(integral auto x) { return x; }
int h(auto x) { return -1; }
auto add(auto a, auto b) { return a + b; }
int count(auto... x) { return sizeof...(x); }
int all(integral auto... x) { return (x + ... + 0); }
template <class T> struct S { static constexpr int v = 0; };
template <class T> requires integral<T> struct S<T> { static constexpr int v = 1; };
template <small_integral T> struct S<T> { static constexpr int v = 2; };
template <class T> requires sized<T> struct S<T> { static constexpr int v = 3; };
template <class T> struct Opt {
    T t;
    int kind() requires integral<T> { return 1; }
    int kind() requires small_integral<T> { return 2; }
    int kind() { return 0; }
    void only() requires sized<T>;
    template <integral U> int conv(U u) { return u; }
    template <class U> int conv(U u) { return -5; }
    int gen(auto a, same<T> auto b);
    ~Opt() = default;
    ~Opt() requires sized<T> { printf("~Opt "); }
};
template <class T> void Opt<T>::only() requires sized<T> { printf("only %d\n", t.size()); }
template <class T> int Opt<T>::gen(auto a, same<T> auto b) { return a + 1; }
template <class T, int N> concept bigger = sizeof(T) > N;
template <bigger<4> T> int k(T) { return 1; }
template <class T> int k(T) { return 0; }
integral auto one() { return 1; }
template <integral auto N> int val() { return N; }
template <class... T> requires (integral<T> && ...) int pk(T...) { return sizeof...(T); }
template <class... T> int pk(T...) { return -1; }
template <class T> constexpr bool has_x = requires(T t) { t.x; };
struct X { int x; };
template <class T> auto pick(T t) { if constexpr (requires { t.x; }) return t.x; else return -7; }
template <class T> concept addable = requires(T a, T b) { a + b; };
template <class A, class B> concept convertible = __is_convertible(A, B);
template <class T> struct Hold { Hold(T) {} template <class U> requires (!same<U, T>) Hold(U) {} };
struct F { friend int operator+(F, integral auto x) { return x; } friend int operator+(F, auto) { return -2; } };
int main() {
    V v{5}; W w{1};
    printf("%d %d %d %d %d\n", f(1.0), f(1), f('a'), f(v), f(w));
    printf("%d %d %d\n", g(1), g(1.0), g(X{}) );
    struct Big { int a, b, c; }; printf("%d %d %d\n", g(Big{}), h(3), h(3.0));
    printf("%d %g %d %d %d\n", add(1, 2), add(1.5, 2), count(), count(1, 'a', "x"), all(1, 2, 'a'));
    printf("%d %d %d %d\n", S<double>::v, S<int>::v, S<char>::v, S<V>::v);
    { Opt<double> a{}; Opt<int> b{}; Opt<char> c{}; Opt<V> d{{4}}; printf("%d %d %d ", a.kind(), b.kind(), c.kind()); d.only(); printf("%d %d %d\n", b.conv(3), b.conv(2.0), b.gen(3.0, 4)); }
    printf("\n%d %d %d %d\n", __has_trivial_destructor(Opt<int>), __has_trivial_destructor(Opt<V>), k('a'), k(1.0));
    integral auto o = one(); const integral auto &r = o; printf("%d %d %d\n", o, r, val<7>());
    printf("%d %d %d\n", pk(1, 2, 'c'), pk(1, 2.0), pk());
    printf("%d %d %d %d\n", has_x<X>, has_x<int>, pick(X{9}), pick(1));
    printf("%d %d %d\n", addable<int>, addable<X>, convertible<int, double>);
    auto l = []<class T>(T a, T b) { return sizeof(T); }; auto m = []<integral T>(T a, auto b) requires (sizeof(b) > 1) { return a + b; };
    printf("%d %d\n", (int)l('a', 'b'), (int)m(1, 2.0));
    printf("%d %d %d\n", F{} + 1, F{} + 1.0, requires { 1 + 1; } );
    Hold hd(1); Hold<int> h2(2.0); (void)hd; (void)h2;
    return 0;
}
