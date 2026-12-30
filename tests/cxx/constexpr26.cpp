/* flags: -std=c++26 */
#include <cstdio>
#include <exception>
#include <memory>
#include <new>
/* what a constant expression may do since C++26, compared with the same at run time */
struct E { int code; constexpr E(int c) : code(c) {} constexpr virtual ~E() {} constexpr virtual int get() const { return code; } };
struct F : E { constexpr F(int c) : E(c) {} constexpr int get() const override { return code * 2; } };
struct Count { int *n; constexpr Count(int *p) : n(p) { ++*n; } constexpr ~Count() { --*n; } };

constexpr int risky(int i) {
    if (i == 1) throw 1;
    if (i == 2) throw E(20);
    if (i == 3) throw F(30);
    if (i == 4) throw "text";
    return 0;
}
constexpr int test(int i) {
    int alive = 0, r = 0;
    try {
        Count c(&alive);
        try { r = risky(i); } catch (const char *s) { r = s[0]; throw; }
    } catch (int v) { r = v; } catch (const E &e) { r = e.get(); } catch (...) { r += 1000; }
    return alive ? -1 : r;
}
constexpr int nested() {
    std::exception_ptr p;
    try { throw F(4); } catch (...) { p = std::current_exception(); }
    try { std::rethrow_exception(p); } catch (E &e) { return e.get(); }
    return 0;
}

/* virtual bases, dynamic_cast, placement new, void pointers */
struct V { int v = 1; constexpr virtual ~V() {} };
struct A : virtual V { int a = 2; };
struct B : virtual V { int b = 3; };
struct C : A, B { int c = 4; constexpr C() { v = 5; } };
constexpr int cross() {
    C c;
    A *a = &c;
    B *b = dynamic_cast<B *>(a);
    V *v = b;
    try { (void)dynamic_cast<F &>(*static_cast<E *>(std::make_unique<E>(1).get())); } catch (std::bad_cast &) { return b->b * 10 + v->v; }
    return 0;
}
constexpr int place() {
    union { int i; double d; };
    void *p = new (&i) int(6);
    return *static_cast<int *>(p);
}
static_assert(test(0) == 0 && test(1) == 1 && test(2) == 20 && test(3) == 60 && test(4) == 1000 + 't');
static_assert(cross() == 35 && place() == 6);

int main() {
    volatile int n = 5;
    for (int i = 0; i < n; i++) std::printf("%d\n", test(i));
    std::printf("%d %d %d\n", nested(), cross(), place());
}
