#include <type_traits>
#include <cstdio>
#ifndef __GLIBCXX__
namespace std { template <class... T> using __and_ = conjunction<T...>; template <class T> using __not_ = negation<T>; template <class... T> constexpr bool __and_v = conjunction<T...>::value; template <class T> struct __is_tuple_like : false_type {}; }
#endif
template <class T, class U> constexpr bool ns = !std::is_same_v<T, std::remove_cv_t<std::remove_reference_t<U>>>;
int main() {
    printf("%d%d%d%d%d\n", std::is_assignable<int &, int>::value, std::is_assignable_v<int &, int>,
           std::is_constructible_v<int, int>, std::is_scalar_v<int>,
           std::__and_v<std::is_constructible<int, int>, std::is_assignable<int &, int>>);
    printf("%d%d\n", ns<long, int>,
           std::__not_<std::__and_<std::is_scalar<int>, std::is_same<int, std::decay_t<int>>>>::value);
}
