/* error: an integer overflows */
constexpr int next(int x) { return x + 1; }
constexpr int a = next(2147483647);
int main() { return a; }
