/* flags: -std=c++26 */
#include <array>
#include <concepts>
#include <cstdio>
#include <string>
#include <type_traits>
/* references to unknown objects in constant expressions */
struct Five { int x; constexpr int five() const { return 5; } static constexpr int s = 3; };
template <class T, unsigned N> constexpr unsigned len(T (&)[N]) { return N; }
int unknown(Five &a, int (&r)[7], const std::array<int, 4> &v) {
    constexpr int y = a.five() + a.s;
    static_assert(len(r) == 7);
    constexpr auto n = v.size();
    int z[len(r)];
    return y + (int)(sizeof z / sizeof(int) + n);
}
/* ... and the parameters of a requires-expression */
template <auto V> struct Is {};
template <class T> concept sized = requires(T &&r) { typename Is<r.size()>; requires r.size() == 3; };
template <class T> concept sizedval = requires(T r) { typename Is<r.size()>; };
static_assert(sized<std::array<int, 3>> && sized<std::array<int, 3> &> && !sized<std::array<int, 4>> && !sized<std::string>);
static_assert(sizedval<std::array<int, 3>> && !sizedval<std::string>);
/* a template argument that fits only one of the overloads */
struct Tr { int a = 1; };
template <int N, Tr t = {}> constexpr int pick() { return t.a; }
template <int N, bool B> constexpr int pick() { return B ? 2 : 3; }
static_assert(pick<4, true>() == 2 && pick<4, Tr{7}>() == 7);
/* deleted destructors */
template <class T> struct NoDtor { ~NoDtor() = delete; };
static_assert(!std::destructible<NoDtor<int>> && std::destructible<Five>);
/* f.template name<T> looks only in the class of f, but for types */
struct None { template <int> static constexpr int adj(int x) { return x; } };
template <class F> struct Fl {
    template <int N> static constexpr int adj(int x) {
        if constexpr (requires { F().template adj<N>(x); }) return F().template adj<N>(x) + 1;
        else return x;
    }
};
static_assert(Fl<None>::adj<1>(1) == 2 && Fl<Five>::adj<1>(1) == 1);
/* explicit instantiation leaves out members whose constraints are not satisfied */
template <class T> struct Part {
    T v;
    T flip() const requires std::integral<T> { return ~v; }
    T half() const { return v / 2; }
};
template struct Part<double>;
template struct Part<int>;
/* operator T() by its name, without an object */
template <class T> struct Conv {
    T v = 3;
    template <class U> struct Box { U u; };
    constexpr operator T() const { return v; }
    template <class U> constexpr operator Box<U>() const { return Box<U>{U(v + 1)}; }
    constexpr T operator+() const { return operator T(); }
};
static_assert(+Conv<int>() == 3);
/* '?:' between classes: a deleted conversion does not matter if the other way works */
struct Strict {
    float f;
    constexpr operator const float &() const { return f; }
    template <class U> requires(!std::same_as<U, float>) operator U() const = delete;
};
struct Wide { float f; template <class U> requires std::convertible_to<U, float> constexpr Wide(U &&u) : f(u) {} };
static_assert((true ? Strict{2} : Wide(1.f)).f == 2);
/* a default argument may name earlier parameters where they are not evaluated */
constexpr unsigned long later(char a, unsigned long n = sizeof(a), decltype(a) c = 'x') { return n + (c == 'x'); }
static_assert(later('a') == 2);
/* what only the compiler evaluates */
constexpr int where() { if consteval { return 1; } else { return 2; } }
inline int known(int x) { return __builtin_constant_p(x) ? x : x; }
int main() {
    Five a{};
    int r[7];
    constexpr int c = where();
    int d = where();
    std::printf("%d %d %d %d\n", unknown(a, r, {}), c, d, known(4));
    std::printf("%d %g\n", Part<int>{5}.flip(), Part<double>{5}.half());
}
