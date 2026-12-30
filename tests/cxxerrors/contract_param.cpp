/* flags: -std=c++26 */
/* error: the parameter 'n' is used after the function, but not const */
int f(int n) post(r: r > n) { return n + 1; } int main() { return f(1); }
