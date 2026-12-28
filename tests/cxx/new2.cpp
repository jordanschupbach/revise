// new and delete: cookies, lists, placement delete, ::delete, nothrow
#include <stdio.h>
#include <stdlib.h>
#include <new>
struct Tag { int n; };
void *operator new(size_t n, Tag t) { printf("new %d\n", t.n); return malloc(n); }
void operator delete(void *p, Tag t) { printf("delete %d\n", t.n); free(p); }
void *operator new[](size_t n, Tag t) { printf("new[] %zu %d\n", n, t.n); return malloc(n); }
void operator delete[](void *p, Tag t) { printf("delete[] %d\n", t.n); free(p); }
struct T { int i; T(int k = 0) : i(k) { if (k == 13) throw k; } ~T() { printf("~T%d ", i); } };
struct B { long b; B() : b(1) {} virtual ~B() { puts("~B"); } }; struct Pad { long p[3]; virtual ~Pad() {} };
struct D : Pad, B { ~D() { puts("~D"); } };
struct S { int i; static void *operator new[](size_t n) { printf("S %zu\n", n); return malloc(n); } static void operator delete[](void *p, size_t n) { printf("S- %zu\n", n); free(p); } };
struct NoD { NoD() {} ~NoD() = delete; };
struct R { int a, b; R() : a(0), b(1) {} R(int x, int y) : a(x), b(y) {} };
typedef T T3[3];
int f(int &x) { return ++x; }
struct Fail { static void *operator new[](size_t, const std::nothrow_t &) noexcept { return 0; } static void operator delete[](void *) {} ~Fail() {} };
int main() {
    int k = 0;
    try { new (Tag{f(k)}) T(13); } catch (int e) { printf("caught %d k=%d\n", e, k); }
    try { new (Tag{5}) T[3]{1, 13, 2}; } catch (int e) { printf("caught %d\n", e); }
    T *t = new T3; delete[] t; puts("");
    T3 *t3 = new T3[2]; delete[] t3; puts("");
    S *s = new S[4]; delete[] s;
    B *b = new D; ::delete b;
    unsigned char *c = new unsigned char[]{0, 127, 128, 255}; printf("%d %d %d\n", c[1], c[2], c[3]); delete[] c;
    int x = 41; R *r = new R[4]{R(f(x), 43)}; printf("%d %d %d %d\n", r[0].a, r[0].b, r[3].a, r[3].b); delete[] r;
    printf("%d\n", (new (std::nothrow) Fail[3]) == 0);
    volatile int neg = -1; try { new int[neg]; } catch (std::bad_alloc &) { puts("bad length"); }
}
