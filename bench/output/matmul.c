/* nested loops over two-dimensional arrays */
#include <stdio.h>
#define N 300
static double a[N][N], b[N][N], c[N][N];
int main(void) {
    int i, j, k, r;
    for (i = 0; i < N; i++) for (j = 0; j < N; j++) { a[i][j] = i + j; b[i][j] = i - j; }
    for (r = 0; r < 4; r++) for (i = 0; i < N; i++) for (j = 0; j < N; j++) { double s = 0; for (k = 0; k < N; k++) s += a[i][k] * b[k][j]; c[i][j] += s; }
    printf("%.0f\n", c[17][31]);
    return 0;
}
