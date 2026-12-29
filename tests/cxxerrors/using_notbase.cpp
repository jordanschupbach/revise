/* error: is not a base class */
struct A { int x; }; struct B { using A::x; };
int main() {}
