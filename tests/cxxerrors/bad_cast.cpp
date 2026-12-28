/* error: cannot convert 'A*' */
struct A {}; struct B {};
int main() { A a; B *b = static_cast<B *>(&a); }
