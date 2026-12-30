/* flags: -std=c++26 */
/* error: a contract is violated */
constexpr int f(int i) pre(i > 0) { return i; } constexpr int x = f(0);
