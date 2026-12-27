/* Passing and returning every shape of struct, in both directions, through
   function pointers and variadic calls. tests/link also checks this against
   another compiler. */
#include "../check.h"
#define ABI_IMPL
#include "../abi.h"
static int va(int n, ...) {
    va_list ap, aq;
    int i;
    double t = 0;
    va_start(ap, n);
    va_copy(aq, ap);
    for (i = 0; i < n; i++) {
        t += va_arg(ap, int);
        t += va_arg(ap, double);
        t += va_arg(ap, struct S3).b;
        t += va_arg(ap, struct F2).a;
        t += va_arg(ap, struct Mix).d;
        t += va_arg(ap, struct Big).x[4];
        t += (double)va_arg(ap, long double);
        t += *va_arg(ap, char *);
    }
    CHECK(va_arg(aq, int) == 1);
    va_end(aq);
    va_end(ap);
    return (int)t;
}
int main(void) {
    struct S3 s3 = {1, 2, 3}; struct F2 f2 = {1.5f, 2.5f}; struct Mix mx = {7, 8.5}; struct Big bg = {{1, 2, 3, 4, 5}};
    abi_calls();
    CHECK(va(3, 1, 2.0, s3, f2, mx, bg, 4.0L, "\1", 1, 2.0, s3, f2, mx, bg, 4.0L, "\1", 1, 2.0, s3, f2, mx, bg, 4.0L, "\1") == 75);
    DONE();
}
