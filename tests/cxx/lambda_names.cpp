/* flags: -std=c++20 */
// What [=] and [&] capture when names inside the lambda hide those outside.
#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

struct T { int id; };
template <class F> int *pick(int *p, F f) { return f(p[1]) ? p + 1 : p; }

template <class T, class F> auto sum(const std::vector<T> &v, F f) {
    T n{};
    for (auto &x : v) n += f(x);
    return n;
}
template <class T> int generic(T k) {
    std::vector<T> v{1, 2, 3};
    auto n = sum(v, [&](const T &n) { return n * k; });
    auto *p = &n;
    return [=](auto... n) { return (*p + ... + n); }(1, 2);
}

int main() {
    // The outer variable has no type yet.
    std::vector<T> v{{1}, {2}};
    auto t = std::find_if(v.begin(), v.end(), [&](const T &t) { return t.id == 2; });
    int a[2] = {1, 2};
    auto *p = pick(a, [&](int p) { return p == 2; });
    const auto q = pick(a, [=](int q) { return q == 2; });
    auto &r = *pick(a, [&](auto r) { return r == 2; });
    auto s = [&] { auto s = 5; return s; }();
    std::printf("%d %d %d %d %d\n", t->id, *p, *q, r, s);

    // Parameters are not captured.
    auto only = std::make_unique<int>(1);
    char big[100] = {3};
    auto f = [=](int only, char big = 4) { return only + big; };
    auto g = [=](const int *only, int big[2]) { return *only + big[1]; };
    std::printf("%zu %d %zu %d\n", sizeof f, f(1), sizeof g, g(a, a));

    // What their defaults and types mention is not hidden.
    int m = 7;
    auto h = [&](int x, int (*y)(int m), decltype(x) z = sizeof(big)) { return y(x) + z + m; };
    std::printf("%d %d %d\n", h(1, [](int m) { return m; }), generic(2), *only + big[0]);

    // Nor are variables of the lambda itself, where they hide the outer ones.
    auto i = std::make_unique<int>(5), j = std::make_unique<int>(6);
    int k = 8;
    const int n = 2;
    auto own = [=](int x) {
        int i = x + k;
        for (int j = 0; j < 3; j++) i += j;
        for (auto j : v) { i += j.id; }
        if (std::size_t j = i) i += (int)j;
        for (int j = 0; j < 2; j++) { const auto i = j; x += i; }
        return [=](int j) { int k = j; return i + k + x; }(1);
    };
    struct Both { std::vector<T> v; int k; };
    std::printf("%d %d\n", own(1), sizeof own == sizeof(Both));

    // Elsewhere the outer ones are meant.
    auto outer = [&] {
        int s = 0;
        { int k = 1; s += k; }
        s += k;
        for (auto v : v) s += v.id;
        for (int k = 0; k < 2; k++) s += k;
        int a = k + (k > 3 ? [](int k) { return k; }(2) : 0);
        int n[n] = {k, a};
        { int big = 1; s += big; }
        return s + n[0] + n[1] + *j;
    };
    std::printf("%d\n", outer());
}
