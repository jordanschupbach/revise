/* error: 'this' outside of a member function */
struct S { int a; static auto f() -> decltype(this->a); };
int main() { }
