/* error: cannot convert 'B*' rvalue to 'int*' */
struct A {};
struct B : A {};
int main() { B b; int *p = &b; }
