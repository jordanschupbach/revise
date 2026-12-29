/* flags: -std=c23 */
/* _BitInt, up to the 64 bits that the standard requires. */
#include <limits.h>
#include <stdio.h>
#define T(x) _Generic((x), int: "int", unsigned: "uint", long: "long", unsigned long: "ulong", long long: "llong", _BitInt(2): "b2", _BitInt(5): "b5", unsigned _BitInt(5): "u5", \
    _BitInt(32): "b32", unsigned _BitInt(32): "u32", _BitInt(37): "b37", unsigned _BitInt(37): "u37", _BitInt(64): "b64", unsigned _BitInt(1): "u1", unsigned _BitInt(3): "u3", default: "other")
struct S { _BitInt(5) a : 3; unsigned _BitInt(37) b : 34; _BitInt(12) c; };
static _BitInt(37) g = -5wb;
static unsigned _BitInt(9) arr[3] = {511, 1, 0x1ff};
_Atomic _BitInt(7) at = 63;
static _BitInt(23) f(_BitInt(23) a, unsigned _BitInt(11) b) { return a * b; }
static unsigned _BitInt(3) wrap(int i) { return (unsigned _BitInt(3))i; }
static int loop(int k) { int n = 0; for (unsigned _BitInt(4) i = 1; i; i++) n += i * k; return n; }
static _BitInt(64) wide(_BitInt(64) a, _BitInt(50) b) { return a / 3 + b % 1000 - (a << 3) + (b >> 7); }
_Static_assert((unsigned _BitInt(4))15 + (unsigned _BitInt(4))1 == 0 && sizeof(_BitInt(17)) == 4 && BITINT_MAXWIDTH >= 64);
enum { K = 0x1Fwb + 1uwb };
int main(void) {
    _BitInt(5) a = 15; unsigned _BitInt(5) u = 31; _BitInt(37) b = 1; unsigned _BitInt(32) w = 7; signed _BitInt(5) c = -16;
    struct S s = {3, 0x3ffffffff, -2048};
    a++; u += 2; b <<= 36; c--;
    printf("%d %d %lld %d\n", (int)a, (int)u, (long long)b, (int)c);
    printf("%s %s %s %s %s %s %s %s\n", T(a + a), T(a + u), T(a + 1), T(b + 1), T(b + 1LL), T(w + 1), T(w + b), T(~u));
    printf("%s %s %s %s %s %s %s\n", T(1wb), T(0wb), T(3uwb), T(0uwb), T(15wb), T(1 ? a : u), T(-a));
    printf("%d %lld %d\n", (int)s.a, (long long)s.b, (int)s.c); s.a++; s.b++; s.c--; printf("%d %lld %d\n", (int)s.a, (long long)s.b, (int)s.c);
    printf("%lld %d %d %d\n", (long long)g, (int)arr[2], (int)++arr[0], (int)~arr[1]);
    printf("%d %d %d %d\n", (int)f(1000, 2047), (int)f(-4194304, 2), wrap(13), (int)loop(2));
    at++; printf("%d ", (int)at); at -= 1; at *= 3; printf("%d\n", (int)at);
    printf("%lld %lld\n", (long long)wide(123456789012345, -98765432109), (long long)wide(-1, 1));
    printf("%d %d %d %d\n", a < u, (_BitInt(5))-1 < (unsigned _BitInt(5))1, (_BitInt(5))-1 < 1u, -1 < (unsigned _BitInt(5))1);
    printf("%g %d %d %d\n", (double)(b + 1), (int)(_BitInt(6))-20.7, (bool)(a - a), K);
    { _BitInt(8) x = 127; unsigned _BitInt(8) y = x + (_BitInt(8))1; x = (_BitInt(8))(x + 1); _BitInt(33) z = (_BitInt(33))1 << 32; printf("%d %d %lld %lld\n", (int)x, (int)y, (long long)z, (long long)(z - 1)); }
    return 0;
}
