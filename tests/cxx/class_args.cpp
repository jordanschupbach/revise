/* flags: -std=c++20 */
/* Template arguments of class type: braces, text, their type, and references to them. */
#include <cstdio>
#include <type_traits>
template <class T, class U> constexpr bool same = std::is_same_v<T, U>;
struct A { int i = 7, j = 8; };
template <A a> struct B { static_assert(same<decltype(a), A> && same<decltype((a)), const A &>); static constexpr int n = a.i * 10 + a.j; };
template <A... a> constexpr int sum() { return (0 + ... + a.i); }
template <A = {.j = 5}> struct Dflt {};
template <int N> struct Str { char s[N]; constexpr Str(const char (&t)[N]) { for (int i = 0; i < N; i++) s[i] = t[i]; } static constexpr int length = N; static int st; };
template <Str s> struct Name { static constexpr int n = decltype(s)::length; };
template <Str... s> constexpr int total() { return (0 + ... + s.length); }
struct FromText { int n; constexpr FromText(const char *s) : n(0) { while (*s++) n++; } };
template <class T, T v> constexpr int text() { return v.n; }
template <const A &r> constexpr int byref() { return r.i; }
template <const A *p> constexpr int byptr() { return p->j; }
template <A a> constexpr int both() { return byref<a>() * 10 + byptr<&a>(); }
template <class... P> struct Sig { template <class R> struct Fn { constexpr Fn(R (*)(P...)) {} }; template <Fn f> struct Of { using type = decltype(f); }; };
bool f(char, long);
static_assert(same<Sig<char, long>::Of<&f>::type, Sig<char, long>::Fn<bool>>);
template <auto = []<int>(auto) { return 3; }> constexpr int lam = 4;
template <const int &N> constexpr int pick(int) { return N; }
template <int N, class T> int pick(T, ...) = delete;

int main() {
    static constexpr int local = 6;
    std::printf("%d %d %d %d\n", B<{}>::n, B<{.i = 1}>::n, B<{2, 3}>::n, sum<{}, {1}, {2}>());
    std::printf("%d %d %d\n", Name<"hello">::n, total<"a", "bcd">(), text<FromText, "four">());
    std::printf("%d %d %d %d\n", both<A{1, 2}>(), lam<>, pick<local>(0), (int)same<Dflt<>, Dflt<{7, 5}>>);
}
