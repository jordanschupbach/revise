#include <type_traits>
#include <cstdio>
#ifndef __GLIBCXX__
namespace std { template <class... T> using __and_ = conjunction<T...>; template <class T> using __not_ = negation<T>; template <class... T> constexpr bool __and_v = conjunction<T...>::value; template <class T> struct __is_tuple_like : false_type {}; }
#endif
struct A {
    int n;
};
typedef bool (*F)(int);
template <class T> std::__enable_if_t<
    std::__and_<std::__not_<std::__is_tuple_like<T>>, std::is_move_constructible<T>, std::is_move_assignable<T>>::value>
sw(T &, T &) {
    printf("sw\n");
}
int main() {
    A *p = 0;
    F f = 0;
    printf("%d %d %d %d\n", std::is_move_constructible<A *>::value, std::is_move_assignable<A *>::value,
           std::is_move_assignable<F>::value, std::__is_tuple_like<A *>::value);
    printf("%d\n", std::__and_<std::__not_<std::__is_tuple_like<A *>>, std::is_move_constructible<A *>,
                               std::is_move_assignable<A *>>::value);
    int i = 0;
    sw(i, i);
}
