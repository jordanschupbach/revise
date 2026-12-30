/* error: 'F<true, int>' is incomplete */
template <bool> struct A { typedef int type; constexpr bool operator()() const { return true; } };
template <bool, class = int> struct F;
template <bool X> struct F<X, typename A<F<X>{}()>::type> {};
F<true> f;
