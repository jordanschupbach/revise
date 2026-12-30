/* flags: -std=c++26 */
/* error: incomplete */
struct S; void f(S *p) { delete p; }
