// 128-bit integers
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>
#include <utility>
#include <algorithm>
typedef __int128 S; typedef unsigned __int128 U;
static void put(U v) { std::printf("%016llx%016llx ", (unsigned long long)(v >> 64), (unsigned long long)v); }
static_assert(sizeof(S) == 16 && alignof(U) == 16 && std::is_trivially_copyable<S>::value, "");
static_assert(std::is_same<__int128_t, signed __int128>::value && std::is_same<__uint128_t, __int128 unsigned>::value, "");
static_assert(std::is_same<decltype(S(1) + 1ull), S>::value && std::is_same<decltype(S(1) + U(1)), U>::value && std::is_same<decltype(1.0f * U(1)), float>::value, "");
static_assert(std::is_same<decltype(1 << S(3)), int>::value && std::is_same<decltype(S(3) << 1ul), S>::value, "");
static_assert((U)-1 / 3 % 1000 == 485 && (S)-7 / 2 == -3 && (S)-7 % 2 == -1, "");
constexpr U fact(int n) { return n < 2 ? (U)1 : n * fact(n - 1); }
static_assert(fact(30) / fact(29) == 30 && fact(33) % 1000000007ull == fact(33) - fact(33) / 1000000007ull * 1000000007ull, "");
int over(S) { return 1; } int over(U) { return 2; }
template<class T> int which(T) { return std::is_same<T, S>::value; }
enum E { e = 5 };
struct Row { S a{0}; U b = 0; S c{}; };
S pass(int, S a, char, U b, S c, S d) { return a - (S)b * c + d; }
int main() {
    const std::uint64_t w[] = {0, 1, 2, 3, 10, 0xffffffffu, 0x100000001u, 0x7fffffffffffffffu, 0x8000000000000000u, 0xfffffffffffffffdu, 0xffffffffffffffffu};
    std::uint64_t h = 0;
    for (auto a : w) for (auto b : w) for (auto c : w) for (auto d : w) {
        U x = (U)a << 64 | b, y = (U)c << 64 | d; S p = x, q = y;
        U r[] = {x + y, x - y, x * y, x & y, x | y, x ^ y, ~x, -x, x << (d & 127), x >> (d & 127), (U)(p >> (d & 127)), y ? x / y : 0, y ? x % y : 0,
                 q && !(q == -1 && x << 1 == 0) ? (U)(p / q) : 0, q && !(q == -1 && x << 1 == 0) ? (U)(p % q) : 0, x * d, d ? x / d : 1, d ? x % d : 1, (U)(p * (long long)d), (U)(p + (int)d)};
        for (U v : r) h = (h ^ (std::uint64_t)v ^ (std::uint64_t)(v >> 64) * 31) * 0x100000001b3u;
        h = h * 131 + ((x < y) | (x <= y) << 1 | (p > q) << 2 | (p >= q) << 3 | (x == y) << 4 | (x != y) << 5 | (p < (long long)d) << 6 | (p == (int)d) << 7);
        double f = (double)x, g = (double)p; float k = (float)(d & 1 ? x >> 1 : x); long double l = (long double)p;
        std::uint64_t z; __builtin_memcpy(&z, &f, 8); h = h * 31 + z; __builtin_memcpy(&z, &g, 8); h = h * 31 + z; unsigned t; __builtin_memcpy(&t, &k, 4); h = h * 31 + t; h = h * 31 + (std::uint64_t)(long long)(l / 1e25L);
    }
    std::printf("%016llx\n", (unsigned long long)h);
    put(1e30); put((S)-1e30); put((U)3.99f); put(e + (S)1); put(true + (U)1); put('a' * (S)-1); std::puts("");
    S i = 0; int n = 0; for (S k = 1; k <= 1000; ++k) { i += k; n += k & 1; } put(i--); put(++i); put(n); std::puts("");
    long long s = 5; s += (S)7; s <<= (S)2; double t = 1.5; t *= (S)4; unsigned char ch = 250; ch += (U)10; std::printf("%lld %g %d\n", s, t, ch);
    std::printf("%d %d %d %d %d\n", over((S)1), over((U)1), which((S)1), !i, i && n ? 1 : 0);
    bool c = n > 3; put(c ? i : 0); put(c ? 1 : (U)2); std::printf("%g\n", c ? i : 0.5);
    std::vector<S> v{3, 1, 2}; std::sort(v.begin(), v.end()); put(v[0] * 100 + v[1] * 10 + v[2]); put(std::max<S>(v[2], 9)); std::pair<S, int> pr(4, 2), pq(4, 3); std::printf("%d\n", pr < pq);
    Row r; r.a = -5; r.b = 7; put(r.a * r.b + r.c); put(pass(1, 100, 'x', 3, 4, -(S)1 << 90)); std::puts("");
    int arr[4] = {1, 2, 3, 4}; std::printf("%d %d\n", arr[(U)2], *(arr + (S)1)); int *q = arr; q += (S)3; std::printf("%d %d\n", *q, __builtin_popcountll((std::uint64_t)((U)255 << 56)));
}
