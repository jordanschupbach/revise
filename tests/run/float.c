#include "../check.h"
#include <float.h>
#include <string.h>
static float addf(float a, float b) { return a + b; }
static double mix(int a, float b, long c, double d, unsigned char e, float f, double g, double h, double i, double j, double k, double l, double m) {
    return a + b * 2 + c * 3 + d * 5 + e * 7 + f * 11 + g + h + i + j + k + l * 13 + m * 17;
}
static long double ldsum(long double a, int n, long double b) { return a * n - b; }
static int cmp(double a, double b) { return (a < b) | (a <= b) << 1 | (a > b) << 2 | (a >= b) << 3 | (a == b) << 4 | (a != b) << 5; }
int main(void) {
    volatile double zero = 0.0, one = 1.0;
    double nan = zero / zero, inf = one / zero, z = -zero;
    CHECK(addf(1.5f, 2.25f) == 3.75f);
    CHECK(mix(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13) == 1 + 4 + 9 + 20 + 35 + 66 + 45 + 156 + 221);
    CHECK(cmp(1, 2) == (1 | 2 | 32)); CHECK(cmp(2, 1) == (4 | 8 | 32)); CHECK(cmp(2, 2) == (2 | 8 | 16)); CHECK(cmp(nan, 1) == 32);
    CHECK(nan != nan); CHECK(!(nan == nan)); CHECK(!(nan < 1)); CHECK(!(nan >= 1)); CHECK(nan ? 1 : 0);
    if (nan > 1) CHECK(0); else CHECK(1);
    if (!(nan <= 1)) CHECK(1); else CHECK(0);
    CHECK(inf > DBL_MAX); CHECK(-inf < -DBL_MAX); CHECK(z == 0.0); CHECK(1 / z < 0); CHECK(1 / -z > 0);
    CHECK((int)RTD(3.99) == 3); CHECK((int)RTD(-3.99) == -3); CHECK((long long)RTD(1e15) == 1000000000000000LL);
    CHECK((unsigned)RTD(4e9) == 4000000000u); CHECK((unsigned long long)RTD(1e19) == 10000000000000000000ULL);
    CHECK((double)(unsigned long long)RT(-1) == 18446744073709551616.0); CHECK((double)(unsigned)RT(-1) == 4294967295.0);
    CHECK((float)(unsigned long long)RT(0x8000008000000001LL) == 9223373136366403584.0f);
    CHECK((double)RT(-7) == -7.0); CHECK((float)RTD(0.1) == 0.1f); CHECK((double)0.1f != 0.1);
    CHECK((unsigned char)RTD(200.7) == 200); CHECK((signed char)RTD(-100.7) == -100);
    { float f = 1; f += 0.5; f *= 3; f -= 1; f /= 2; CHECK(f == 1.75f); f++; CHECK(f == 2.75f); CHECK(f-- == 2.75f); }
    { int i = 10; i *= 1.5; CHECK(i == 15); i += 0.9; CHECK(i == 15); }
    { long double a = 1.0L, b = 3.0L, c = a / b; CHECK(c * 3 - 1 < 1e-15L); CHECK(ldsum(2.5L, 4, 1.0L) == 9.0L); CHECK((int)(a + b) == 4); CHECK((double)c > 0.33); CHECK(a < b); CHECK(!(a >= b)); CHECK(-a == -1.0L); }
    { long double u = (unsigned long long)RT(-1); CHECK(u == 18446744073709551615.0L || sizeof(long double) == 8); CHECK((unsigned long long)(u / 2) > 9000000000000000000ULL); }
    CHECK(0x1.8p3 == 12.0); CHECK(1e-3 == 0.001); CHECK(.5 == 0.5); CHECK(5.f == 5);
    CHECK(1.7976931348623157e308 == DBL_MAX); CHECK(4.9406564584124654e-324 > 0); CHECK(2.2250738585072014e-308 == DBL_MIN); CHECK(FLT_MAX == 3.40282347e+38F);
    { char b[64]; sprintf(b, "%g %.3f %Lg %e", 0.1, 2.0 / 3, 1.5L, 12345.678); CHECK(!strcmp(b, "0.1 0.667 1.5 1.234568e+04")); }
    DONE();
}
