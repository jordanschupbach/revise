/* flags: -std=c++26 */
/* error: an exception of type */
constexpr int f(int i) { if (i) throw 1; return 0; } constexpr int x = f(1);
