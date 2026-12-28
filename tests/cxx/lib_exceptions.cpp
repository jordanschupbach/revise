#include <stdexcept>
#include <vector>
#include <string>
#include <memory>
#include <exception>
#include <map>
#include <functional>
#include <cstdio>
#include <algorithm>
#include <new>
#include <cstring>
struct T {
    int id;
    static int live;
    T(int i) : id(i) { if (i == 7) throw std::runtime_error("seven"); live++; }
    T(const T &o) : id(o.id) { if (id == 13) throw std::logic_error("copy 13"); live++; }
    ~T() { live--; }
};
int T::live = 0;
struct my_error : std::exception { std::string s; my_error(std::string s) : s(s + "!") {} const char *what() const noexcept override { return s.c_str(); } };
static void deep(int n) { std::string s(50, 'x'); if (!n) throw my_error("deep " + s.substr(0, 3)); deep(n - 1); }
int quiet(int x) noexcept { try { if (x) throw x; } catch (int y) { return y * 2; } return 0; }
struct Guard { const char *n; ~Guard() { printf("guard %s %d\n", n, std::uncaught_exceptions()); } };
int ret(int k) { Guard g{"ret"}; try { if (k) throw k; return 1; } catch (int) { return 2; } }
struct Init { std::string a; T t; std::string b; Init(int k) try : a("aaaaaaaaaaaaaaaaaaaaaaaaaaaaa"), t(k), b("b") {} catch (std::exception &e) { printf("init: %s\n", e.what()); } };
template<class F> void run(const char *name, F f) {
    try { f(); printf("%s: fine\n", name); }
    catch (const std::out_of_range &) { printf("%s: out_of_range\n", name); }
    catch (const std::bad_alloc &) { printf("%s: bad_alloc\n", name); }
    catch (const std::exception &e) { const char *w = e.what(); printf("%s: %s\n", name, strncmp(w, "std::", 5) ? w : w + 5); } // libc++ writes std::bad_function_call
    catch (...) { printf("%s: unknown\n", name); }
}
int main() {
    run("at", [] { std::vector<int> v(3); v.at(5) = 1; });
    run("map", [] { std::map<std::string, int> m{{"a", 1}}; m.at("b"); });
    run("ctor", [] { std::vector<T> v; for (int i = 0; i < 10; i++) v.emplace_back(i); });
    printf("live %d\n", T::live);
    run("copy", [] { std::vector<T> v{T(1), T(2)}; std::vector<T> w; w.push_back(T(13)); });
    printf("live %d\n", T::live);
    run("deep", [] { deep(20); });
    run("func", [] { std::function<void()> f; f(); });
    run("init", [] { Init i(7); });
    run("alloc", [] { std::vector<char> v; v.reserve(v.max_size()); printf("%zu\n", v.capacity()); });
    run("sort", [] { std::vector<int> v{3, 1, 2}; std::sort(v.begin(), v.end(), [](int a, int b) { if (a == 2 || b == 2) throw 5; return a < b; }); });
    run("rethrow", [] { try { deep(0); } catch (std::exception &) { throw; } });
    std::exception_ptr p;
    try { throw my_error("kept"); } catch (...) { p = std::current_exception(); }
    run("ptr", [&] { std::rethrow_exception(p); });
    run("new", [] { std::unique_ptr<T> a(new T(1)); auto b = std::make_shared<T>(7); });
    printf("live %d quiet %d %d ret %d %d\n", T::live, quiet(0), quiet(4), ret(0), ret(3));
    try { try { throw std::runtime_error("inner"); } catch (...) { std::throw_with_nested(std::logic_error("outer")); } }
    catch (std::exception &e) { printf("%s\n", e.what()); try { std::rethrow_if_nested(e); } catch (std::exception &i) { printf("  %s\n", i.what()); } }
    struct A { virtual ~A() {} }; struct B { virtual ~B() {} }; struct C : A, B { int v = 6; }; struct D : virtual A {};
    try { throw C(); } catch (B &b) { printf("B %d\n", dynamic_cast<C &>(b).v); }
    try { throw D(); } catch (A &a) { printf("A %d\n", dynamic_cast<D *>(&a) != nullptr); }
    try { throw new C; } catch (A *a) { printf("A* %d\n", dynamic_cast<C *>(a)->v); delete a; }
    try { A a; dynamic_cast<C &>(a); } catch (std::bad_cast &) { printf("bad_cast\n"); }
    for (int i = 0; i < 3; i++) { Guard g{"loop"}; try { if (i == 1) continue; if (i == 2) break; } catch (int) {} printf("%d\n", i); }
}
