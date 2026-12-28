// _Complex and std::complex
#include <complex>
#include <stdio.h>
#include <cmath>
typedef std::complex<double> C; typedef std::complex<float> F; using namespace std::literals;
#ifdef __GLIBCXX__
#define REP(z) (z).__rep()
#else
constexpr _Complex double rep(C z) { _Complex double r = z.real(); __imag__ r = z.imag(); return r; }
constexpr _Complex float rep(F z) { _Complex float r = z.real(); __imag__ r = z.imag(); return r; }
#define REP(z) rep(z)
#endif
void p(const char *n, C z) { printf("%s %.10g %.10g\n", n, z.real(), z.imag()); }
void P(const char *n, _Complex double z) { p(n, C(__real__ z, __imag__ z)); }
constexpr C kc(3, 4); static_assert(kc.real() == 3 && kc == C(3, 4)); constexpr _Complex double kz = REP(kc) * REP(kc); static_assert(__imag__ kz == 24); static_assert(sizeof(_Complex float) == 8 && sizeof(__complex__ double) == 16);
int over(double) { return 1; } int over(_Complex double) { return 2; } int over(C) { return 3; } template <class T> int tm(T) { return 0; } template <> int tm(_Complex float) { return 7; }
_Complex double mix(int a, _Complex double z, _Complex float f, double d) { return z * d + a + __real__ f; }
int main() {
    C a(1, 2), b(-3, 0.5); F f(1.5f, -2); _Complex double z = {1, 2}, w; w = z * z + 1.0; __real__ z = 9; __imag__ z += 1;
    p("add", a + b); p("sub", a - b); p("mul", a * b); p("div", a / b); p("scale", 2.0 * a / 4.0); p("neg", -a); p("conj", std::conj(a)); P("w", w); P("z", z); P("not", ~z); P("mix", mix(1, z, REP(f), 2));
    a *= b; a += 1.0; a /= C(0, 1); a -= b; p("op", a); f *= 2; f += F(0, 1); p("float", f);
    p("exp", std::exp(b)); p("sqrt", std::sqrt(C(-3, 4))); p("pow", std::pow(b, 2.5)); p("log", std::log(b)); p("sin", std::sin(b)); p("tanh", std::tanh(b)); p("polar", std::polar(2.0, 1.25)); p("lit", 1.0 + 2.0i);
    printf("%.10g %.10g %.10g %g\n", std::abs(kc), std::norm(kc), std::arg(b), std::abs(f)); printf("%d %d %d %d %d\n", kc == 3.0, a != b, over(z), over(a), tm(REP(f)));
    p("inf", C(INFINITY, 1) * C(2, 3)); p("zero", C(1, 1) / C(0, 0)); printf("%g %g\n", __real__ 5.0, __imag__ 5.0);
}
