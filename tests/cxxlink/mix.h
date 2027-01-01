// shared by both halves of the test: one is built by r++, the other by g++
#include <stdarg.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <stdexcept>
#include <functional>
#include <typeinfo>
struct Small { int a; char b; }; struct Pair { long a, b; }; struct Mixed { double d; int i; }; struct Two { double x, y; }; struct Big { long v[5]; };
struct NonTriv { int i; NonTriv(int k); NonTriv(const NonTriv &); ~NonTriv(); };
struct Empty {};
#ifdef __MINGW32__
#define PER_THREAD /* g++ makes these with calls there, r++ and clang++ with what Windows has: they don't mix */
#else
#define PER_THREAD thread_local
#endif
struct Base { int b = 1; virtual ~Base(); virtual int id() const; virtual Base *self() { return this; } };
struct Other { int o = 2; virtual ~Other() {} virtual int other() { return o; } };
struct Diamond : virtual Base { int d = 3; int id() const override; };
struct Left : virtual Base { int l = 4; }; struct Bottom : Diamond, Left, Other { int z = 5; int id() const override; Bottom *self() override; int other() override; };
struct Err : std::runtime_error { int code; Err(int c) : std::runtime_error("mixed error"), code(c) {} };
inline int counter() { static int n = 0; return ++n; }
inline int shared = 7;
template <class T> struct Holder { static int n; T v; Holder(T t) : v(t) { n++; } T get() const { return v; } }; template <class T> int Holder<T>::n = 0;
namespace deep { enum class Color : unsigned char { red, green = 200 }; template <class T, int N> int tmpl(T (&)[N], Color); extern template int tmpl(int (&)[3], Color); }
struct First { virtual int one() { return 1; } virtual int two() { return 2; } int three() { return 3; } }; using Method = int (First::*)();
// defined in lib.cpp
Method pick(int); int use(Method, First &);
Small small(Small, int); Pair pair(Pair, Empty, long); Mixed mixed(Mixed, float); Two two(Two, Two); Big big(Big, int); NonTriv nontriv(NonTriv, const NonTriv &);
int many(int, double, Pair, Small, long, long, long, Mixed, Big, NonTriv, float, ...);
Base *make(int); void fail(int); int guarded(std::function<void()>); void rethrow(std::exception_ptr);
std::string join(const std::vector<std::string> &, char); std::map<std::string, int> count(const std::string &); std::unique_ptr<Base> uniq(); std::shared_ptr<int> sh(int);
int Base::*member(); int (Bottom::*method())(); int call(int (*)(int), int); long double ld(long double, bool, wchar_t, unsigned char); Base &ref(Base &&); extern PER_THREAD int tls; extern PER_THREAD std::string tlss; extern const std::type_info &errinfo; int libcount();
template <class T> struct Spec { int f() { return 1; } static int s; }; template <class T> int Spec<T>::s = 1;
template <> int Spec<int>::f(); template <> int Spec<int>::s; /* lib.cpp has these */
int spec();
namespace vec { // vectors as arguments and results (not of 32 or 4 bytes: g++ and clang++ disagree there)
template <class T, int N> using Vec __attribute__((vector_size(N))) = T;
typedef Vec<float, 16> F4; typedef Vec<int, 16> I4; typedef Vec<double, 16> D2; typedef Vec<float, 8> F2; typedef Vec<short, 8> S4;
struct One { F4 v; }; struct Two { F4 a, b; }; struct Mixed { I4 v; int n; }; struct Small { F2 v; }; struct Pair { F2 a, b; }; struct Derived : One { };
#ifdef __APPLE__ /* clang++ -O2 passes a One to "..." at an address where its va_arg does not look */
typedef F4 Dots; inline float second(F4 v) { return v[1]; } inline Dots dots(F4 v) { return v; }
#else
typedef One Dots; inline float second(One o) { return o.v[1]; } inline Dots dots(F4 v) { return {v}; }
#endif
struct Both { F2 a; int b; };
struct Acc { D2 sum; Acc(D2 s) : sum(s) {} virtual Acc add(D2 x) const; virtual ~Acc() {} };
F4 v1(F4 a, I4 b, float c); F2 v2(F2 a, S4 b); One v3(One a, int n, Derived d); Two v4(Two a, F4 b); Mixed v5(Mixed m); Small v6(Small s, Pair p); Both v8(Both b);
F4 v9(F4 a, F4 b, F4 c, F4 d, F4 e, F4 f, F4 g, F4 h, F4 i, int k, F4 j); S4 v10(int n, S4 a, long long b, S4 c); Pair v11(Pair p, One o); float v12(int n, ...);
}
// Closures and local classes in inline functions: every file must give the same
// ones the same name, and different ones different names, whatever it uses.
struct Local {
    std::string out;
    template <class T> int run(T f, int x) { return f(x); }
    int one() { struct O { Local *l; ~O() { l->out += "one "; } } o{this}; return run([](int x) { return x + 1; }, 10); }
    int two() { struct O { Local *l; ~O() { l->out += "two "; } } o{this}; { struct O { Local *l; ~O() { l->out += "inner "; } } p{this}; } return run([](int x) { return x + 2; }, 20) + run([](int x) { return x * 3; }, 1) + run([](double x) { return int(x * 4); }, 1); }
    int a = [](int x) { return x + 100; }(1), b = [](int x) { return x + 200; }(1);
};
inline int nested(int k) { return Local().run([k](int x) { return Local().run([x](int y) { return y * 2 + x; }, k); }, 5); }
inline auto closure = [](int x) { return x + 7; };
std::string locals();
