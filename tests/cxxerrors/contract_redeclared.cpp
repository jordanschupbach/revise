/* flags: -std=c++26 */
/* error: was declared with other contracts, or with none */
void f(int); void f(int i) pre(i > 0) {}
