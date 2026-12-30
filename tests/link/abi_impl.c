#define ABI_IMPL
#define ABI_ONLY_IMPL
#include "../abi.h"
/* Needs more floating-point registers than it may use without saving them. */
double many_doubles(const double *p) {
    double a = p[0], b = p[1], c = p[2], d = p[3], e = p[4], f = p[5], g = p[6], h = p[7], i = p[8], j = p[9];
    int k;
    for (k = 0; k < 9; k++) { a += b * c; b -= d * e; c += f; d += g * h; e -= i; f += j; g += b; h -= c; i += d; j -= a; }
    return a + b + c + d + e + f + g + h + i + j;
}
