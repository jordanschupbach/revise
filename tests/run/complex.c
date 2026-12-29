/* flags: -lm */
#include <complex.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
static double complex g = 1.0 + 2.0 * I;
static float complex ga[3] = {1, 2.5f * I, 3 + 4 * I};
struct S { int a; double _Complex z; float complex f; } gs = {1, 2 * I, 3};
double complex gq = (1.0 + 2.0 * I) * (3 - I) / (2 + 2 * I);
#define P(z) ({ double _Complex z_ = (z); printf("%d: %.6g %.6g\n", __LINE__, __real__ z_, __imag__ z_); })
float complex ff(float complex a, int i, float complex b) { return a * b + i; }
double complex fd(double complex a, double b) { return a / b - a; }
long double complex fl(long double complex a, long double complex b) { return a * b - ~a; }
double sum(int n, ...) { va_list ap; double complex s = 0; va_start(ap, n); while (n--) s += va_arg(ap, double complex); va_end(ap); return creal(s) + 1000 * cimag(s); }
int side; double complex se(void) { side++; return 1 + 2 * I; }
int main(void) {
    double complex a = 3 + 4 * I, b = {1.5}, c, arr[3] = {1, I, 2 + I}, *p = arr;
    float complex f = 1 + I; long double complex l = 2 - 3 * I; int complex ic = 7 + 3i;
    P(g); P(ga[0]); P(ga[1]); P(ga[2]); P(gs.z); P(gs.f); P(gq);
    P(a + b); P(a - b); P(a * b); P(a / b); P(a * a); P(a / (b + I)); P(-a); P(~a); P(+a); P(2 * a); P(a * 2); P(2 - a); P(a - 2); P(2 + a); P(2 / a); P(a / 2);
    P(ff(f, 2, f)); P(fd(a, 2)); P(fl(l, l)); P(csqrt(-1)); P(cexp(I * 0.5)); P(cpow(a, 2)); P(f * l); P(f + a);
    c = a; c += 1; P(c); c *= c; P(c); c /= 2 * I; P(c); c -= f; P(c); c++; P(c); l = c--; P(l); P(c); --c; P(c); *p++ += 5; P(arr[0]); P(*p);
    { double x = 2; x *= I + 3; printf("%g\n", x); x = a; printf("%g %d %d\n", x, (int)a, (_Bool)(0 * I)); }
    __real__ c = 5; __imag__ c = 6; P(c); printf("%g %g\n", __real__ c, __imag__ 3.0);
    printf("%d %d %d %d %d\n", a == a, a != b, a == 3, b == 1.5, 1.5 == b);
    printf("%d %d %d\n", a && 1, !b, a ? 1 : 0); if (g) puts("t"); while (c) c = 0; P(c);
    P(side ? a : 1); P(side ? 1 : f); c = se(), P(c); c = se() + se(); P(c); c = se() * se(); P(c); printf("%g\n", (double)se()); printf("%d\n", side);
    printf("%g\n", sum(3, a, b, (double complex)f)); printf("%d %d %d %d\n", (int)sizeof a, (int)sizeof f, (int)sizeof ic, (int)_Alignof(double complex));
    P(ic * ic); P(ic / (1 + 1i)); printf("%d\n", _Generic(a, double complex: 1, default: 2)); printf("%d\n", _Generic(f + 1.0, double complex: 1, float complex: 3, default: 2));
    { double complex inf = INFINITY + 0 * I; P(inf); c = CMPLX(INFINITY, NAN) * a; printf("%d\n", isinf(creal(c)) || isinf(cimag(c))); }
    { static double complex st = -(1 + I); double complex q[2][2] = {{1, 2}, {3, I}}; P(st); P(q[1][1]); P(q[0][1]); }
    return 0;
}
