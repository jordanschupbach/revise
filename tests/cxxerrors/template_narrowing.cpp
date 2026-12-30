/* flags: -std=c++17 */
/* error: wrong template arguments */
template <signed char> struct A {}; constexpr int n = 300; A<n> a; int main() {}
