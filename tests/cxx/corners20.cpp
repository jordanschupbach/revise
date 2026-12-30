/* flags: -std=c++20 */
#include <cstdio>
#include <type_traits>
/* calls of immediate functions inside each other */
consteval int id(int i) { return i; }
consteval int add(const int &a, int b) { return a + b; }
struct Lit { int v; consteval Lit(int i) : v(i * 2) {} };
consteval int get(Lit l) { return l.v; }

/* a specialization that is only declared */
template <class T> struct M { static constexpr int v = 1; };
template <> struct M<bool>;
template <class T, int = M<T>::v> constexpr int has(int) { return 1; }
template <class T> constexpr int has(...) { return 0; }

/* the common type of member pointers */
struct A { int a = 1, b = 2; };
struct B : A { int c = 3; };

/* traits */
struct NoCopy { int x; NoCopy(const NoCopy &) = delete; NoCopy &operator=(const NoCopy &) = delete; };
struct NoMove { NoMove(NoMove &&) = delete; };
struct Dtor { ~Dtor() {} };
union Un { Dtor d; int i; };
enum class Eb : bool { no, yes };

/* access checks count inside a requires-expression, wherever that is */
class Priv { Priv(); int m; };
template <bool B> struct Bool { static constexpr bool value = B; };
template <class T> struct Makes : Bool<requires { T(); }> {};
template <class T> struct HasM : Bool<requires(T t) { t.m; }> {};

constexpr int count() { static_assert(noexcept(id(1))== false); return 1; }

int main(int argc, char **) {
    std::printf("%d %d %d\n", add(id(1), id(2)), get(3), add(get(4), add(id(5), 6)));
    std::printf("%d %d\n", has<int>(0), has<bool>(0));
    B o;
    int A::*pa = &A::b;
    int B::*pb = &B::c;
    std::printf("%d %d %d\n", o.*(argc > 5 ? pa : pb), pa == pb, o.*(argc ? pa : pb));
    std::printf("%d %d %d\n", __is_trivially_copyable(NoCopy), __is_trivially_copyable(NoMove), __is_trivially_copyable(Dtor));
    std::printf("%d %d\n", std::is_destructible_v<Un>, std::is_constructible_v<Eb, decltype(nullptr)>);
    std::printf("%d %d %d %d\n", Makes<Priv>::value, Makes<A>::value, HasM<Priv>::value, HasM<A>::value);
    return count() - 1;
}
