// a function that is known only from friend declarations, and defined in a later one
#include <stdio.h>
struct R;
struct Y { short y; friend constexpr R operator/(const Y &a, int m) noexcept; friend int twice(const Y &); friend int after(const Y &); };
struct Z { friend constexpr R operator/(const Y &a, int m) noexcept; };
struct R {
    short y; unsigned char m;
    friend constexpr R operator/(const Y &a, int m) noexcept { return {a.y, (unsigned char)m}; }
    friend int twice(const Y &a) { return 2 * a.y; }
};
struct Q { friend int after(const Y &); };
int after(const Y &a) { return a.y + 1; }
int main(int c, char **) {
    Y y{(short)(1999 + c)};
    R r = y / (c + 1);
    printf("%d %d %d %d\n", r.y, r.m, twice(y), after(y));
}
