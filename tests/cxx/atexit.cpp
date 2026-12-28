// atexit and the destructors of static objects, in one list
#include <stdio.h>
#include <stdlib.h>
struct S { int n; S(int n) : n(n) {} ~S() { printf("~%d\n", n); } }; S g(1);
void f() { puts("f"); } void h() { puts("h"); }
S &loc() { static S s(2); return s; }
int main(int c, char **) { atexit(f); loc(); atexit(h); if (c > 1) exit(5); }
