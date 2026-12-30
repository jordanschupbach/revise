/* error: which is incomplete, is thrown */
struct S;
void f(S *p) { throw p; }
int main() { }
