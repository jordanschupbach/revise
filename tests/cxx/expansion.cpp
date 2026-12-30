/* flags: -std=c++26 */
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
/* "template for", structured binding packs and pack indexing */
struct P { int a; const char *b; double c; };
static void show(int i) { std::printf("int %d\n", i); }
static void show(const char *s) { std::printf("str %s\n", s); }
static void show(double d) { std::printf("dbl %.1f\n", d); }

template <class T> void members(const T &t) {
    template for (const auto &m : t) show(m);
}
template <class... T> void args(T... t) {
    template for (auto x : {t..., 7}) { if constexpr (sizeof x == 1) continue; show(x); }
}
template <class T> auto sum(const T &t) {
    auto [first, ...rest] = t;
    return (first + ... + rest);
}
template <class T> void middle(T &&t) {
    auto &[a, ...m, z] = t;
    std::printf("%zu between\n", sizeof...(m));
    ((m = 0), ...);
}
template <class... T> void pick(T &&...t) {
    T...[0] x = static_cast<T...[0] &&>(t...[0]);
    show(x);
    show(t...[sizeof...(t) - 1]);
}
struct Noisy { int i; ~Noisy() { std::printf("~%d\n", i); } };

int main() {
    P p{1, "two", 3.0};
    members(p);
    args(1, 'x', "s");
    std::printf("%d %.1f\n", sum(std::tuple{1, 2, 3}), sum(std::pair{1, 2.5}));
    int a[4] = {1, 2, 3, 4};
    middle(a);
    std::printf("%d %d %d %d\n", a[0], a[1], a[2], a[3]);
    pick(5, 'c', "last");
    static constexpr int v[] = {10, 20, 30};
    int n = 0;
    template for (constexpr int x : v) { if (x == 30) break; n += std::integral_constant<int, x>::value; }
    std::printf("%d\n", n);
    template for (const Noisy &q : {Noisy{1}, Noisy{2}}) { std::printf("%d\n", q.i); }
    template for (auto x : {}) show(x);
    int _ = 1;
    int _ = 2;
    auto [_, s] = std::pair{1, std::string("placeholder")};
    show(s.c_str());
    if (auto [ok, val] = std::pair{true, 9}; ok) show(val);
}
