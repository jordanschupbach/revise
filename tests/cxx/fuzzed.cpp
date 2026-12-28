// found by comparing random programs with g++
#include <cstdio>
#include <cstdint>
static int n;
static int bump() { return ++n; }
static int kind(char *) { return 1; }
static int kind(const char *) { return 2; }
static int old(char *s) { return s[0]; }
struct Bits { unsigned f : 2; int g : 30; };
// constants that look like addresses to the evaluator
static const uint64_t odd[] = {0x7ff4000012345678u, 0x7ff7ffffffffffffu, 0x7ff6000080000000u, 1};
static double nan1[2] = {1, 2}; static const int64_t *where = (const int64_t *)&odd[1];
static int quotient(int a, int b) { return b == 0 || (a == INT32_MIN && b == -1) ? a : a / b; }
int main() {
    int p = (bump(), nullptr) != nullptr, q = nullptr == (bump(), nullptr);
    std::printf("%d %d %d\n", p, q, n);
    std::printf("%d %d\n", kind("x"), old("y"));
    Bits b = {2, 0};
    std::printf("%d %d %d\n", (b.f = 3) - 4 < 0, (0, b.f) - 4 < 0, (b.f &= 1) > -1);
    for (uint64_t v : odd) std::printf("%llx ", (unsigned long long)v);
    std::printf("%llx %g\n", (unsigned long long)*where, nan1[1]);
    int s = 0; for (int i = 0; i < 3; i++) { s ^= quotient(INT32_MIN, -1); s += quotient(INT32_MIN + i, -1 - i); }
    std::printf("%d\n", s);
}
