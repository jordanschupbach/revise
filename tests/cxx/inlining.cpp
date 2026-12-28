// what the optimizer must keep right when it copies functions into each other
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

struct Log { const char *n; explicit Log(const char *n) : n(n) { std::printf("+%s ", n); } ~Log() { std::printf("-%s ", n); } };
struct A { int v; }; struct B : A { double d; };

// handlers of several types, in functions that end up in one
static int thrower(int k) { Log l("t"); if (k == 1) throw 1; if (k == 2) throw 2.5; if (k == 3) throw B(); if (k == 4) throw "s"; return k; }
static int inner(int k) { Log l("i"); try { return thrower(k); } catch (int i) { return 100 + i; } }
static int middle(int k) { Log l("m"); try { Log n("n"); return inner(k); } catch (double d) { return 200 + (int)d; } catch (const char *) { throw; } }
static int outer(int k) { try { return middle(k); } catch (A &) { return 300; } catch (...) { return 400; } }

// a constructor that fails half way, and rethrowing from a handler
struct Parts { Log a, b; Parts(int k) : a("a"), b("b") { if (k) throw k; } };
static int parts(int k) { try { Parts p(k); return 0; } catch (int e) { try { Log l("h"); throw; } catch (int f) { return e + f; } } }

// arguments and results of all shapes
struct Big { long a[5]; }; struct Pair { int a; float b; }; struct Odd { char c[5]; }; struct Mixed { double d; char c; };
static Big big(Big b, int i, Odd o) { b.a[i] += o.c[i]; return b; }
static Pair flip(Pair p) { return Pair{(int)p.b, (float)p.a}; }
static Odd odd(Odd o) { for (char &c : o.c) c++; return o; }
static Mixed mix(Mixed m, long double l, bool b, short s) { m.d += (double)l + s; m.c = b ? 'y' : 'n'; return m; }
static double many(int a, double b, int c, double d, int e, float f, int g, int h, int i, char j, short k, bool l) { return a + b * c + d * e + f * g + h * i + j * k + l; }

// variables that a lambda or an iterator refers to
template <class F> static void times(int n, F f) { for (int i = 0; i < n; i++) f(i); }
template <class T> static T sum(const std::vector<T> &v) { T t = T(); for (const T &x : v) t += x; return t; }

// what must stay alive until the exception is handled
static std::string text(int k) { std::string s(40, 'x'); if (k) throw s + "!"; return s; }
static size_t texts(int k) { try { std::unique_ptr<int> p(new int(k)); return text(*p).size(); } catch (const std::string &s) { return 1000 + s.size(); } }

static int recursive(int n) { Log *l = nullptr; if (n == 0) throw n; try { return recursive(n - 1); } catch (int k) { if (n < 3) throw k + 1; return k + (l != nullptr); } }
static int plain(int k) { if (k > 3) throw k; return k; }
static void quiet(int k) noexcept { std::printf("quiet %d\n", plain(k)); }

int main() {
    for (int k = 0; k < 5; k++) std::printf("= %d\n", outer(k));
    for (int k = 0; k < 8; k += 7) std::printf("= %d\n", parts(k));
    Big b = big(big(Big{{1, 2, 3, 4, 5}}, 2, Odd{{1, 2, 3, 4, 5}}), 4, odd(Odd{{1, 2, 3, 4, 5}}));
    Pair p = flip(flip(Pair{3, 4.5f})); Mixed m = mix(mix(Mixed{1, 0}, 2.5L, true, -1), 1, false, 3);
    std::printf("%ld %ld %d %g %g %c %g\n", b.a[2], b.a[4], p.a, p.b, m.d, m.c, many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, true));
    int s = 0, k = 3; times(5, [&](int i) { times(i, [&, i](int j) { s += i * j + k; }); k++; });
    std::vector<int> v; times(100, [&](int i) { v.push_back(i * i); });
    std::printf("%d %d %d\n", s, k, sum(v));
    std::printf("%zu %zu %d\n", texts(0), texts(1), recursive(6));
    std::set_terminate([] { std::puts("terminate"); std::fflush(stdout); std::_Exit(0); });
    quiet(0); quiet(4);
    std::puts("not here");
}
