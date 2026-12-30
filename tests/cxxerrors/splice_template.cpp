/* flags: -std=c++26 */
/* error: 'template' is needed */
template <class T> int f() { return 1; } int i = [: ^^f :]<int>(); int main() {}
