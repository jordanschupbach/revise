// class layout: packing, empty members, shared vtable pointers, null member pointers
#include <stdio.h>
#include <tuple>
struct A { virtual void f() {} };
struct B : virtual A {}; struct C : virtual B {}; struct D : virtual B, virtual C {};
struct E1 {}; struct E2 : E1 {}; struct E : E1, E2 {};
struct N : E { virtual void f() {} };
#pragma pack(push, 1)
struct P1 { char c; int i; double d; }; struct P2 { virtual void f() {} char c; int i; };
#pragma pack(pop)
struct P3 { char c; int i; }; struct [[gnu::packed]] P4 { char c; int i; }; struct P5 { char c; int i; } __attribute__((packed));
enum __attribute__((packed)) S1 { a1, b1 }; enum S2 { a2, b2 = 300 } __attribute__((packed)); enum __attribute__((packed)) S3 { a3 = -1, b3 = 200 };
struct Emp {}; struct Emp2 {};
struct M { [[no_unique_address]] Emp e; int i; }; struct M2 { [[no_unique_address]] Emp e; [[no_unique_address]] Emp f; int i; };
struct T1 { T1() : a(1), c(2) {} T1(const T1 &) = default; T1 &operator=(const T1 &) = default; int a; char c; };
struct T2 : T1 { char d = 9; };
struct I { int x, y; }; struct MP { int k; int I::*p; }; struct MQ { MP a[2]; int I::*q; };
int I::*gp; MP gm; int I::*ga[3]; MQ gq; MP gb = {5}; static const MP gc[2] = {{1, &I::y}};
struct Mu { mutable int n; }; static const Mu mu[2] = {{1}, {2}};
union U { char a; long b = -42; }; struct V { union { char a = 10; long b; }; }; U u1{}, u2{4}; V v1{}, v2{{9}};
int main() {
    D d; T2 p, q;
    printf("%zu %zu %zu %zu %zu %zu\n", sizeof(A), sizeof(B), sizeof(C), sizeof d, sizeof(E), sizeof(N));
    printf("%d\n", (void *)(A *)&d == (void *)&d);
    printf("%zu %zu %zu %zu %zu %zu %zu %zu\n", sizeof(P1), sizeof(P2), sizeof(P3), sizeof(P4), sizeof(P5), sizeof(S1), sizeof(S2), sizeof(S3));
    printf("%zu %zu\n", sizeof(M), sizeof(M2));
    printf("%zu %zu %zu\n", sizeof(std::tuple<Emp, int>), sizeof(std::tuple<int, Emp, Emp2>), sizeof(std::tuple<Emp, Emp2>));
    std::tuple<Emp, int, Emp2, char> t; long o1 = (char *)&std::get<1>(t) - (char *)&t, o2 = (char *)&std::get<3>(t) - (char *)&t;
#ifdef __GLIBCXX__
    printf("%ld %ld\n", o1, o2);
#else
    printf("%ld %ld\n", o2, o1); // the other way around
#endif
    q.d = 5; (T1 &)p = (T1 &)q; T1 c = p; (T1 &)q = c; printf("%zu %d %d\n", sizeof p, p.d, q.d);
    MQ l{}; MP *h = new MP[2](); int I::*z[2] = {&I::y};
    printf("%d%d%d%d%d%d%d%d%d%d\n", !gp, !gm.p, !ga[2], !gq.a[1].p, !gq.q, !gb.p, !gc[0].p, !gc[1].p, !l.a[1].p, !h[1].p);
    printf("%d%d\n", !z[0], !z[1]);
    mu[1].n = 7; printf("%d %d\n", mu[0].n, mu[1].n);
    printf("%ld %d %d %d\n", u1.b, u2.a, v1.a, v2.a);
    Emp *null = 0; Emp e = *null; Emp e2; e2 = *null; (void)e;
    delete[] h;
}
