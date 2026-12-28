extern "C" int printf(const char *, ...);
enum { A = ((0) < 8 ? ((1 << (0)) << 8) : ((1 << (0)) >> 8)), B = ((9) < 8 ? ((1 << (9)) << 8) : ((1 << (9)) >> 8)) };
int main() { printf("%d %d\n", A, B); }
