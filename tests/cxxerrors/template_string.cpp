/* flags: -std=c++20 */
/* error: string literal */
struct K { const char *p; }; template <K> struct A {}; A<K{"x"}> a; int main() {}
