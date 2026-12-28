/* error: ambiguous base of 'D' */
struct A { int x; }; struct B : A {}; struct C : A {}; struct D : B, C {};
int main() { D d; return d.x; }
