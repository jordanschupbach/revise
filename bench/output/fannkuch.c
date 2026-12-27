/* small integer arrays and unpredictable branches */
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    int n = argc > 1 ? atoi(argv[1]) : 9, p[16], q[16], s[16], sign = 1, maxflips = 0, sum = 0, i;
    for (i = 0; i < n; i++) p[i] = q[i] = s[i] = i;
    for (;;) {
        int q0 = p[0];
        if (q0) {
            int flips = 1;
            for (i = 1; i < n; i++) q[i] = p[i];
            for (;;) {
                int qq = q[q0];
                if (!qq) { sum += sign * flips; if (flips > maxflips) maxflips = flips; break; }
                q[q0] = q0;
                if (q0 >= 3) { int a = 1, j = q0 - 1, t; do { t = q[a]; q[a] = q[j]; q[j] = t; a++; j--; } while (a < j); }
                q0 = qq; flips++;
            }
        }
        if (sign == 1) { int t = p[0]; p[0] = p[1]; p[1] = t; sign = -1; }
        else {
            int t = p[1]; p[1] = p[2]; p[2] = t; sign = 1;
            for (i = 2; i < n; i++) {
                int j, sx = s[i];
                if (sx) { s[i] = sx - 1; break; }
                if (i == n - 1) { printf("%d %d\n", sum, maxflips); return 0; }
                s[i] = i; t = p[0];
                for (j = 0; j <= i; j++) p[j] = p[j + 1];
                p[i + 1] = t;
            }
        }
    }
}
