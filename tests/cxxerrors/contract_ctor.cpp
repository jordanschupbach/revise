/* flags: -std=c++26 */
/* error: this-> */
struct S { int i; S() pre(i == 0) : i(0) {} }; int main() { S s; }
