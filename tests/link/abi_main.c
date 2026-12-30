#include "../check.h"
#include "../abi.h"
double many_doubles(const double *p);
static void saved_registers(void) { /* what is in registers here must survive the call */
    static volatile double v[10] = {0.5, 1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5};
    double p[10], a = v[0], b = v[1], c = v[2], d = v[3], e = v[4], f = v[5], g = v[6], h = v[7];
    int i;
    for (i = 0; i < 10; i++) p[i] = v[i];
    CHECK(many_doubles(p) != 0);
    CHECK(a == 0.5 && b == 1 && c == 1.5 && d == 2 && e == 2.5 && f == 3 && g == 3.5 && h == 4);
}
int main(void) { abi_calls(); saved_registers(); if (!failures) puts("abi ok"); DONE(); }
