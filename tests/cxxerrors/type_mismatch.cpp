/* error: cannot convert 'A' lvalue to 'int' */
struct A {};
int main() { A a; int i = a; return i; }
