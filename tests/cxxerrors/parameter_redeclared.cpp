/* flags: -std=c++26 */
/* error: 'a' is already declared in this block */
int f(int a) { int a = 2; return a; }
