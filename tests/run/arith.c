#include "../check.h"
#include <limits.h>
#include <stdint.h>
/* Every operator, on every width, once folded and once at run time. */
#define BOTH(T, a, op, b) do { volatile T x = (a), y = (b); CHECK((T)(x op y) == (T)((T)(a) op (T)(b))); CHECK((T)(x op (T)(b)) == (T)(y == (T)(b) ? (T)(a) op (T)(b) : 0)); } while (0)
#define ALL(T, a, b) BOTH(T, a, +, b); BOTH(T, a, -, b); BOTH(T, a, *, b); BOTH(T, a, /, b); BOTH(T, a, %, b); \
    BOTH(T, a, &, b); BOTH(T, a, |, b); BOTH(T, a, ^, b); BOTH(T, a, <, b); BOTH(T, a, <=, b); BOTH(T, a, >, b); \
    BOTH(T, a, >=, b); BOTH(T, a, ==, b); BOTH(T, a, !=, b)
static int div_consts(int n) {
    volatile int v = n;
    int e = 0;
#define D(k) e += v / k != n / (int)RT(k); e += v % k != n % (int)RT(k)
    D(1); D(-1); D(2); D(-2); D(3); D(5); D(7); D(-7); D(10); D(16); D(-16); D(100); D(641); D(1000); D(65536); D(1000000007); D(INT_MAX); D(INT_MIN);
#undef D
    return e;
}
static int udiv_consts(unsigned n) {
    volatile unsigned v = n;
    int e = 0;
#define D(k) e += v / k##u != n / (unsigned)RT(k##u); e += v % k##u != n % (unsigned)RT(k##u)
    D(1); D(2); D(3); D(5); D(7); D(10); D(16); D(100); D(641); D(1000); D(65536); D(1000000007); D(4294967295); D(2147483648);
#undef D
    return e;
}
static int ldiv_consts(long long n) {
    volatile long long v = n;
    volatile unsigned long long u = (unsigned long long)n;
    int e = 0;
#define D(k) e += v / k##LL != n / RT(k##LL); e += v % k##LL != n % RT(k##LL); \
    e += u / k##ULL != (unsigned long long)n / (unsigned long long)RT(k##LL); e += u % k##ULL != (unsigned long long)n % (unsigned long long)RT(k##LL)
    D(1); D(2); D(3); D(5); D(7); D(10); D(16); D(1000); D(1000000007); D(4294967296); D(4294967297); D(1000000000000);
#undef D
    return e;
}
int main(void) {
    static const int s[] = {0, 1, -1, 2, 7, -7, 12345, -98765, INT_MAX, INT_MIN + 1};
    int i;
    ALL(int, 100, 7); ALL(int, -100, 7); ALL(int, -100, -7); ALL(unsigned, 0xfffffff0u, 7u);
    ALL(long long, -10000000000LL, 77LL); ALL(unsigned long long, 0xfffffffffffffff0ULL, 1234567ULL);
    ALL(short, -300, 7); ALL(unsigned char, 250, 7); ALL(signed char, -100, 9);
    for (i = 0; i < 10; i++) {
        CHECK(!div_consts(s[i]));
        CHECK(!udiv_consts((unsigned)s[i]));
        CHECK(!ldiv_consts(s[i] * 4294967311LL));
        CHECK(!ldiv_consts(s[i]));
    }
    CHECK(((int)RT(-5) >> 1) == -3); CHECK(((unsigned)RT(-5) >> 1) == 0x7ffffffdu);
    CHECK((1 << RT(31)) == INT_MIN); CHECK((1LL << RT(40)) == 1099511627776LL);
    CHECK((RT(-1) >> 63) == -1); CHECK(((unsigned long long)RT(-1) >> 63) == 1);
    CHECK(~(int)RT(0) == -1); CHECK(-(int)RT(5) == -5); CHECK(!RT(5) == 0); CHECK(!RT(0) == 1);
    { unsigned char c = 255; c++; CHECK(c == 0); c--; CHECK(c == 255); c += 2; CHECK(c == 1); c <<= 7; CHECK(c == 128); }
    { short h = 32767; h++; CHECK(h == -32768); h /= -2; CHECK(h == 16384); }
    { int k = 5; k = k++ + ++k; (void)k; }
    { int k = 3, j; j = k++; CHECK(j == 3 && k == 4); j = --k; CHECK(j == 3 && k == 3); }
    CHECK((char)RT(200) == (char)200); CHECK((signed char)RT(200) == -56); CHECK((unsigned short)RT(-1) == 65535);
    CHECK((int)RT(0x1234567890LL) == 0x34567890); CHECK((_Bool)RT(256) == 1); CHECK((_Bool)RTD(0.5) == 1);
    CHECK(-1 > 0u); CHECK(-1 < (long)0u); CHECK(sizeof(1 ? 1 : 1L) == sizeof(long));
    CHECK((RT(3), RT(4)) == 4);
    CHECK((RT(1) ? RT(2) : RT(3)) == 2);
    CHECK((uint32_t)RT(-1) / 2 == 0x7fffffff);
    CHECK(0x7fffffff + 1u == 0x80000000u);
    CHECK((RT(5) & -RT(5)) == 1);
    DONE();
}
