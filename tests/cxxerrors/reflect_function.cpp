/* flags: -std=c++26 */
/* error: must be 'consteval' */
int f(decltype(^^int) r) { return 1; } int main() {}
