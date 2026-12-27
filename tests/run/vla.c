#include "../check.h"
#include <string.h>
static int sum2(int n, int m, int a[n][m]) { int i, j, s = 0; for (i = 0; i < n; i++) for (j = 0; j < m; j++) s += a[i][j]; return s; }
static int use(int n) { int a[n], i, s = 0; for (i = 0; i < n; i++) a[i] = i; for (i = 0; i < n; i++) s += a[i]; return s + (int)(sizeof a / sizeof *a); }
int main(void) {
    int n = (int)RT(4), i, j, k = 0; char *first = 0;
    int a[n][n + 1]; for (i = 0; i < n; i++) for (j = 0; j <= n; j++) a[i][j] = i * j;
    CHECK(sizeof a == (size_t)n * (n + 1) * sizeof(int)); CHECK(sum2(n, n + 1, a) == 6 * 10); CHECK(use(10) == 55);
    { int (*p)[n + 1] = a; p++; CHECK((*p)[3] == 3 && p[1][2] == 4); CHECK((char *)(p + 1) - (char *)p == (n + 1) * (int)sizeof(int)); }
    { typedef char T[n]; T t; n = 99; CHECK(sizeof t == 4 && sizeof(T) == 4); memset(t, 1, sizeof t); CHECK(t[3] == 1); }
    for (i = 0; i < 100000; i++) { char v[1000 + i % 7]; v[0] = (char)i; if (!first) first = v; k += v[0]; if (i % 3) continue; if (first - v > 100000 || v - first > 100000) { CHECK(!"the stack grows"); break; } }
    n = 0; first = 0;
back: ; int w[1000 + n % 10]; w[0] = 1; if (!first) first = (char *)w; k += (char *)w - first > 100000 || first - (char *)w > 100000; if (++n < 100000) goto back;
    CHECK(k == 0 || n == 100000); { int far = first - (char *)w > 100000; CHECK(!far); }
    { char *q = __builtin_alloca(100); memset(q, 7, 100); CHECK(q[99] == 7 && ((size_t)q & 15) == 0); CHECK(use(20) == 210); CHECK(q[50] == 7); }
    DONE();
}
