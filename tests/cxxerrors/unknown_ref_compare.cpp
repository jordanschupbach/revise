/* error: it is not known what a reference is bound to */
/* flags: -std=c++26 */
struct A { int x; };
void f(A &a, A &b) { constexpr bool y = &a == &b; }
int main() {}
