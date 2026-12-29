// flags: -std=c++20
/* Coroutines: the order of everything that is constructed and destroyed, also when any step throws. */
#include <coroutine>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <new>
#include <string>
#include <map>
#include <stdexcept>
struct L { const char *s; int n; L(const char *s, int n = 0) : s(s), n(n) { printf("+%s%d ", s, n); } L(const L &o) : s(o.s), n(o.n + 1) { printf("copy%s%d ", s, n); } L(L &&o) : s(o.s), n(o.n + 10) { printf("move%s%d ", s, n); } ~L() { printf("-%s%d ", s, n); } };
int failat = 0; int step;
void maybe(int k) { if (failat == k) { printf("throw%d ", k); throw k; } }
struct Job {
  struct promise_type {
    L l{"prom"}; int val = 0;
    promise_type() { printf("P() "); maybe(1); }
    promise_type(int a, L &b, const std::string &c) { printf("P(%d,%s,%s) ", a, b.s, c.c_str()); maybe(1); }
    static void *operator new(size_t n) { printf("new "); return malloc(n); }
    static void operator delete(void *p, size_t n) { printf("delete "); free(p); }
    Job get_return_object() { maybe(2); return Job{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    auto initial_suspend() { maybe(3); struct A { L l{"init"}; bool await_ready() { return true; } void await_suspend(std::coroutine_handle<>) {} void await_resume() { maybe(4); } }; return A{}; }
    std::suspend_always final_suspend() noexcept { printf("final "); return {}; }
    void unhandled_exception() { printf("unhandled "); if (failat == 6) throw; try { throw; } catch (int i) { printf("int%d ", i); } catch (...) { printf("other "); } }
    void return_void() { printf("rv "); }
    auto yield_value(int v) { val = v; return std::suspend_always{}; }
    template<class T> T &&await_transform(T &&t) { return static_cast<T &&>(t); }
  };
  std::coroutine_handle<promise_type> h;
  Job(std::coroutine_handle<promise_type> h) : h(h) { printf("Job "); }
  Job(Job &&o) : h(o.h) { o.h = nullptr; }
  ~Job() { printf("~Job "); if (h) h.destroy(); }
};
struct Sus { int mode; L l{"aw"}; bool await_ready() { return mode == 0; } bool await_suspend(std::coroutine_handle<>) { return mode == 1; } L await_resume() { maybe(7); return L("res", mode); } };
Job job(int a, L b, std::string c) {
  L x("x");
  maybe(5);
  co_yield a;
  if (a > 1) { L y("y"); (void)co_await Sus{a - 2}; co_yield 77; }
  bool t = a > 2 && (co_await Sus{0}).n == 0;
  int q = t ? (co_await Sus{1}, 5) : (co_await Sus{2}).n + L("tmp", 4).n;
  printf("q%d ", q);
  if (a == 6 || failat == 6) throw 99;
  for (int i = 0; i < 3; i++) { L z("z", i); if (i == 1) continue; co_yield i * 10; if (a == 4) co_return; }
}
void run(int a, int lim) {
  try { L b("b", 100); Job j = job(a, b, "str"); printf("| "); for (int i = 0; i < lim && !j.h.done(); i++) { printf("v%d ", j.h.promise().val); j.h.resume(); } printf("done=%d ", j.h.done()); }
  catch (int e) { printf("caught%d ", e); }
  puts("");
}
struct NT { struct promise_type { static NT get_return_object_on_allocation_failure() { return {-1}; } static void *operator new(size_t, const std::nothrow_t &) noexcept { return nullptr; }
  static void *operator new(size_t n) noexcept { return failat ? nullptr : malloc(n); } static void operator delete(void *p) { free(p); } NT get_return_object() { return {1}; } std::suspend_never initial_suspend() { return {}; } std::suspend_never final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() {} }; int ok; };
NT nt() { printf("body "); co_return; }
struct Args { struct promise_type { static void *operator new(size_t n, int a, char b) { printf("new(%d,%c) ", a, b); return malloc(n); } static void operator delete(void *p) { printf("del "); free(p); } void get_return_object() {} std::suspend_never initial_suspend() { return {}; } std::suspend_never final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() {} }; };
template<> struct std::coroutine_traits<void, int, char> { using promise_type = Args::promise_type; };
void fire(int a, char b) { double d = a * 1.5; long double ld = d + 1; float f = 2; co_await std::suspend_never{}; printf("%g %Lg %g %c ", d, ld, f, b); }
struct Loop { struct promise_type { std::coroutine_handle<> next; Loop get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; } std::suspend_always initial_suspend() { return {}; } std::suspend_always final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() { std::terminate(); } }; std::coroutine_handle<promise_type> h; };
struct To { std::coroutine_handle<> &h; bool await_ready() { return false; } std::coroutine_handle<> await_suspend(std::coroutine_handle<>) { return h; } void await_resume() {} };
std::coroutine_handle<> ha, hb; long cnt;
Loop ping(int n) { for (int i = 0; i < n; i++) { cnt++; co_await To{hb}; } }
Loop pong() { for (;;) { cnt += 2; co_await To{ha}; } }
template<class T> Job tj(T t, auto u) { L k("k"); [&] { printf("%d%d ", (int)t, (int)u); }(); switch ((int)t) { case 1: co_yield 1; case 2: { L s("s"); co_yield 2; break; } default: co_yield 3; } }
struct B { virtual Job v(int n) = 0; int z = 9; }; struct D : B { std::unique_ptr<int> up{new int(5)}; Job v(int n) override { std::map<int, std::string> m{{1, "one"}, {2, "two"}}; for (auto &[a, b] : m) { co_yield a * n + *up + z; printf("%s ", b.c_str()); } } static Job st(std::unique_ptr<int> p, int &r) { r++; co_yield *p; r++; } };
int main() {
  for (int a = 0; a < 7; a++) run(a, 100);
  for (int a = 2; a < 5; a++) for (int l = 0; l < 7; l++) run(a, l);
  for (failat = 1; failat < 8; failat++) { run(1, 9); run(3, 9); }
  failat = 0; printf("%d ", nt().ok); failat = 1; printf("%d\n", nt().ok); failat = 0;
  fire(3, 'q'); puts("");
  Loop a = ping(1000), b = pong(); ha = a.h; hb = b.h; a.h.resume(); printf("%ld %d\n", cnt, a.h.done()); a.h.destroy(); b.h.destroy();
  for (int i = 1; i < 4; i++) { auto j = tj((short)i, 'a'); while (!j.h.done()) { printf("<%d> ", j.h.promise().val); j.h.resume(); } } puts("");
  D d; B &bb = d; { auto j = bb.v(3); while (!j.h.done()) { printf("<%d> ", j.h.promise().val); j.h.resume(); } } puts("");
  int r = 0; { auto j = D::st(std::make_unique<int>(42), r); printf("%d %d ", j.h.promise().val, r); j.h.resume(); printf("%d ", r); } puts("");
}
