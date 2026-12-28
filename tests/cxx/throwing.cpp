// destructors that throw, clean-ups, over-aligned objects, order of destruction
#include <stdio.h>
#include <stdint.h>
int live, boom;
struct T { int i; T(int k = 0) : i(k) { ++live; } T(const T &o) : i(o.i) { ++live; } ~T() noexcept(false) { --live; if (boom && i == boom) { int b = boom; boom = 0; throw b; } } };
struct Ok { int i; Ok(int k) : i(k) { ++live; } Ok(const Ok &o) : i(o.i) { ++live; } ~Ok() { --live; } };
struct Two { T a; Ok b; T c; Two() : a(1), b(2), c(3) {} };
struct Der : T { Ok o; Der() : T(5), o(6) {} };
Ok make(int k) { T t(k); return Ok(k); }
int use(const T &, const T &) { return 1; }
template <class F> void run(const char *n, int b, F f) { boom = b; int r = 0; try { f(); } catch (int e) { r = e; } boom = 0; printf("%s: %d live %d\n", n, r, live); live = 0; }
struct alignas(64) Wide { char c[70]; Wide() { c[0] = 1; } ~Wide() { printf("wide %d ", (int)((uintptr_t)this & 63)); } };
Wide wide() { return Wide(); }
int checkal(const void *p, int n) { return ((uintptr_t)p & (uintptr_t)(n - 1)) == 0; }
void clean(int *p) { printf("clean %d\n", *p); }
int cleanup(int n) { int a __attribute__((cleanup(clean))) = n; if (n > 1) return n; { int b __attribute__((cleanup(clean))) = 10; n++; } return n; }
struct Ex { int n; Ex(int k) : n(k) { printf("E%d ", k); } Ex(const Ex &o) : n(o.n + 100) { printf("Ec%d ", n); } ~Ex() { printf("~E%d ", n); } };
int main() {
    run("local", 1, [] { T a(1); Ok b(2); });
    run("array", 2, [] { T a[4] = {0, 1, 2, 3}; });
    run("members", 3, [] { Two t; });
    run("members2", 1, [] { Two t; });
    run("base", 5, [] { Der d; });
    run("temps", 1, [] { use(T(1), T(2)); });
    run("return", 7, [] { Ok o = make(7); });
    run("delete", 4, [] { T *t = new T(4); delete t; });
    run("delete[]", 2, [] { T *t = new T[3]{1, 2, 3}; delete[] t; });
    run("none", 9, [] { Two t; Der d; });
    { Wide w, v[2]; Wide x = wide(); alignas(128) int y[3] = {1, 2, 3}; printf("%d%d%d%d %d\n", checkal(&w, 64), checkal(&v[1], 64), checkal(&x, 64), checkal(y, 128), y[0] + y[2]); }
    puts(""); { Wide *w = new Wide[2]; printf("%d ", checkal(w, 64)); delete[] w; puts(""); }
    printf("%d\n", cleanup(1)); printf("%d\n", cleanup(5));
    try { Ex e(1); throw e; } catch (Ex x) { printf("got %d ", x.n); } puts("");
    try { try { throw Ex(2); } catch (Ex &x) { x.n = 3; throw; } } catch (Ex &x) { printf("got %d ", x.n); } puts("");
    try { try { throw 1; } catch (...) { throw Ex(4); } } catch (const Ex &x) { printf("got %d ", x.n); } puts("");
}
