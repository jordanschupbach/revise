#include <optional>
#include <cstdio>
int main() {
    std::optional<int> a(5);
    std::optional<int> b = 6;
    b = a;
    printf("%d\n", *b);
    b = 7;
    printf("%d %d\n", *b, *a);
}
