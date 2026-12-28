#include <optional>
#include <variant>
#include <any>
#include <tuple>
#include <array>
#include <numeric>
#include <string>
#include <cstdio>
int main() {
    std::optional<int> o;
    printf("%d\n", o.value_or(4));
    o = 5;
    printf("%d\n", *o);
    std::variant<int, std::string> v = "hey";
    printf("%zu %s\n", v.index(), std::get<1>(v).c_str());
    std::visit([](auto &&x) { printf("%d\n", (int)(sizeof x / sizeof(std::string))); }, v);
    std::any a = 3;
    printf("%d\n", std::any_cast<int>(a));
    std::array<int, 4> r{1, 2, 3, 4};
    printf("%d\n", std::accumulate(r.begin(), r.end(), 0));
    auto [p, q] = std::make_tuple(1, 2.5);
    printf("%d %g\n", p, q);
    std::apply([](int x, double y) { printf("%g\n", x + y); }, std::make_tuple(1, 2.5));
}
