/* flags: -std=c++26 */
#include <array>
#include <cstdio>
#include <numeric>
#include <simd>
#include <span>
namespace simd = std::simd;
template <class T, class A> void show(const char *what, const simd::basic_vec<T, A> &v) {
    std::printf("%s:", what);
    for (int i = 0; i < v.size(); i++) std::printf(" %g", (double)v[i]);
    std::puts("");
}
template <class T, int N> void arith() {
    using V = simd::vec<T, N>;
    V a([](int i) { return T(i + 1); }), b = T(3);
    show("sum", a + b);
    show("mix", a * b - a / b);
    a += b;
    show("neg", -a + T(2) * b);
    show("min", simd::min(a, b + T(2)));
    show("pick", simd::select(a > b + T(1), a, b));
    auto m = a > T(5);
    std::printf("%d %d %d %d %g %g\n", simd::reduce_count(m), (int)any_of(m), (int)all_of(m), (int)none_of(m), (double)simd::reduce(a), (double)simd::reduce_max(a));
    if (any_of(m)) std::printf("first %d last %d\n", simd::reduce_min_index(m), simd::reduce_max_index(m));
}
template <class T> void bits() {
    simd::vec<T, 8> a([](int i) { return T(i * 37 + 5); });
    show("bits", (a & T(0x3c)) | (a ^ T(1)));
    show("shift", (a >> 1) + (a << 2));
    show("mod", a % T(7));
    show("not", ~a & T(0x7f));
}
/* the same sum with loads, a remainder and a mask */
static float dot(std::span<const float> x, std::span<const float> y) {
    using V = simd::vec<float>;
    V s = 0.f;
    std::size_t i = 0;
    for (; i + V::size() <= x.size(); i += V::size()) s += simd::unchecked_load<V>(x.subspan(i)) * simd::unchecked_load<V>(y.subspan(i));
    float r = simd::reduce(s);
    if (i < x.size()) r += simd::reduce(simd::partial_load<V>(x.subspan(i)) * simd::partial_load<V>(y.subspan(i)));
    return r;
}
constexpr int squares() { simd::vec<int, 5> v([](int i) { return i * i; }); return simd::reduce(v); }
static_assert(squares() == 30);
static_assert(all_of(simd::vec<int, 4>([](int i) { return i << 10; }) >> 10 == simd::vec<int, 4>([](int i) { return i; })));
static_assert(sizeof(simd::vec<float, 4>) == 16 && simd::vec<short, 11>::size() == 11);
int main() {
    arith<int, 4>();
    arith<float, 7>();
    arith<double, 3>();
    arith<short, 16>();
    arith<long long, 1>();
    bits<unsigned char>();
    bits<int>();
    std::array<float, 23> x, y;
    std::iota(x.begin(), x.end(), 1.f);
    std::iota(y.begin(), y.end(), -4.f);
    std::printf("dot %g\n", (double)dot(x, y));
    simd::vec<int, 8> v([](int i) { return 10 * i; });
    show("reverse", simd::permute(v, [](int i, int n) { return n - 1 - i; }));
    auto [lo, hi] = simd::chunk<4>(v);
    show("lo", lo);
    show("hi", hi);
    show("cat", simd::cat(hi, lo, simd::vec<int, 1>(7)));
    show("float", simd::vec<float, 8>(v) / 4.f);
    std::array<int, 8> out{};
    simd::unchecked_store(v + 1, out);
    simd::partial_store(-v, std::span(out).first(3));
    for (int i : out) std::printf("%d ", i);
    std::puts("");
    simd::vec<long, 1> one = 5;
    simd::vec<long, 2> two([](int i) { return i + 7L; });
    show("odd", simd::cat(one, two));
}
