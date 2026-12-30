/* flags: -std=c++20 */
#include <cstdio>
#include <type_traits>
/* GNU vector types */
typedef int V4 __attribute__((vector_size(16)));
using F4 [[gnu::vector_size(16)]] = float;
template <class T, int N> using Vec [[gnu::vector_size(N * sizeof(T))]] = T;
static_assert(std::is_same_v<V4, Vec<int, 4>> && !std::is_same_v<V4, Vec<unsigned, 4>> && sizeof(V4) == 16 && alignof(V4) == 16);
static_assert(!std::is_class_v<V4> && !std::is_arithmetic_v<V4> && std::is_trivially_copyable_v<V4>);

template <class T, class V> void show(const char *s, V v) {
    std::printf("%s", s);
    for (unsigned i = 0; i < sizeof(V) / sizeof(T); i++) std::printf(" %g", (double)v[i]);
    std::printf("\n");
}
constexpr V4 twice(V4 v) { return v + v; }
static_assert(twice(V4{1, 2, 3, 4})[2] == 6);
constexpr V4 table = {1, 2};
static_assert(table[1] == 2 && table[3] == 0);

int calls;
V4 once() { calls++; return V4{4, 3, 2, 1}; }
int pick(V4) { return 1; }
int pick(F4) { return 2; }

int main() {
    V4 a = {1, 2, 3, 4}, b = {5, 6, 7, 8};
    F4 f = {1.5f, 2.5f, -3.5f, 0};
    show<int>("add", a + b);
    show<int>("mix", a * 2 - b / 2 % 3);
    show<int>("bits", (a & 6) | (b ^ a) | ~a);
    show<int>("shift", (b << 1) >> a);
    show<float>("float", -f * 2.0f + f);
    show<int>("less", a < 3);
    show<int>("equal", f == F4{1.5f, 0, -3.5f, 1});
    show<int>("pick", a > 2 ? a : b);
    show<int>("not", !V4{0, 1, 0, 2});
    a[1] = 9;
    a += b;
    a[0]++;
    show<int>("assign", a);
    show<int>("once", once() * once());
    show<int>("shuffle", __builtin_shufflevector(a, b, 0, 4, 1, 5));
    show<int>("half", __builtin_shufflevector(a, a, 2, 3));
    show<float>("convert", __builtin_convertvector(b, F4));
    show<int>("cast", (V4)F4{1.0f, 0, 0, 0});
    show<char>("bytes", (Vec<char, 16>)V4{0x01020304, 5});
    V4 *p = &a, c[2] = {{1}, {2, 3}};
    show<int>("pointer", *p + c[1]);
    std::printf("%d %d %d\n", calls, pick(a), pick(f));
}
