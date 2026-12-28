// using directives in blocks and namespaces; member classes read only when used
#include <stdio.h>
#include <vector>
namespace lib { int f(long) { return 1; } int g(int) { return 2; } template <class T> int is(T) { return 3; } namespace deep { int h() { return 4; } } using namespace deep; typedef int rr; }
namespace app { int g(long) { return 20; } typedef long long rr;
int in() { using namespace lib; return f(1) * 100 + g(1); } // app::g hides lib::g
int f(int) { return 10; }
int out() { return f(1); }
template <class T> int is(T) { return 30; } int isn() { return is(3); }
int inner() { int n = 0; { using namespace lib; n = h(); } { using namespace lib::deep; n += h(); } auto l = [] { using namespace lib; return h(); }; return n + l(); }
template <class T> int tp(T x) { using namespace lib; return h() + (int)x; }
}
using namespace lib;
int h2() { return h() + g(1); }
template <class T> struct V { union S { S() {} ~S() {} T t; }; struct N { T a, b; int sum(); static int count; struct M { T z; }; }; enum E { x = 5 }; S *s; N *n; int use() { N v = {1, 2}; typename N::M m = {4}; return v.sum() + m.z + N::count; } struct Bad { typename T::nothing q; }; };
template <class T> int V<T>::N::sum() { return a * 10 + b; } template <class T> int V<T>::N::count = 7;
struct J { std::vector<J> v; V<J> *w; static_assert(sizeof(V<J>) == 16, ""); int n; };
int main() { J j; j.n = V<int>().use(); printf("%d %d %d %d %d %d %d\n", app::in(), app::out(), app::isn(), app::inner(), app::tp(1), h2(), j.n); app::rr r = 1; printf("%d\n", (int)sizeof r); }
