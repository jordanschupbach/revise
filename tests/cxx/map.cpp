#include <map>
#include <string>
#include <cstdio>
int main() {
    std::map<std::string, int> m;
    m["b"] = 2;
    m["a"] = 1;
    m.insert({"c", 3});
    for (auto &p : m)
        printf("%s=%d\n", p.first.c_str(), p.second);
    m.erase("b");
    printf("%zu %d\n", m.size(), (int)m.count("b"));
    for (auto &[k, v] : m)
        printf("%s %d\n", k.c_str(), v);
}
