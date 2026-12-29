/* flags: -std=c++20 */
/* lambdas with template parameters but no parentheses, 'new auto{x}', and packs of 'auto' in constructors */
#include <cstdio>
template <class T> concept Any = true;
template <class T> struct A { T t; A(T t, auto... xs) requires (sizeof...(xs) != 0) : t(t) { printf("A %d\n", (int)sizeof...(xs)); } };
template <class... T> int show(T... args) { int r = 0; [&, args...]<int... I> { ((r += I + args), ...); }.template operator()<(int)sizeof(T)...>(); return r; }
template <typename T> using B = decltype([]<typename> {}.template operator()<T>());
int main() {
    auto l = []<int N = 4> { return N * 2; };
    auto r = []<typename T> requires Any<T> { return sizeof(T); };
    printf("%d %d %d\n", l(), l.operator()<5>(), (int)r.operator()<double>());
    printf("%d\n", show(1, 2, 3));
    int *p = new auto{7}; printf("%d\n", *p); delete p;
    A x{1, 2, 3}; A<long> y(5, 'c');
    B<int> *q = nullptr; printf("%d\n", q == nullptr);
}
