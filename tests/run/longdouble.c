/* long double: tests of its truth, and its classes beyond the range of double */
#include <math.h>
#include <stdio.h>
#define N __attribute__((noinline))
static N int truth(long double s) {
    int n = 0;
    if (s) n |= 1;
    if (!s) n |= 2;
    n |= s ? 4 : 8;
    if (s && 1) n |= 16;
    if ((_Bool)s) n |= 32;
    while (s) { s -= 1; n += 64; }
    return n;
}
int main(void) {
    static volatile long double v[] = {0, 1, 1e400L, 1e-4940L, -1e4000L, INFINITY, -INFINITY, NAN, -0.0L};
    static const char *want[] = {"100", "100", "100", "100", "100", "010", "010", "001", "100"};
    int i, n = sizeof(long double) > 8 ? 9 : 2; /* where it is a double, the others overflow */
    char b[8];
    if (truth(0) != 10 || truth(-0.0L) != 10 || truth(3) != 53 + 192) return 1;
    for (i = 0; i < n; i++) {
        sprintf(b, "%d%d%d", isfinite(v[i]) != 0, isinf(v[i]) != 0, isnan(v[i]) != 0);
        if (b[0] != want[i][0] || b[1] != want[i][1] || b[2] != want[i][2]) { printf("%d: %s\n", i, b); return 2; }
    }
    if (__builtin_parity(7u) != 1 || __builtin_parityl(3ul) != 0 || __builtin_parityll(1ull << 40) != 1) return 3;
    return 3.14159265358979323846264338327950288419716939937510582097494459230781640628620899862803482534211706798214808651328230664709384460955058223172535940809L < 3.14L;
}
