/* error: 'f()' is not constexpr */
int f();
constexpr int x = f();
