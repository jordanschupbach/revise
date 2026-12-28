/* std::sort and std::stable_sort with and without a comparison object */
#include <algorithm>
#include <cstdio>
#include <vector>
struct Item { unsigned key; float weight; };
int main() {
    std::vector<unsigned> a(300000);
    std::vector<Item> b(150000);
    unsigned x = 1;
    for (auto &v : a) v = x = x * 1664525u + 1013904223u;
    for (auto &v : b) { x = x * 1664525u + 1013904223u; v = {x >> 8, (float)(x & 255)}; }
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end(), [](const Item &l, const Item &r) { return l.weight != r.weight ? l.weight < r.weight : l.key < r.key; });
    std::stable_sort(b.begin(), b.end(), [](const Item &l, const Item &r) { return l.key > r.key; });
    unsigned h = 0;
    for (std::size_t i = 0; i < a.size(); i += 1000) h = h * 31 + a[i];
    for (std::size_t i = 0; i < b.size(); i += 1000) h = h * 31 + b[i].key;
    std::printf("%u %zu\n", h, (std::size_t)(std::lower_bound(a.begin(), a.end(), 1u << 31) - a.begin()));
}
