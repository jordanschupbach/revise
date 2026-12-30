/* error: is not constant */
/* flags: -std=c++26 */
struct A { int x; };
void f(A &a) { constexpr int y = a.x; }
int main() {}
