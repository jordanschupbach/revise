/* error: 'A::x' is protected */
struct A { protected: int x; }; struct B : A { int f(A &a); };
int B::f(A &a) { return a.x; }
int main() {}
