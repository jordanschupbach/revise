// thread_local variables with constructors and destructors
/* skip-run: thread-local variables do not work from memory */
#include <stdio.h>
#include <thread>
struct A { int i; A(int k) : i(k) { printf("+%d ", k); } ~A() { printf("-%d ", i); } };
thread_local A a(1);
static thread_local A b(a.i + 1);
struct S { static thread_local A m; };
thread_local A S::m(7);
inline thread_local int n = [] { return 5; }();
int fn() { thread_local A l(20); return ++l.i; }
int main() {
    printf("main ");
    printf("%d\n", b.i + S::m.i); printf("%d\n", n);
    std::thread([] { printf("%d ", a.i++); fn(); printf("%d\n", fn()); }).join(); puts("");
    printf("%d %d\n", a.i, fn());
}
