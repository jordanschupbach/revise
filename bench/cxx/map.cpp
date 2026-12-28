/* std::map and std::unordered_map: insert, find, erase, iterate */
#include <cstdio>
#include <map>
#include <unordered_map>
int main() {
    std::map<unsigned, unsigned> m;
    std::unordered_map<unsigned, unsigned> u;
    unsigned x = 7, h = 0;
    for (int i = 0; i < 60000; i++) { x = x * 1664525u + 1013904223u; m[x >> 14] += i; u[x >> 14] ^= i; }
    for (int i = 0; i < 200000; i++) {
        x = x * 1664525u + 1013904223u;
        auto a = m.find(x >> 14);
        auto b = u.find(x >> 14);
        if (a != m.end()) h += a->second;
        if (b != u.end()) h ^= b->second;
    }
    for (int i = 0; i < 20000; i++) { x = x * 1664525u + 1013904223u; h += m.erase(x >> 14) + u.erase(x >> 14); }
    for (const auto &[k, v] : m) h = h * 31 + k + v;
    std::printf("%u %zu %zu\n", h, m.size(), u.size());
}
