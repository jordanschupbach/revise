/* _Atomic objects, <stdatomic.h>, and the builtins of GCC. */
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

typedef struct { int a, b; } P8;
typedef struct { char c[3]; } P3;
typedef struct { long long x, y, z; } P24;

_Atomic int gi = 5;
_Atomic(long long) gl;
static _Atomic unsigned char uc = 250;
static _Atomic signed char sc = 126;
static _Atomic short sh = -1;
static _Atomic _Bool fl;
static _Atomic float ff = 1.5f;
static _Atomic double dd = 2.5;
static _Atomic long double ld = 3.5L;
static _Atomic P8 p8 = {1, 2};
static _Atomic P3 p3 = {{1, 2, 3}};
static _Atomic P24 p24;
static int arr[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
static int *_Atomic ap = arr;
struct S { char c; _Atomic P8 p; _Atomic int i[3]; };
static int calls;
static void p(long long v) { printf("%lld ", v); }
#define P(x) p((long long)(x)) /* one at a time: the order matters */
static int two(void) { calls++; return 2; }

static int many(int a, int b, int c, int d, _Atomic int *p, _Atomic unsigned char *q) {
    int e = a * b, f = c * d, g = a - d, h = b + c;
    int x = atomic_fetch_add(p, e + f), y = atomic_exchange(q, (unsigned char)(g + h)), z = 7;
    int ok = atomic_compare_exchange_strong(p, &z, h);
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * x + 10 * y + 11 * z + ok;
}

int main(void) {
    struct S s;
    int e;
    P(gi++); P(++gi); P(gi--);
    gi += two(); gi -= 1; gi *= 3; gi /= two(); gi %= 7; gi <<= 3; gi |= 1; gi ^= 6; gi &= ~4; gi += 1.75;
    printf("%d %d\n", gi, calls);
    gl = 1LL << 40; gl += 5; gl--; printf("%lld\n", gl);
    uc += 10; P(uc); P(uc--); P(--uc);
    sc++; sc++; printf("%d\n", sc);
    sh++; sh -= 3; printf("%d\n", sh);
    fl = 7; printf("%d\n", fl); fl++; printf("%d\n", fl); fl = 0; printf("%d\n", fl |= 4);
    ff *= 2; ff++; dd -= 0.5; dd += ff; ld /= 2; ld++; printf("%g %g %g\n", ff, dd, (double)ld);
    { P8 v = p8; v.a += 10; p8 = v; v = p8; printf("%d %d\n", v.a, v.b); }
    { P3 v = p3; v.c[1] = 9; p3 = v; v = p3; printf("%d %d %d\n", v.c[0], v.c[1], v.c[2]); }
    { P24 v = {1, 2, 3}, w, x = {0, 0, 0}; p24 = v; w = p24; printf("%lld %lld %lld\n", w.x, w.y, w.z);
      printf("%d", atomic_compare_exchange_strong(&p24, &x, w)); printf(" %lld", x.z);
      x.y = 8; w = atomic_exchange(&p24, x); v = atomic_load(&p24); printf(" %lld %lld\n", w.y, v.y); }
    ap++; ap += 3; P(*ap); P(*ap--); ap += 2; /* GCC's atomic_fetch_add counts bytes */ printf("%d %d\n", *ap, (int)(ap - arr));
    printf("%d %d %d\n", (int)sizeof(struct S), (int)_Alignof(_Atomic P8), (int)sizeof(_Atomic P3));
    memset(&s, 0, sizeof s);
    s.i[2] = 4; s.i[2]++; printf("%d\n", s.i[2]);
    e = 4; P(atomic_compare_exchange_strong(&s.i[2], &e, 9)); P(e); P(atomic_compare_exchange_strong(&s.i[2], &e, 9)); P(s.i[2]);
    { signed char x = -1; _Atomic signed char m = -1; P(atomic_compare_exchange_strong(&m, &x, -7)); P(m); }
    { short x = 3; _Atomic short m = -4; P(atomic_compare_exchange_strong(&m, &x, 1)); P(x); }
    { float x = 2, y; _Atomic float m = 2; y = atomic_exchange(&m, 4.f); P(y); P(m); P(atomic_compare_exchange_strong(&m, &x, 8)); P(x); }
    atomic_init(&gi, 12);
    P(atomic_fetch_or(&gi, 3)); P(atomic_fetch_and(&gi, 6)); P(atomic_fetch_xor(&gi, 5)); P(atomic_fetch_sub(&gi, 1)); P(gi);
    atomic_store_explicit(&gi, 3, memory_order_release); printf("%d\n", atomic_load_explicit(&gi, memory_order_acquire));
    { atomic_flag f = ATOMIC_FLAG_INIT; int a = atomic_flag_test_and_set(&f), b = atomic_flag_test_and_set(&f); atomic_flag_clear(&f); P(a); P(b); P(atomic_flag_test_and_set(&f)); }
    { int n = 10; unsigned char b = 255; long l = 3; int *q = &arr[1];
      P(__sync_fetch_and_add(&n, 5)); P(__sync_add_and_fetch(&n, 5)); P(__sync_val_compare_and_swap(&n, 20, 30));
      P(__sync_bool_compare_and_swap(&n, 30, 40)); P(__sync_lock_test_and_set(&n, 1)); __sync_lock_release(&n); __sync_synchronize(); P(n);
      P(__atomic_add_fetch(&b, 3, __ATOMIC_SEQ_CST)); P(__atomic_fetch_nand(&b, 3, __ATOMIC_RELAXED)); P(b);
      P(__atomic_or_fetch(&l, 12, __ATOMIC_SEQ_CST)); P(l); __atomic_fetch_add(&q, sizeof *q, 5); printf("%d\n", *q); }
    { _Atomic int m = 1; _Atomic unsigned char k = 200; int r = many(1, 2, 3, 4, &m, &k); printf("%d %d %d\n", r, m, k); m = 7 - 14; r = many(1, 2, 3, 4, &m, &k); printf("%d %d %d\n", r, m, k); }
    printf("%d %d\n", atomic_is_lock_free(&gi), _Generic(&gi, int *: 1, _Atomic int *: 2));
    atomic_thread_fence(memory_order_seq_cst);
    return 0;
}
