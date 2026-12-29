// flags: -std=c++20
/* Coroutines: generators, tasks that wait for each other, symmetric transfer. */
#include <coroutine>
#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>
#include <stdexcept>
struct T { int n; T(int n) : n(n) { printf("T%d ", n); } T(const T &o) : n(o.n) { printf("c%d ", n); } T(T &&o) : n(o.n) { o.n = -o.n; printf("m%d ", n); } ~T() { printf("~%d ", n); } };
template<class V> struct Gen {
  struct promise_type {
    V v; std::exception_ptr e;
    Gen get_return_object() { return Gen{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    std::suspend_always yield_value(V x) { v = std::move(x); return {}; }
    void return_void() {}
    void unhandled_exception() { e = std::current_exception(); }
  };
  std::coroutine_handle<promise_type> h;
  explicit Gen(std::coroutine_handle<promise_type> h) : h(h) {}
  Gen(Gen &&o) : h(std::exchange(o.h, nullptr)) {}
  ~Gen() { if (h) h.destroy(); }
  bool next() { h.resume(); if (h.promise().e) std::rethrow_exception(std::exchange(h.promise().e, nullptr)); return !h.done(); }
  V &value() { return h.promise().v; }
};
Gen<int> range(int a, int b) { for (int i = a; i < b; i++) co_yield i; }
Gen<std::string> words(std::string s, T t) {
  std::string w; T loc(7);
  for (char c : s) { if (c == ' ') { co_yield w; w.clear(); } else w += c; }
  co_yield w + std::to_string(t.n + loc.n);
}
Gen<int> thrower(int n) { T a(1); for (int i = 0; ; i++) { T b(10 + i); if (i == n) throw std::runtime_error("boom"); co_yield i; } }
template<class T> struct Task {
  struct promise_type {
    T v{}; std::exception_ptr e; std::coroutine_handle<> cont;
    Task get_return_object() { return Task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_always initial_suspend() noexcept { return {}; }
    struct Fin { bool await_ready() noexcept { return false; }
      std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { auto c = h.promise().cont; return c ? c : std::noop_coroutine(); }
      void await_resume() noexcept {} };
    Fin final_suspend() noexcept { return {}; }
    void return_value(T x) { v = std::move(x); }
    void unhandled_exception() { e = std::current_exception(); }
  };
  std::coroutine_handle<promise_type> h;
  explicit Task(std::coroutine_handle<promise_type> h) : h(h) {}
  Task(Task &&o) : h(std::exchange(o.h, nullptr)) {}
  ~Task() { if (h) h.destroy(); }
  bool await_ready() { return false; }
  std::coroutine_handle<> await_suspend(std::coroutine_handle<> c) { h.promise().cont = c; return h; }
  T await_resume() { if (h.promise().e) std::rethrow_exception(h.promise().e); return std::move(h.promise().v); }
  T run() { h.resume(); return await_resume(); }
};
Task<int> leaf(int n) { if (n == 13) throw std::runtime_error("unlucky"); co_return n * 2; }
Task<long> sum(int n) { long s = 0; for (int i = 0; i < n; i++) s += co_await leaf(i % 10); co_return s; }
Task<std::string> guard(int n) {
  std::string r = "start";
  try { T t(3); r += std::to_string(co_await leaf(n) + co_await leaf(1)); } catch (std::exception &e) { r += e.what(); }
  co_return r + "!";
}
struct Obj { int k; Task<int> get(int x) { co_return k + x + co_await leaf(k); } Task<int> cget(int x) const { co_return k * x; } };
struct Num { int x; auto operator co_await() const { struct A { int x; bool await_ready() { return true; } void await_suspend(std::coroutine_handle<>) {} int await_resume() { return x + 1; } }; return A{x}; } };
Task<int> nums() { int a = co_await Num{4}; double d = 1.5; d += co_await Num{5}; co_return a + (int)(d * 10); }
template<class... A> Task<int> many(A... a) { int s = 0; ((s += co_await leaf(a)), ...); co_return s; }
int main() {
  for (auto g = range(2, 6); g.next();) printf("%d ", g.value()); puts("");
  { auto g = words("the quick brown", T(5)); while (g.next()) printf("[%s] ", g.value().c_str()); } puts("");
  { auto g = words("left early", T(6)); g.next(); printf("[%s] ", g.value().c_str()); } puts("");
  { auto g = thrower(2); try { while (g.next()) printf("<%d> ", g.value()); } catch (std::exception &e) { printf("%s ", e.what()); } } puts("");
  printf("%ld\n", sum(20000).run());
  printf("%s %s\n", guard(4).run().c_str(), guard(13).run().c_str());
  Obj o{20}; printf("%d %d\n", o.get(3).run(), o.cget(4).run());
  printf("%d %d\n", nums().run(), many(1, 2, 3).run());
  auto lam = [k = 100](int n) -> Gen<int> { for (int i = 0; i < n; i++) co_yield k + i; };
  { auto g = lam(3); while (g.next()) printf("%d ", g.value()); } puts("");
}
