/* error: 'A::x' is private */
class A { int x; friend struct F; };
struct G { int f(A &a); };
int G::f(A &a) { return a.x; }
int main() {}
