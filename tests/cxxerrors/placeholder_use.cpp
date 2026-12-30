/* flags: -std=c++26 */
/* error: '_' is ambiguous */
int f() { int _ = 1; int _ = 2; return _; }
