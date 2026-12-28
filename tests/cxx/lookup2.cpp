// names: two-phase lookup, using-declarations, lambdas, labels, attributes
#include <stdio.h>
int g(double) { return 1; }
template <class T> struct Base { int v = 5; int h() { return 2; } typedef int type; };
int v = 9; int h() { return 3; }
template <class T> struct Der : Base<T> { int a() { return v; } int b() { return this->v; } int c() { return h(); } int d() { return Base<T>::h(); } int e() { return g(1); } int f(T t) { return adl(t); } };
int g(int) { return 7; }
struct N {}; int adl(N) { return 11; }
struct B1 { int f(int) { return 1; } int f(double) { return 2; } virtual int w() { return 1; } }; struct B2 { int f(const char *) { return 3; } int m = 4; };
struct D : B1, B2 { using B1::f; using B2::f; int f(double) { return 9; } int w() override { return 2; } int r() { return B1::w() * 10 + w(); } };
struct L { int x; L(int k) : x(k) {} operator int() const { return x; } template <class T> explicit operator T *() const { return nullptr; } };
struct Inh : L { using L::L; int y = 8; }; struct IT { int n; template <class T> IT(T t) : n((int)sizeof t) {} }; struct Inh2 : IT { using IT::IT; };
template <class... T> int sum(T... t) { return (0 + ... + t); }
template <class T> auto twice = [](T t) { return t + t; };
enum class E { a = 1, b }; int over(E) { return 1; } int over(int) { return 2; }
int main() {
    Der<N> x; printf("%d %d %d %d %d %d\n", x.a(), x.b(), x.c(), x.d(), x.e(), x.f(N()));
    D d; printf("%d %d %d %d\n", d.f(1), d.f(1.0), d.f(""), d.r());
    Inh i(3); Inh2 i2('c'); printf("%d %d %d\n", i + 1, i.y, i2.n);
    int (*pf)(int, int) = [](auto a, auto b) { return a * b; }; printf("%d\n", pf(6, 7));
    int k = 1; auto l = [k, &r = v, s = k + 1]() mutable { k++; r++; return k + s; }; int l1 = l(), l2 = l(); printf("%d %d %d\n", l1, l2, v);
    auto rec = [](auto self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); }; printf("%d\n", rec(rec, 5));
    printf("%d %d %d %d\n", sum(1, 2, 3), twice<int>(4), over(E::b), over(3));
    static void *const tab[] = {&&one, &&two}; int n = 0; goto *tab[1]; one: n += 1; goto end; two: n += 10; goto *tab[0]; end: printf("%d\n", n);
    int arr[2][3] = {{1, 2, 3}, {4, 5, 6}}; auto [p, q] = arr; q[0] = 40; printf("%d %d %d\n", p[2], q[0], arr[1][0]);
    struct Loc { int a; int get() const { struct In { int z; } in{a}; return in.z; } }; printf("%d\n", Loc{12}.get());
    using Arr = int[]; printf("%d\n", Arr{7, 8, 9}[1]); if (int z = d.f(1); z == 1) printf("%d\n", z);
    switch (E e = E::b; e) { case E::a: puts("a"); break; case E::b: puts("b"); [[fallthrough]]; default: puts("d"); }
}
