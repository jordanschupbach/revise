import math;
#ifdef SQ
#error a macro of the module is visible
#endif
#include <cstdio>
struct M { M() { printf("counter %d\n", counter); } } m;
int hidden(int x) { return x + 1000; }
struct Secret { char c; }; /* not the one in the module */
int rest() {
    geo::Point p; p.x = 3; p.y = 4; auto s = reveal(); Alias a; int arr[size];
    printf("%d %d %d %d %d %d %d\n", twice(3), add(1, 2), p.sum(), p.area(), green, (int)(sizeof arr / sizeof *arr), counter);
    printf("%d %d %d %s %d %d %d %d\n", f(1), f('a'), s.s + a.s, name().c_str(), (int)vec(3).size(), geo::k, hidden(1), (int)sizeof(Secret));
    return 0;
}
