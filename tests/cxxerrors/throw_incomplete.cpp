/* error: 'A' is incomplete */
struct A;
void f(A *a) { throw *a; }
