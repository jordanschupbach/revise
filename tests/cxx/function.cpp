#include <functional>
#include <cstdio>
int add(int a, int b) { return a + b; }
struct M {
    int k;
    int f(int x) { return k * x; }
};
int main() {
    std::function<int(int, int)> f = add;
    printf("%d\n", f(1, 2));
    int c = 10;
    f = [c](int a, int b) { return a * b + c; };
    printf("%d\n", f(3, 4));
    auto g = std::bind(add, std::placeholders::_1, 100);
    printf("%d\n", g(5));
    M m{3};
    std::function<int(M &, int)> h = &M::f;
    printf("%d %d\n", h(m, 5), std::invoke(&M::k, m));
    printf("%d\n", std::plus<>()(2, 3));
}
