#include <type_traits>
#include <cstdio>
#ifndef __GLIBCXX__
namespace std { template <class... T> using __and_ = conjunction<T...>; template <class T> using __not_ = negation<T>; template <class... T> constexpr bool __and_v = conjunction<T...>::value; template <class T> struct __is_tuple_like : false_type {}; }
#endif
template <class... T> struct TC {
    template <class... U> using cs = std::__and_<std::is_constructible<T, U>...>;
    template <class... U> using cv = std::__and_<std::is_convertible<U, T>...>;
    template <class... U> static constexpr bool imp() { return std::__and_<cs<U...>, cv<U...>>::value; }
};
int main() {
    printf("%d %d %d %d\n", std::is_constructible<int &&, int>::value, std::is_convertible<int, int &&>::value,
           TC<int &&>::imp<int>(), TC<int>::imp<double>());
    printf("%d %d %d\n", TC<int &&>::cs<int>::value, TC<int &&>::cv<int>::value, std::is_convertible_v<int, int *>);
}
