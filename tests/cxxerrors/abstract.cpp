/* error: 'A' is an abstract class */
struct A { virtual void f() = 0; };
int main() { A a; }
