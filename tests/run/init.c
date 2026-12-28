#include "../check.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
struct P { int x, y; }; struct R { struct P a, b; char n[8]; union { int i; float f; } u; };
typedef int (*Fn)(int);
static int twice(int x) { return x * 2; }
static int g0; int g1 = 5, *gp = &g1, garr[] = {1, 2, 3, [6] = 7, 8, [2] = 30}; char *gs = "hello" " world"; const char ga[] = "abc"; char gb[2] = "xy"; char *gpp = &"hello"[1];
static struct R r1 = {{1, 2}, {3, 4}, "name", {9}}, r2 = {.b.y = 4, .n = "z", .u.f = 1.5f, .a = {7}}, r3 = {1, 2, 3, 4, "nm", 5};
static struct P pa[] = {[2] = {5, 6}, [0] = {1}, 2, 3}, *pp = &pa[2]; static Fn fns[] = {twice, &twice, 0};
static int m[2][3] = {{1, 2}, {4, 5, 6}}, m2[][2] = {1, 2, 3, 4, 5}; static double d = 1 + 2.5; static float f = 1; static unsigned char uc = 300 & 255;
static size_t off = offsetof(struct R, u), diff = sizeof(int[4]) / sizeof(int); static long addr = (long)&((struct R *)0)->b;
static int *lit = (int[]){10, 20, 30}; static struct P *lp = &(struct P){3, 4}; static const struct { short a : 5; unsigned b : 11, : 0; int c : 9; } bf = {-3, 1000, -200};
static wchar_t ws[] = L"wide"; static struct { int n; int flex[]; } fx = {2, {8, 9}}; enum { A, B = 10, C, D = -1 }; static long long big = 1LL << 40; static _Bool bo = 5;
int tent; int tent; extern int tent; int tent = 3;
static int sum(const int *p, int n) { int s = 0; while (n--) s += *p++; return s; }
int main(void) {
    int i;
    CHECK(g0 == 0 && g1 == 5 && *gp == 5); CHECK(sizeof garr / sizeof *garr == 8 && garr[2] == 30 && garr[6] == 7 && garr[7] == 8 && garr[4] == 0);
    CHECK(!strcmp(gs, "hello world") && sizeof ga == 4 && gb[1] == 'y' && *gpp == 'e');
    CHECK(r1.b.x == 3 && !strcmp(r1.n, "name") && r1.u.i == 9); CHECK(r2.a.x == 7 && r2.b.y == 4 && r2.b.x == 0 && r2.u.f == 1.5f && r2.n[0] == 'z'); CHECK(r3.b.y == 4 && r3.n[1] == 'm' && r3.u.i == 5);
    CHECK(sizeof pa / sizeof *pa == 3 && pa[0].x == 1 && pa[1].x == 2 && pa[1].y == 3 && pp->y == 6); CHECK(fns[1](4) == 8 && !fns[2]);
    CHECK(m[0][2] == 0 && m[1][0] == 4 && sizeof m2 == 6 * sizeof(int) && m2[2][0] == 5); CHECK(d == 3.5 && f == 1.0f && uc == 44 && bo == 1 && big == 1099511627776LL);
    CHECK(off == 24 && diff == 4 && addr == 8); CHECK(lit[2] == 30 && lp->y == 4); CHECK(bf.a == -3 && bf.b == 1000 && bf.c == -200); CHECK(ws[3] == 'e' && sizeof ws == 5 * sizeof(wchar_t)); CHECK(fx.flex[1] == 9);
    CHECK(C == 11 && D == -1 && tent == 3);
    for (i = 1; i < 3; i++) { /* automatic objects are initialized each time */
        int a[5] = {i, i + 1}, b[] = {[1] = i, [3] = i}; struct R l = {.a = {i, i}, .n = "loc"}, l2 = l; char s[10] = "ab"; struct P z = {0}; struct P cp = l.a, arr[2] = {cp, {7, 8}};
        CHECK(sum(a, 5) == 2 * i + 1 && sum(b, 4) == 2 * i); CHECK(l2.a.y == i && l2.b.x == 0 && !strcmp(l2.n, "loc") && l2.u.i == 0); CHECK(s[2] == 0 && s[9] == 0 && z.y == 0 && arr[0].x == i && arr[1].y == 8);
        a[4] = 99; s[9] = 9; CHECK(sum((int[]){i, 2, 3}, 3) == i + 5); CHECK(((struct P){i, 5}.y == 5));
    }
    { static int once = 3; CHECK(once++ == 3); }
    { struct { struct P p; int q; } n = {{1, 2}, 3}, *q = &n; struct P t = q->p; CHECK(t.y == 2 && q->q == 3); }
    { union { struct { unsigned char a, b; } s; unsigned short w; } u = {{1, 2}}; CHECK(u.w == 0x201); }
    { char s2[][4] = {"abc", "de"}; CHECK(sizeof s2 == 8 && s2[1][2] == 0); }
    { _Alignas(128) char b[10] = {1, 2}; _Alignas(64) int c = 5; int k = 3; _Alignas(32) struct P p = {k, k + 1}; CHECK(b[1] == 2 && b[9] == 0 && c == 5 && p.y == 4 && !((uintptr_t)b & 127) && !((uintptr_t)&c & 63) && !((uintptr_t)&p & 31)); }
    { enum __attribute__((packed)) E1 { e1, f1 }; enum E2 { e2, f2 = 300 } __attribute__((packed)); enum __attribute__((packed)) { m1 = -1, m2 = 200 } e3; CHECK(sizeof(enum E1) == 1 && sizeof(enum E2) == 2 && sizeof e3 == 2); }
    DONE();
}
