/* error: a shift is out of range */
constexpr int shl(int x, int n) { return x << n; }
constexpr int a = shl(1, 32);
int main() { return a; }
