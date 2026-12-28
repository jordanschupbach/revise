#include <string>
#include <cstdio>
int main() {
    std::string s = "hello";
    s += " world";
    s.append(3, '!');
    printf("%s %zu\n", s.c_str(), s.size());
    std::string t = s.substr(2, 5) + "x" + std::to_string(42);
    printf("%s %d %d\n", t.c_str(), (int)t.find('o'), s < t);
    std::string big(100, 'a');
    big = big + t;
    printf("%zu %c\n", big.size(), big.back());
}
