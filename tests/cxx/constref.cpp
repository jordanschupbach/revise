/* flags: -std=c++17 */
/* References to static objects, and the temporaries of constexpr variables, in constant expressions. */
#include <cstdio>
#include <initializer_list>

static int arr[2] = {1, 2};
struct S { int a, b; };
static S s{3, 4};
constexpr auto list = {1, 2, 3, 4};
static_assert(list.begin()[2] == 3 && list.end()[-1] == 4);
typedef const int Three[3];
constexpr Three &three = Three{11, 22, 33};
static_assert(three[1] == 22);
constexpr int one() { return 1; }
template <class T> struct Size { static constexpr const auto &value = one(); int a[value + 1]; };

int main() {
    auto &r = arr;
    int &m = s.b, &m2 = m;
    static_assert(&r[1] == &arr[1] && &m == &s.b && &m2 == &m);
    auto &[x, y] = s;
    static_assert(&x == &s.a && &y != &x);
    static constexpr S k{5, 6};
    const auto &[k1, k2] = k;
    static_assert(k1 == 5 && k2 == 6);
    auto l = [&] { m2++; return r[0]; };
    int v = l();
    printf("%d %d %d\n", v, s.b, (int)sizeof(Size<int>) / (int)sizeof(int));
}
