/* flags: -std=c++20 */
/* error: overrides a function */
struct B { virtual void f(); }; struct D : B { consteval void f() override {} }; int main() {}
