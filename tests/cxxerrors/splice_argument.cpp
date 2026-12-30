/* flags: -std=c++26 */
/* error: needs parentheses */
template <int> struct S {}; constexpr int k = 5; S<[: ^^k :]> s; int main() {}
