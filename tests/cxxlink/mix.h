// shared by both halves of the test: one is built by r++, the other by g++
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
