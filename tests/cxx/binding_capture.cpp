/* flags: -std=c++20 */
// structured bindings in lambdas: a copy is a copy of the element, also where the name stands for a reference
#include <cstdio>
#include <functional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

struct P { int a; const char *b; };
struct Bits { unsigned x : 3, y : 5; };
struct Count {
    static int copies;
    int v;
    Count(int n) : v(n) {}
    Count(const Count &o) : v(o.v) { copies++; }
};
int Count::copies;

template <class T> int in_template(T t) {
    auto &[a, b] = t;
    auto f = [=] { return a * 100 + b; };
    auto g = [&] { return a * 100 + b; };
    a = 9;
    return f() * 10000 + g();
}

int main() {
    std::vector<std::function<void()>> all;
    enum class K { a = 42, b = 54 };
    for (auto [name, side] : {std::pair{1, K::a}, std::pair{2, K::b}})
        if (name) all.push_back([=] { std::printf("%d %d\n", name, static_cast<int>(side)); });
    for (auto [name, side] : {std::pair{3, K::a}, std::pair{4, K::b}}) {
        all.push_back([name, side] { std::printf("%d %d\n", name, static_cast<int>(side)); });
        all.push_back([n = name, s = side] { std::printf("%d %d\n", n, static_cast<int>(s)); });
    }
    for (auto &f : all) f();

    std::pair<int, std::string> p{1, "one"};
    auto &[n, s] = p; // a copy, although the names refer to p
    auto copy = [=] { return s + std::to_string(n); };
    auto ref = [&] { return s + std::to_string(n); };
    auto mixed = [=, &n] { return s + std::to_string(n); };
    n = 2;
    s = "two";
    std::printf("%s %s %s\n", copy().c_str(), ref().c_str(), mixed().c_str());

    P q{3, "three"};
    auto &[qa, qb] = q; // a class without get()
    auto pc = [=] { return qa; };
    auto pd = [qb] { return qb; };
    auto pr = [&qa] { return ++qa; };
    q.a = 4;
    q.b = "four";
    std::printf("%d %s", pc(), pd());
    pr();
    std::printf(" %d\n", q.a);

    int arr[3] = {1, 2, 3};
    auto &[x, y, z] = arr;
    auto ac = [=] { return x * 100 + y * 10 + z; };
    auto ar = [&] { return x * 100 + y * 10 + z; };
    arr[1] = 7;
    std::printf("%d %d\n", ac(), ar());

    auto [u, v] = std::tuple{5, 6.5};
    auto count = [u, v]() mutable { u++; v += 1; return u + v; }; // changes its own copies
    std::printf("%g", count());
    std::printf(" %g", count());
    std::printf(" %d %g\n", u, v);

    auto nested = [=] { return [=] { return u * 2 + n; }; }; // through a lambda in a lambda
    n = 50;
    std::printf("%d\n", nested()());
    auto generic = [=](auto k) { return u * k + n; };
    n = 60;
    std::printf("%d\n", generic(2));

    Bits bits{5, 17};
    auto [bx, by] = bits;
    auto bf = [=] { return bx * 100 + by; };
    std::printf("%d\n", static_cast<int>(bf()));

    std::pair<Count, Count> c{1, 2};
    auto &[c1, c2] = c;
    Count::copies = 0;
    auto one = [c1] { return c1.v; }; // copies one element, not the whole pair
    std::printf("%d %d\n", one(), Count::copies);

    std::printf("%zu %zu\n", sizeof(pd), sizeof(pc));
    [=] { static_assert(std::is_same_v<decltype(u), int>); (void)u; }();
    static int st = 3;
    static auto [s1, s2] = std::pair{st, 4};
    auto fs = [=] { return s1 + s2; }; // needs no capture
    s1 = 10;
    std::printf("%d\n", fs());
    std::printf("%d %d\n", in_template(std::pair{1, 2}), in_template(P{1, nullptr}.a ? std::tuple{3, 4} : std::tuple{0, 0}));
}
