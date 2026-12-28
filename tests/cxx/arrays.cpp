// temporary arrays whose length comes from their list
#include <stdio.h>
using Arr = int[]; template <class T> using A2 = T[];
struct S { int i; S(int k) : i(k) {} ~S() { printf("~%d ", i); } }; using SA = S[];
int sum(const int (&a)[3]) { return a[0] + a[1] + a[2]; }
int main() {
    int a = 100, b = 200;
    printf("%d %d %d\n", Arr{7, 8, 9}[1], a, b);
    printf("%d\n", ((int[]){4, 5, 6})[2]);
    printf("%d\n", sum(Arr{1, 2, 3}));
    printf("%d\n", SA{1, 2, 3}[2].i); puts("");
    printf("%d %d\n", A2<int>{5, 6}[1], (int)sizeof(Arr{1, 2, 3, 4}));
    (void)A2<int>{(a++, 0), (b++, 0)}; printf("%d %d\n", a, b);
}
