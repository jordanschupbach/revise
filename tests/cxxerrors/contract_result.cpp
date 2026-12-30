/* flags: -std=c++26 */
/* error: is the result of a function that has none */
void f() post(r: r > 0) {} int main() { f(); }
