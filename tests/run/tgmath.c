/* flags: -lm */
#include <tgmath.h>
#include <stdio.h>
int main(void) { float f = 2; double d = 2; long double l = 2; int i = 2; double complex z = 3 + 4 * I; float complex q = 1;
 printf("%d %d %d %d\n", (int)sizeof sqrt(f), (int)sizeof sqrt(d), sizeof sqrt(l) == sizeof l, (int)sizeof sqrt(i));
 printf("%g %g %g %g\n", sqrt(f), sqrt(i), fabs(z), creal(sqrt(z))); printf("%d %d %d\n", (int)sizeof sqrt(z), (int)sizeof sin(q), (int)sizeof pow(q, d));
 printf("%g %g %g\n", (double)pow(f, 3), carg(z), cimag(conj(z))); printf("%g\n", (double)(atan2(f, d) + fmax(i, l) + ldexp(d, 3))); return 0; }
