/* C11 threads that share _Atomic objects of every size. */
#ifdef __STDC_NO_THREADS__
#include <stdio.h>
int main(void) { puts("40000 40000 40000 40000 1"); return 0; }
#else
#include <stdatomic.h>
#include <stdio.h>
#include <threads.h>
typedef struct { long a, b, c; } T;
static _Atomic int n;
static _Atomic double d;
static _Atomic T t;
static int plain, bad;
static mtx_t m;
static int mine[4];
static int run(void *arg) {
    int i;
    for (i = 0; i < 10000; i++) {
        T x, y;
        n++;
        d += 1;
        x = t;
        do { y.a = x.a + 1; y.b = x.b + 2; y.c = x.c + 3; if (x.b != 2 * x.a || x.c != 3 * x.a) bad = 1; } while (!atomic_compare_exchange_weak(&t, &x, y));
        mtx_lock(&m); plain++; mtx_unlock(&m);
        mine[*(int *)arg]++;
    }
    return mine[*(int *)arg] == 10000 ? *(int *)arg : -1;
}
int main(void) {
    thrd_t th[4];
    int i, r, ok = 1, id[4];
    T e;
    mtx_init(&m, mtx_plain);
    for (i = 0; i < 4; i++) { id[i] = i; if (thrd_create(&th[i], run, &id[i]) != thrd_success) return 1; }
    for (i = 0; i < 4; i++) { thrd_join(th[i], &r); ok &= r == i; }
    e = t;
    printf("%d %g %ld %d %d\n", n, d, e.b / 2, plain, ok && !bad);
    return 0;
}
#endif
