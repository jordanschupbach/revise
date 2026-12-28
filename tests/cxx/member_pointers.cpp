// pointers to member functions: null tests, comparison, conversion and as template arguments
#include <cstdio>
struct A { int a = 1; virtual int f() { return a; } virtual int g() { return a + 10; } int h() { return a + 20; } virtual ~A() {} };
struct B { int b = 2; virtual int k() { return b + 30; } int m() { return b + 40; } virtual ~B() {} };
struct C : A, B { int c = 3; int f() override { return c + 50; } int k() override { return c + 60; } };
template <class T> const char *null(T p) { return p ? "set" : "null"; }
template <class T> void compare(const char *n, T p, T q) { printf("%s: %s %s, %d %d, %d %d\n", n, null(p), null(q), p == q, p != q, p == nullptr, !q); }
template <class T, int (T::*P)()> int call(T &t) { return (t.*P)(); }
template <int (A::*P)()> struct Tag { static int id; };
template <int (A::*P)()> int Tag<P>::id = 0;
int (C::*table[])() = {&C::f, &C::g, &C::h, &C::k, &C::m, nullptr, static_cast<int (C::*)()>(&B::k), static_cast<int (C::*)()>(&B::m)};
constexpr int (A::*first)() = &A::f;
constexpr int (A::*none)() = nullptr;
static_assert(first != nullptr && none == nullptr && first != none && first);
int main() {
    C c;
    int (A::*zero)() = nullptr;
    compare("first", &A::f, zero);
    compare("same", &A::f, &A::f);
    compare("virtual", &A::f, &A::g);
    compare("mixed", &A::f, &A::h);
    compare("nulls", zero, none);
    for (auto p : table) printf("%d ", p ? (c.*p)() : -1);
    puts("");
    int (B::*back)() = static_cast<int (B::*)()>(table[3]);
    printf("%d %d %d\n", table[3] == table[6], (static_cast<B &>(c).*back)(), back == &B::k);
    printf("%d %d %d\n", call<A, &A::f>(c), call<A, &A::g>(c), call<B, &B::k>(c));
    Tag<&A::f>::id = 1; Tag<&A::g>::id = 2; Tag<&A::h>::id = 3; Tag<nullptr>::id = 4;
    printf("%d %d %d %d\n", Tag<&A::f>::id, Tag<&A::g>::id, Tag<&A::h>::id, Tag<nullptr>::id);
}
