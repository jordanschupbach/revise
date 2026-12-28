/* error: division by zero */
constexpr int g(int a) { return 1 / a; }
constexpr int x = g(0);
