/* Inline functions are kept as tokens until something uses them, and with
   optimization so are the functions that follow them. */
#include "../check.h"

struct T { int a[12]; int b; };

static inline int unused_bad_at_link(void) { extern int nowhere(void); return nowhere(); }

/* a range designator replays tokens while the body itself is being replayed */
static inline int ranges(int e) {
    struct T t = { { [1 ... 5] = 9, [6 ... 10] = e, [4 ... 7] = e + 1 }, 77 };
    int s = 0, i;
    for (i = 0; i < 12; i++) s = s * 3 + t.a[i];
    return s + t.b;
}

static inline int odd(unsigned n);
static inline int even(unsigned n) { return n ? odd(n - 1) : 1; }
static inline int odd(unsigned n) { return n ? even(n - 1) : 0; }

static inline int third(int x) { return x + 3; }
static inline int second(int x) { return third(x) * 2; }
static inline int first(int x) { return second(x) + 1; }

static inline int later(int x);
static int uses_later(int x) { return later(x) + 1; }
static inline int later(int x) { return x * x; }

static int shadow(int first) { return first + 1; } /* not a use of first() */

/* declared again, with other names or none, while the body still waits */
static inline int again(int x) { return x * 5; }
static inline int again(int);
static inline int swapped(int a, int b) { return a - b; }
static inline int swapped(int b, int a);

static inline int byaddr(int x) { return x - 1; }
static int (*const table[])(int) = { byaddr, first };

static int plain(int e) {
    struct T t = { { [1 ... 5] = 9, [6 ... 10] = e, [4 ... 7] = e + 1 }, 77 };
    int s = 0, i;
    for (i = 0; i < 12; i++) s = s * 3 + t.a[i];
    return s + t.b;
}

int main(void) {
    int i, s = 0, want[12] = { 0, 9, 9, 9, 6, 6, 6, 6, 5, 5, 5, 0 };
    for (i = 0; i < 12; i++) s = s * 3 + want[i];
    CHECK(ranges(5) == s + 77);
    CHECK(plain(5) == s + 77);
    CHECK(even(10) && !odd(10) && odd(7));
    CHECK(first(4) == 15);
    CHECK(uses_later(6) == 37);
    CHECK(shadow(8) == 9);
    CHECK(again(3) == 15 && swapped(9, 2) == 7);
    CHECK(table[0](5) == 4 && table[1](1) == 9);
    DONE();
}
