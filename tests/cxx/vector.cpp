#include <vector>
#include <algorithm>
#include <cstdio>
int main() {
    std::vector<int> v;
    for (int i = 0; i < 10; i++)
        v.push_back(i * 7 % 10);
    std::sort(v.begin(), v.end());
    for (int x : v)
        printf("%d ", x);
    printf("\n");
    std::vector<double> d(5, 1.5);
    d.insert(d.begin() + 2, 9.0);
    d.erase(d.begin());
    for (auto x : d)
        printf("%g ", x);
    printf("%zu\n", d.size());
}
