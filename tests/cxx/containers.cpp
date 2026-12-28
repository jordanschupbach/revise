#include <unordered_map>
#include <set>
#include <list>
#include <deque>
#include <string>
#include <cstdio>
int main() {
    std::unordered_map<std::string, int> m;
    for (int i = 0; i < 100; i++)
        m["k" + std::to_string(i)] = i;
    int s = 0;
    for (auto &p : m)
        s += p.second;
    printf("%d %d\n", s, m.at("k7"));
    std::set<int> t{3, 1, 2, 3};
    for (int x : t)
        printf("%d ", x);
    std::list<int> l{5, 4};
    l.push_front(6);
    l.sort();
    for (int x : l)
        printf("%d ", x);
    std::deque<int> d;
    for (int i = 0; i < 1000; i++)
        d.push_back(i);
    d.pop_front();
    printf("%d %zu\n", d.front(), d.size());
}
