/* flags: -std=c++26 */
/* error: 3 names for 2 elements */
struct P { int a, b; }; int f() { P p{1, 2}; auto [x, y, z] = p; return x; }
