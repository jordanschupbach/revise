/* error: no matching function */
struct A { void f(); };
int main() { const A a{}; a.f(); }
