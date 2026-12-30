/* flags: -std=c++26 */
/* error: read-only */
int g; void f() pre(g = 1) {} int main() { f(); }
