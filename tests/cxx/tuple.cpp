#include <tuple>
#include <string>
#include <cstdio>
int main() {
    int i = 3;
    std::string s = "abc";
    std::tuple<int &&> t(std::move(i));
    std::tuple<std::string &&> u(std::move(s));
    auto q = std::forward_as_tuple(std::move(s), i);
    std::tuple<int, double> v(1, 2.5);
    printf("%d %s %g\n", std::get<0>(t), std::get<0>(q).c_str(), std::get<1>(v));
}
