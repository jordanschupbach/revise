#include "../check.h"
static int sw(int x) {
    switch (x) {
    case -5: return 1;
    case 0: x += 10; /* fall through */
    case 1: x++; break;
    case 2 ... 4: return 7;
    case 100: case 101: case 102: case 103: case 104: case 105: return x - 90;
    case 2147483647: return 99;
    default: return -1;
    }
    return x;
}
static int sparse(unsigned long long v) { switch (v) { case 1: return 1; case 1ULL << 40: return 2; case 0xffffffffffffffffULL: return 3; case 77777: return 4; case 1000000: return 5; case 5: return 6; } return 0; }
static int duff(char *to, const char *from, int count) {
    int n = (count + 7) / 8;
    switch (count % 8) {
    case 0: do { *to++ = *from++;
    case 7: *to++ = *from++; case 6: *to++ = *from++; case 5: *to++ = *from++; case 4: *to++ = *from++;
    case 3: *to++ = *from++; case 2: *to++ = *from++; case 1: *to++ = *from++; } while (--n > 0);
    }
    return n;
}
static int interp(const unsigned char *pc) { /* computed goto, as interpreters use */
    static const void *const ops[] = {&&op_inc, &&op_dbl, &&op_jnz, &&op_end};
    int a = 1, n = 5;
#define NEXT goto *ops[*pc++]
    NEXT;
op_inc: a++; NEXT;
op_dbl: a *= 2; NEXT;
op_jnz: if (--n) pc -= *pc; else pc++; NEXT;
op_end: return a;
}
static int calls;
static int side(int r) { calls++; return r; }
static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
int main(void) {
    int i, j, n = 0;
    char buf[32];
    CHECK(sw(-5) == 1); CHECK(sw(0) == 11); CHECK(sw(1) == 2); CHECK(sw(3) == 7); CHECK(sw(103) == 13); CHECK(sw(2147483647) == 99); CHECK(sw(50) == -1); CHECK(sw(-2147483647 - 1) == -1);
    CHECK(sparse(1) == 1); CHECK(sparse(1ULL << 40) == 2); CHECK(sparse(-1ULL) == 3); CHECK(sparse(77777) == 4); CHECK(sparse(1000000) == 5); CHECK(sparse(5) == 6); CHECK(sparse(6) == 0);
    for (i = 0; i < 10; i++) { if (i == 3) continue; if (i == 7) break; for (j = 0; j < 5; j++) { if (j == 2) break; n += i; } }
    CHECK(n == 2 * (0 + 1 + 2 + 4 + 5 + 6));
    i = 0; do { i++; if (i == 2) continue; } while (i < 5); CHECK(i == 5);
    while (1) { if (i-- == 0) break; } CHECK(i == -1);
    CHECK(side(0) && side(1) ? 0 : calls == 1); calls = 0; CHECK((side(1) || side(1)) && calls == 1);
    calls = 0; if (side(0) || (side(1) && !side(0))) n = 1; CHECK(n == 1 && calls == 3);
    duff(buf, "abcdefghijklmnopqrstu", 21); CHECK(buf[0] == 'a' && buf[20] == 'u');
    { static const unsigned char prog[] = {0, 1, 2, 3, 3}; CHECK(interp(prog) == 94); }
    CHECK(fib(20) == 6765);
    n = 0;
again: if (n < 3) { n++; goto again; } CHECK(n == 3);
    { int k = ({ int t = 5; for (i = 0; i < 3; i++) t += i; t; }); CHECK(k == 8); }
    for (int q = 0, r = 10; q < r; q++, r--) n = q; CHECK(n == 4);
    { static void *const tab[] = {&&l1, &&l2, &&l3}; int s = 0, k = 0; l1: s += 1; if (++k > 5) goto fin; goto *tab[k % 3]; l2: s += 10; if (++k > 5) goto fin; goto *tab[k % 3]; l3: s += 100; if (++k > 5) goto fin; goto *tab[k % 3]; fin: CHECK(s == 222); }
    DONE();
}
