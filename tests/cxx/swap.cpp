#include <type_traits>
#include <utility>
#include <cstdio>
#ifndef __GLIBCXX__
namespace std { template <class... T> using __and_ = conjunction<T...>; template <class T> using __not_ = negation<T>; template <class... T> constexpr bool __and_v = conjunction<T...>::value; template <class T> struct __is_tuple_like : false_type {}; }
#endif
struct A {
    int n;
};
typedef bool (*F)(int);
int main() {
    A x{1}, y{2}, *p = &x, *q = &y;
    printf("%d %d %d %d\n", std::is_move_constructible<A *>::value, std::is_move_assignable<A *>::value,
           std::is_move_assignable<F>::value, std::__is_tuple_like<A *>::value);
    std::swap(p, q);
    printf("%d\n", p->n);
}
