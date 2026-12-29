/* flags: -std=c23 */
/* The headers that C23 added, and what is new in the compiler's own. */
#include <float.h>
#include <limits.h>
#include <stdbit.h>
#include <stdbool.h>
#include <stdckdint.h>
#include <stdio.h>
#define ALL(T, v) { T x = (T)(v); printf("%u %u %u %u %u %u %u %u %u %u %d %u %llu %llu\n", (unsigned)stdc_leading_zeros(x), (unsigned)stdc_leading_ones(x), (unsigned)stdc_trailing_zeros(x), \
    (unsigned)stdc_trailing_ones(x), (unsigned)stdc_first_leading_zero(x), (unsigned)stdc_first_leading_one(x), (unsigned)stdc_first_trailing_zero(x), (unsigned)stdc_first_trailing_one(x), \
    (unsigned)stdc_count_zeros(x), (unsigned)stdc_count_ones(x), stdc_has_single_bit(x), (unsigned)stdc_bit_width(x), (unsigned long long)stdc_bit_floor(x), (unsigned long long)stdc_bit_ceil(x)); }
#define SOME(T) ALL(T, 0) ALL(T, 1) ALL(T, 40) ALL(T, 64) ALL(T, 127) ALL(T, ~(T)0 >> 1) ALL(T, (~(T)0 >> 1) + 1)
int main(void) {
    int r; unsigned char c; long long l;
    SOME(unsigned char) SOME(unsigned short) SOME(unsigned) SOME(unsigned long long)
    printf("%u %u\n", stdc_count_ones_ui(255), stdc_bit_ceil_uc(3));
    printf("%d ", ckd_add(&r, INT_MAX, 1)); printf("%d ", r); printf("%d ", ckd_sub(&c, 3, 5)); printf("%d ", c); printf("%d ", ckd_mul(&l, 1LL << 40, 1 << 20)); printf("%lld ", l); printf("%d\n", ckd_mul(&l, 1LL << 50, 1 << 20));
    printf("%d %d %d %d\n", BOOL_WIDTH, INT_WIDTH, LLONG_WIDTH, true + false);
    printf("%d %d\n", __STDC_ENDIAN_NATIVE__ == __STDC_ENDIAN_LITTLE__, FLT_NORM_MAX < INFINITY && DBL_TRUE_MIN > 0);
    return 0;
}
