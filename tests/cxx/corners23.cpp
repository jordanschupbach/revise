/* flags: -std=c++23 */
/* Smaller rules of C++11 to C++23 that are easy to get wrong. */
#include <stdio.h>
#include <initializer_list>
#include <type_traits>
#include <utility>

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

// closures inside of closures: what was copied is const
template <class T> int nested(T n) {
    return [x = n] { return [&](auto k) { return [=] { return x + k; }(); }(1); }();
}

// the new variables of a capture can be named after the captures
auto later() {
    return [t = 3L](auto v) -> decltype(t + v) { return t + v; };
}

// conversion functions with an explicit object
struct Conv {
    constexpr operator bool(this auto&& self) { return std::is_lvalue_reference_v<decltype(self)>; }
};
struct Which {
    explicit constexpr operator int(this const Which&) { return 1; }
    explicit constexpr operator int(this const Which&&) { return 2; }
};
constexpr Conv conv;
constexpr Which which;
static_assert(conv && !Conv{});
static_assert(static_cast<int>(which) == 1 && static_cast<int>(Which{}) == 2);

// packs whose length is known where a member template is declared
template <class... T> struct Outer {
    template <T... v, class U> struct Inner { static constexpr int n = sizeof...(v) * 100 + sizeof(U); };
    template <template <T> class... C> struct Tm { static constexpr int n = sizeof...(C); };
};
template <int> struct I {};
template <char> struct C {};

// a pack takes what a template without packs was given
template <unsigned... v> struct Seq { static constexpr int n = sizeof...(v); };
template <unsigned> struct One {};
template <class> struct Count;
template <unsigned... v> struct Count<One<v...>> { static constexpr int n = Seq<v...>::n; };

// deduction from the most derived of several bases
template <class... T> struct List;
template <> struct List<> {};
template <class T, class... R> struct List<T, R...> : List<R...> {};
struct Derived : List<int, char, long> {};
template <class... T> int length(const List<T...>&) { return sizeof...(T); }

// overloading on the type under an enumeration, and on lists
enum Small : char { small };
const char *en(char) { return "char"; }
const char *en(int) { return "int"; }
const char *li(int) { return "int"; }
const char *li(std::initializer_list<long>) { return "list"; }
struct Str8 { char s[4] = "abc"; };
struct Str16 { char16_t s[4]; };
int str(Str8) { return 8; }
int str(Str16) { return 16; }

// a function whose return type is worked out, instantiated by hand
template <class T> auto made() { return T(7); }
template auto made<int>();

// names of attributes nobody knows are ignored
[[vendor::some_attribute(1, "x"), maybe_unused]] static int *[[vendor::other]] unused;

struct Unit { enum Kind : int; int x; };
enum Unit::Kind : int { first = 4, second };

using Arr = int[3];
enum class Bits : unsigned char { a = 1 };
struct Bf { int b : 4; };

int main() {
    auto [a, b] = std::pair{1, 2};
    printf("%d %d\n", nested(4), nested(short(5)));
    static_assert(same<decltype(later()(1)), long>);
    printf("%ld\n", later()(4));
    printf("%d %d\n", Outer<int, char>::Inner<1, 'a', double>::n, Outer<int, char>::Tm<I, C>::n);
    printf("%d\n", Count<One<3>>::n);
    printf("%d\n", length(Derived{}));
    printf("%s %s %s\n", en(small), li({1}), li(1));
    printf("%d %d\n", str({"abc"}), str({u"abc"}));
    printf("%d\n", made<int>());
    printf("%d %d\n", Unit::first, Unit::second);
    auto (&&rv)[3] = Arr{1, 2, 3};
    int (&&rw)[3] = Arr{4, 5};
    printf("%d %d\n", rv[2], rw[1] + rw[2]);
    decltype(auto) c = true ? a : b;
    static_assert(same<decltype(c), int&>);
    auto f = [] [[nodiscard]] (int n) { return n * 2; };
    printf("%d\n", f(21));
    decltype(nullptr) np = nullptr;
    static_assert(!np && np == nullptr);
    if (np == 0) puts("null");
    static_assert(same<decltype(auto(en(small))), const char *>);
    Bf bf{3};
    signed char narrow{bf.b};
    printf("%d\n", narrow);
}
