#include <cstdio>
#include <initializer_list>
#include <vector>
/* deduction looks at the class template, even if there is a specialization for the result */
template <class T> struct V { int k; V(std::initializer_list<T>) : k(1) {} V(T, T *) : k(2) {} };
template <> struct V<int> { int k; V(std::initializer_list<int>) : k(3) {} V(int, int *) : k(4) {} };
template <class T, class U = char> struct W { int k; W(T, U) : k(5) {} };
template <class U> struct W<bool, U> { int k; W(bool, U) : k(6) {} };
int main() {
    int i = 0;
    char c = 0;
    V a{1, 2}, d(i, &i);
    V b{'a'}, e(c, &c);
    W f(true, 'a');
    W g(1, 2);
    std::printf("%d %d %d %d %d %d\n", a.k, b.k, d.k, e.k, f.k, g.k);
    std::vector v{true, false, true};
    std::vector w{1, 2, 3};
    std::printf("%d %d %d %d\n", (int)v.size(), (int)v[1], (int)w.size(), std::is_same_v<decltype(v), std::vector<bool>>);
}
