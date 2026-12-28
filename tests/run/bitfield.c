#include "../check.h"
struct A { int a : 3; unsigned b : 5; int c : 10; unsigned d : 14; }; struct B { unsigned long long x : 40, y : 24; long long z : 33; }; struct C { char c; int f : 7; short s; unsigned g : 1; }; struct D { unsigned a : 4, : 4, b : 8; unsigned : 0; unsigned c : 3; }; struct E { _Bool f : 1, g : 1; unsigned char h : 6; };
static struct A mk(int i) { struct A a; a.a = i; a.b = (unsigned)i; a.c = i * 3; a.d = (unsigned)i * 5; return a; }
/* the value of an assignment to a bit-field still promotes to int */
static void promoted(void) { struct B2 { unsigned f : 2; } l = {2}; CHECK((l.f = 3) - 4 < 0); CHECK((l.f &= 1) - 4 < 0); CHECK(((void)0, l.f) - 4 < 0); CHECK(--l.f - 4 < 0); CHECK(l.f > -1); }
int main(void) { promoted();
    struct A a = mk(3), *p = &a; struct B b = {0}; struct C c = {1, -5, 300, 1}; struct D d = {15, 200, 5}; struct E e = {1, 0, 33};
    CHECK(a.a == 3 && a.b == 3 && a.c == 9 && a.d == 15); p->a = 5; CHECK(a.a == -3 && a.b == 3); p->b = 37; CHECK(a.b == 5); a.c = -512; CHECK(p->c == -512 && a.d == 15);
    CHECK((a.a = 7) == -1); CHECK(a.b++ == 5 && a.b == 6); CHECK(--a.b == 5); a.b += 30; CHECK(a.b == 3); a.d ^= 0x3fff; CHECK(a.d == (15 ^ 0x3fff)); a.d <<= 3; CHECK(a.d == (((15 ^ 0x3fff) << 3) & 0x3fff));
    b.x = 0xffffffffffULL; b.y = 0x123456; b.z = -4294967296LL; CHECK(b.x == 0xffffffffffULL && b.y == 0x123456 && b.z == -4294967296LL); b.x++; CHECK(b.x == 0 && b.y == 0x123456); b.z--; CHECK(b.z == 4294967295LL);
    CHECK(c.c == 1 && c.f == -5 && c.s == 300 && c.g == 1); c.f = 63; CHECK(c.f == 63 && c.s == 300 && c.c == 1);
    CHECK(d.a == 15 && d.b == 200 && d.c == 5); CHECK(e.f == 1 && e.g == 0 && e.h == 33); e.g = 8; CHECK(e.g == 1 && e.h == 33);
    CHECK(a.b - 5 < 0); /* a narrow unsigned field promotes to int */
#ifndef _WIN32
    CHECK(sizeof(struct A) == 4 && sizeof(struct B) == 16 && sizeof(struct C) == 8 && sizeof(struct D) == 8 && sizeof(struct E) == 1);
#endif
    DONE();
}
