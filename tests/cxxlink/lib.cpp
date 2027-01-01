#include "mix.h"
static int alive;
NonTriv::NonTriv(int k) : i(k) { alive++; } NonTriv::NonTriv(const NonTriv &o) : i(o.i + 100) { alive++; } NonTriv::~NonTriv() { alive--; }
Base::~Base() { printf("~Base "); } int Base::id() const { return b; } int Diamond::id() const { return d * 10 + b; }
int Bottom::id() const { return z * 100 + l * 10 + d; } Bottom *Bottom::self() { return this; } int Bottom::other() { return o + z; }
Small small(Small s, int k) { s.a += k; s.b++; return s; } Pair pair(Pair p, Empty, long k) { return Pair{p.b + k, p.a}; } Mixed mixed(Mixed m, float f) { return Mixed{m.d * f, m.i + 1}; }
Two two(Two a, Two b) { return Two{a.x + b.y, a.y - b.x}; } Big big(Big b, int k) { for (auto &v : b.v) v += k; return b; } NonTriv nontriv(NonTriv a, const NonTriv &b) { return NonTriv(a.i + b.i); }
int many(int a, double b, Pair c, Small d, long e, long f, long g, Mixed h, Big i, NonTriv j, float k, ...) { __builtin_va_list ap; __builtin_va_start(ap, k); int r = __builtin_va_arg(ap, int); double s = __builtin_va_arg(ap, double); __builtin_va_end(ap); return (int)(a + b + c.a + c.b + d.a + d.b + e + f + g + h.d + h.i + i.v[4] + j.i + k + r + s); }
Base *make(int k) { switch (k) { case 0: return new Base; case 1: return new Diamond; default: return new Bottom; } }
void fail(int k) { NonTriv n(k); if (k == 1) throw Err(42); if (k == 2) throw 7; if (k == 3) throw std::string("text"); if (k == 4) throw new Bottom; throw Bottom(); }
template <> int Spec<int>::f() { return 2; } template <> int Spec<int>::s = 3; int spec() { return Spec<int>().f() * 100 + Spec<char>().f() * 10 + Spec<char>::s; }
int guarded(std::function<void()> f) { NonTriv n(1); try { f(); return 0; } catch (const Err &e) { return e.code; } catch (int i) { return i; } catch (Base &b) { return b.id(); } }
void rethrow(std::exception_ptr p) { std::rethrow_exception(p); }
std::string join(const std::vector<std::string> &v, char c) { std::string r; for (auto &s : v) { if (!r.empty()) r += c; r += s; } return r; }
std::map<std::string, int> count(const std::string &s) { std::map<std::string, int> m; for (char c : s) m[std::string(1, c)]++; return m; }
std::unique_ptr<Base> uniq() { return std::make_unique<Bottom>(); } std::shared_ptr<int> sh(int k) { return std::shared_ptr<int>(new int(k), [](int *p) { printf("del %d ", *p); delete p; }); }
int Base::*member() { return &Base::b; } int (Bottom::*method())() { return &Bottom::other; } int call(int (*f)(int), int k) { return f(k) + 1; }
long double ld(long double x, bool b, wchar_t w, unsigned char c) { return x * 2 + b + w + c; } Base &ref(Base &&b) { b.b = 77; return b; }
PER_THREAD int tls = 5; PER_THREAD std::string tlss = "thread"; const std::type_info &errinfo = typeid(Err);
namespace deep { template <class T, int N> int tmpl(T (&a)[N], Color c) { return a[N - 1] + (int)c; } template int tmpl(int (&)[3], Color); }
Method pick(int k) { return k == 1 ? &First::one : k == 2 ? &First::two : k == 3 ? &First::three : nullptr; } int use(Method m, First &f) { return m ? (f.*m)() * 10 : m == nullptr; }
int libcount() { Holder<int> h(1); shared++; return counter() * 1000 + Holder<int>::n * 10 + alive; }
namespace vec {
Acc Acc::add(D2 x) const { return Acc(sum + x); }
F4 v1(F4 a, I4 b, float c) { return a * c + __builtin_convertvector(b, F4); }
F2 v2(F2 a, S4 b) { a[0] += b[0]; a[1] += b[3]; return a; }
One v3(One a, int n, Derived d) { a.v = a.v * float(n) - d.v; return a; }
Two v4(Two a, F4 b) { return {a.b + b, a.a - b}; }
Mixed v5(Mixed m) { m.v += m.n; m.n++; return m; }
Small v6(Small s, Pair p) { s.v += p.a * p.b; return s; }
Both v8(Both b) { b.a += float(b.b); b.b = -b.b; return b; }
F4 v9(F4 a, F4 b, F4 c, F4 d, F4 e, F4 f, F4 g, F4 h, F4 i, int k, F4 j) { return a + b * 2.f + c + d + e + f + g + h * 3.f + i * float(k) - j; }
S4 v10(int n, S4 a, long long b, S4 c) { return a * short(n) + c * short(b); }
Pair v11(Pair p, One o) { p.a[1] += o.v[2]; p.b[0] -= o.v[3]; return p; }
float v12(int n, ...) { va_list ap; float r = 0; va_start(ap, n); for (int i = 0; i < n; i++) { F4 v = va_arg(ap, F4); double d = va_arg(ap, double); Dots o = va_arg(ap, Dots); r = r * 2 + v[0] + v[3] * float(d) + second(o); } va_end(ap); return r; }
}
static int before() { return Local().run([](int x) { return x - 1; }, 0); } // main.cpp has no such closure
static auto same = [](int x) { return x + 1000; };
std::string locals() { Local l; std::string s = std::to_string(before() + l.two()) + " " + std::to_string(l.b) + " " + std::to_string(nested(3)) + " " + std::to_string(closure(1) + same(1)); return s + " " + l.out; }
