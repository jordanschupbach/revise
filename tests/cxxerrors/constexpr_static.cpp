/* flags: -std=c++23 */
/* error: not constant */
constexpr int f() { static int i = 1; return 1; } constexpr int a = f(); int main() {}
