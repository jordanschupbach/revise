/* error: is not an accessible base */
struct A {}; class B : A {};
A *f(B *b) { return b; }
int main() {}
