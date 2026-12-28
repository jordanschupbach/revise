// C++17 evaluation order, and names of things in functions
#include <stdio.h>
#include <string.h>
int f(int i) { printf("%d ", i); return i; }
struct A {
    int i;
    A(int k) : i(f(k)) {}
    A &m(int, int) { return *this; }
    int operator<<(int) { return 0; }
    A &operator+=(int) { return *this; }
    A &operator=(const A &) { return *this; }
    int operator[](int) { return 0; }
    virtual int v(int) { return 0; }
};
A a(0);
A &ar(int i) { f(i); return a; } A *ap(int i) { f(i); return &a; }
int *ip(int i) { static int x[9]; f(i); return x; } int &ir(int i) { static int x; f(i); return x; }
typedef A &(A::*Pm)(int, int); Pm pm(int i) { f(i); return &A::m; }
int operator>>(A &, int) { return 0; }
template <class T> const char *name(T) { return __PRETTY_FUNCTION__; }
template <class T, int N> struct Q { static const char *g(int, const char *) { return __PRETTY_FUNCTION__; } Q() { puts(__PRETTY_FUNCTION__); } ~Q() { puts(__func__); } operator int() { return (int)strlen(__func__); } };
template <class T> int count(const T *) { static int n; return ++n; }
inline int nested() { static int n = 1; int r = n++; { static int n = 10; r += n++; } { struct n { static int g() { static int n = 100; return n++; } }; r += n::g(); } return r; }
#define LN __builtin_LINE()
int line(int n = LN) { return n; }
int main() {
    A(1).m(f(2), 3).m(f(4), 5); puts("a"); (ar(1).*pm(2))(f(3), 4); puts("b"); ap(1)->m(0, f(2)); puts("c");
    ar(1) << f(2); puts("d"); ar(1) >> f(2); puts("e"); ar(2) = ar(1); puts("f"); ar(2) += f(1); puts("g"); ar(1)[f(2)]; puts("h");
    ir(2) = f(1); puts("i"); ir(2) += f(1); puts("j"); ip(2)[f(3)] = f(1); puts("k"); *ip(2) = *ip(1); puts("l"); ap(1)->v(f(2)); puts("m"); (void)f(1)[ip(2)]; puts("n");
    puts(name(1)); puts(name((const char *)0)); puts(Q<int, 3>::g(1, "")); { Q<long, 1> q; printf("%d\n", (int)q); }
    static const int c1 = 1; static const int c2[1] = {1}; static int c3; static int c4[1];
    printf("%d %d", count(&c1), count(&c2)); printf(" %d %d\n", count(&c3), count(&c4));
    printf("%d %d\n", nested(), 0); printf("%d\n", nested()); printf("%d\n", line() == __LINE__);
}
