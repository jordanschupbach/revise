// Every operator on vectors of every type and size, with values the compiler cannot see.
// flags: -std=c++20
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>

template <class T, int N> using Vec __attribute__((vector_size(N))) = T;
template <class T> using Int = std::conditional_t<sizeof(T) == 1, signed char, std::conditional_t<sizeof(T) == 2, short, std::conditional_t<sizeof(T) == 4, int, long long>>>;

static unsigned long long hash;
static void mix(const void *p, int n) {
    const unsigned char *c = (const unsigned char *)p;
    while (n--) hash = (hash ^ *c++) * 1099511628211u;
}
template <class V> __attribute__((noinline)) void show(V v) { mix(&v, sizeof v); }
template <class V> __attribute__((noinline)) V opaque(V v) { return v; }
static volatile int one = 1;

template <class T> constexpr T value(int i) {
    using L = std::numeric_limits<T>;
    if constexpr (std::is_floating_point_v<T>) {
        const T v[] = {1.5f, -0.0f, 0.0f, -2.25f, 1e6f, 3, -7, 0.125f, 2, 2, -1000, 9.75f};
        return v[i % 12];
    } else if constexpr (std::is_signed_v<T>) {
        const int v[] = {1, 0, -1, 5, 7, -6, 3, 11, -9, 4, 2, 10, -11};
        return T(v[i % 13]);
    } else {
        const T v[] = {0, 1, L::max(), T(L::max() / 2), T(L::max() / 2 + 1), 5, 77, T(L::max() - 3), 100, 2, 31};
        return v[i % 11];
    }
}

template <class T, int N> constexpr Vec<T, N> fill(int from) {
    Vec<T, N> v = {};
    T a[N / sizeof(T)] = {};
    for (int i = 0; i < int(N / sizeof(T)); i++) a[i] = value<T>(from + i);
    return __builtin_bit_cast(Vec<T, N>, a);
}

template <class M, class V> constexpr V pick(M m, V a, V b) {
#ifdef __clang__ // its ?: is not constexpr
    return __builtin_bit_cast(V, (__builtin_bit_cast(M, a) & m) | (__builtin_bit_cast(M, b) & ~m));
#else
    return m ? a : b;
#endif
}

template <class T, int N> struct Results {
    using V = Vec<T, N>;
    using M = Vec<Int<T>, N>;
    V v[16];
    M m[16];
};

template <class T, int N> constexpr Results<T, N> all(Vec<T, N> a, Vec<T, N> b, T s, int n) {
    using V = Vec<T, N>;
    Results<T, N> r = {};
    int i = 0, j = 0;
    r.v[i++] = a + b;
    r.v[i++] = a - b;
    r.v[i++] = a * b;
    r.v[i++] = s - a;
    r.v[i++] = -a;
    r.v[i++] = pick<Vec<Int<T>, N>, V>(a < b, a, b);
    r.v[i++] = pick<Vec<Int<T>, N>, V>(a == s, b, a);
    if constexpr (std::is_integral_v<T>) {
        V d = pick<Vec<Int<T>, N>, V>(b == 0, V{} + T(3), b);
        r.v[i++] = a / d;
        r.v[i++] = a % d;
        r.v[i++] = (a & b) | (~a ^ s);
        r.v[i++] = ~a & b;
        r.v[i++] = a >> n;
        r.v[i++] = a >> T(2);
        if constexpr (std::is_unsigned_v<T>) {
            r.v[i++] = a << n;
            r.v[i++] = a << T(1);
            r.v[i++] = a >> (b & T(3));
        }
        r.m[j++] = !a;
        r.m[j++] = a && b;
        r.m[j++] = a || b;
    } else {
        r.v[i++] = a / (b * b + 1);
        r.v[i++] = a / s;
    }
    r.m[j++] = a == b;
    r.m[j++] = a != b;
    r.m[j++] = a < b;
    r.m[j++] = a <= b;
    r.m[j++] = a > b;
    r.m[j++] = a >= b;
    r.m[j++] = a > s;
    r.m[j++] = !(a > s) & (b <= a);
    r.v[15] = a;
    r.v[15] += b;
    r.v[15] *= T(2);
    r.v[15] += T(1);
    return r;
}

template <class R> bool same(const R &a, const R &b) { return !std::memcmp(&a, &b, sizeof a); }

template <class T, int N> void check(const char *name) {
    hash = 14695981039346656037u;
    int wrong = 0;
    static constexpr Results<T, N> k = all<T, N>(fill<T, N>(0), fill<T, N>(3), T(5), 1);
    for (int i = 0; i < 12; i++) {
        auto a = opaque(fill<T, N>(i * one)), b = opaque(fill<T, N>(3 * i + 3 * one));
        Results<T, N> r = all<T, N>(a, b, T(5 * one), one);
        for (auto &x : r.v) show(x);
        for (auto &x : r.m) show(x);
#ifndef __clang__ // makes 1 instead of -1 of && and || in constants
        if (!i) wrong += !same(r, k);
#endif
    }
    std::printf("%s %d: %016llx %s\n", name, N, hash, wrong ? "differs from constant evaluation" : "ok");
}
template <class T> void sizes(const char *name) { check<T, 8>(name); check<T, 16>(name); check<T, 32>(name); check<T, 64>(name); }

// NaN is not equal, not less and not greater
template <class T> void nans() {
    T n = std::numeric_limits<T>::quiet_NaN() * one, f = std::numeric_limits<T>::infinity();
    using V = Vec<T, 32 / sizeof(T) * sizeof(T)>;
    V a = {n, 1, f, -f}, b = {n, n, f, f};
    hash = 0;
    show(a == b); show(a != b); show(a < b); show(a <= b); show(a > b); show(a >= b); show(!a);
    std::printf("nan: %016llx\n", hash);
}

// more vectors than registers, alive across calls
__attribute__((noinline)) Vec<float, 16> twice(Vec<float, 16> v, int) { return v + v; }
__attribute__((noinline)) void many(Vec<float, 16> *p, int n) {
    Vec<float, 16> v[20];
    for (int i = 0; i < 20; i++) v[i] = p[i % n] + float(i);
    Vec<float, 16> a = v[0], b = v[1], c = v[2], d = v[3], e = v[4], f = v[5], g = v[6], h = v[7], i = v[8], j = v[9], k = v[10], l = v[11], m = v[12], o = v[13], q = v[14], r = v[15], s = v[16], t = v[17];
    double x = p[0][0];
    for (int z = 0; z < n; z++) {
        a = twice(b, z) - a; b += c * d; c -= e; d = f + g; e = h - i; f = j * 0.5f; g = k + a; h = l - b; i = m + c; j = o - d;
        k = q + e; l = r - f; m = s + g; o = t - h; q = a - i; r = b * 0.25f; s = c + d; t = e - f; x += a[1];
    }
    hash = 0;
    show(a + b); show(c + d); show(e + f); show(g + h); show(i + j); show(k + l); show(m + o); show(q + r); show(s + t);
    std::printf("many: %016llx %g\n", hash, x);
}

// parts of vectors
struct Pair { Vec<int, 16> a; Vec<int, 16> b; };
__attribute__((noinline)) Pair swap(Pair p) { return {p.b, p.a}; }
struct One { Vec<double, 16> v; };
__attribute__((noinline)) One half(One o, double by) { o.v *= by; o.v[1] += 1; return o; }
void parts() {
    Vec<int, 16> a = {one, 2, 3, 4}, b = {5, 6, 7, 8 * one};
    a[1] = 9;
    a[3 * one] = 10;
    Pair p = swap({a, b});
    std::printf("%d %d %d %d %d\n", p.a[0], p.a[3], p.b[0], p.b[1], p.b[3]);
    Vec<double, 16> start = {1.5, 2.5 * one};
    One o = half({start}, 2);
    std::printf("%g %g\n", o.v[0], o.v[1]);
    Vec<short, 16> s = (Vec<short, 16>)a;
    s[5] = 77;
    s[0]++;
    a = (Vec<int, 16>)s;
    std::printf("%d %d %d %d\n", a[0], a[1], a[2], a[3]);
    Vec<unsigned char, 16> c = {};
    for (int i = 0; i < 16; i++) c[i] = i * i;
    std::printf("%d %d %d\n", c[3], c[15], c[one]);
}

void shuffles() {
    Vec<float, 16> a = {1.0f * one, 2, 3, 4}, b = {5, 6, 7, 8.0f * one};
    Vec<double, 16> c = {1.0 * one, 2}, d = {3, 4.0 * one};
    Vec<int, 32> w = {one, 2, 3, 4, 5, 6, 7, 8};
    hash = 0;
    show(__builtin_shufflevector(a, b, 0, 1, 4, 5)); show(__builtin_shufflevector(a, b, 2, 3, 6, 7)); show(__builtin_shufflevector(a, b, 0, 4, 1, 5));
    show(__builtin_shufflevector(a, a, 3, 2, 1, 0)); show(__builtin_shufflevector(a, b, 3, 1, 6, 4)); show(__builtin_shufflevector(a, a, 2, 3)); show(__builtin_shufflevector(a, b, 7, 6, 1, 0));
    show(__builtin_shufflevector(c, d, 1, 2)); show(__builtin_shufflevector(c, d, 0, 1, 2, 3)); show(__builtin_shufflevector(c, d, 3, 0));
    show(__builtin_shufflevector(w, w, 0, 1, 2, 3)); show(__builtin_shufflevector(w, w, 7, 6, 5, 4)); show(__builtin_shufflevector(w, w, 7, 6, 5, 4, 3, 2, 1, 0)); show(__builtin_shufflevector(w, w, 0, 2, 4, 6));
    show(__builtin_convertvector(w, Vec<float, 32>)); show(__builtin_convertvector(a, Vec<int, 16>)); show(__builtin_convertvector(a, Vec<double, 32>)); show(__builtin_convertvector(w, Vec<short, 16>));
    show(__builtin_convertvector((Vec<unsigned, 32>)-w, Vec<float, 32>));
    std::printf("shuffles: %016llx\n", hash);
    // pieces of 4 bytes, and bytes moved by every distance
    Vec<signed char, 4> x = {(signed char)one, 2, 3, 4}, y = {5, 6, 7, 8};
    Vec<signed char, 16> z = {(signed char)-one, 2, -3, 4, -5, 6, -7, 8, -9, 10, -11, 12, -13, 14, -15, 16};
    hash = 0;
    show(__builtin_shufflevector(x, y, 0, 1, 2, 3, 4, 5, 6, 7)); show(__builtin_shufflevector(x, y, 4, 5, 6, 7, 0, 1, 2, 3)); show(__builtin_shufflevector(x, y, 0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7, 0, 1, 2, 3));
    show(__builtin_shufflevector(z, z, 4, 5, 6, 7)); show(__builtin_shufflevector(z, z, 12, 13, 14, 15, 0, 1, 2, 3)); show(__builtin_shufflevector(z, z, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0));
    show(__builtin_convertvector(__builtin_shufflevector(z, z, 4, 5, 6, 7), Vec<int, 16>)); show(__builtin_convertvector((Vec<int, 16>)z, Vec<signed char, 4>)); show(x + y); show(x < y); show(x >> one);
    for (int i = 0; i < 8; i++) { show(z >> i * one); show(z << i * one); }
    std::printf("pieces: %016llx\n", hash);
}

// square roots
template <class V> __attribute__((noinline)) V root(V v) {
#if defined __has_builtin && __has_builtin(__builtin_elementwise_sqrt)
    return __builtin_elementwise_sqrt(v);
#else
    for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) v[i] = sizeof v[0] == 4 ? __builtin_sqrtf(v[i]) : __builtin_sqrt(v[i]);
    return v;
#endif
}
void roots() {
    hash = 0;
    show(root(Vec<float, 16>{2.0f * one, 0.25f, 1e-40f, 1e38f})); show(root(Vec<double, 16>{2.0 * one, 1e300}));
    show(root(Vec<float, 32>{1, 2, 3, 4, 5, 6, 7.0f * one, -0.0f})); show(root(Vec<double, 32>{1, 2, 3, 4.5 * one})); show(root(Vec<float, 8>{3.0f * one, 9}));
    Vec<double, 16> bad = root(Vec<double, 16>{-1.0 * one, 4});
    std::printf("roots: %016llx %d %g\n", hash, bad[0] != bad[0], bad[1]);
}

// copies: of variables that have an address, in arrays, and within other types
template <class V, int N> struct Box { char c; V v[N]; short s; };
template <class V> union Either { V v; int i[sizeof(V) / 4]; };
template <class B> __attribute__((noinline)) void copy(B *to, const B *from) { *to = *from; }
template <class B> __attribute__((noinline)) B chosen(const B *b, int n, bool odd) {
    B x = b[0], y = x;
    for (int i = 1; i < n; i++) if (i % 2) y = b[i]; else x = b[i];
    return odd ? y : x;
}
template <class V> __attribute__((noinline)) int element(const V *p, int i) {
    V a[4];
    for (int k = 0; k < 4; k++) a[k] = p[k];
    V b = a[i], c = b;
    c[1] = 50;
    a[i & 1] = c;
    Either<V> e = {b}, f = e;
    f.i[2] += one;
    e = f;
    auto sum = [=] { return a[i & 1][1] * 100 + b[i] * 10 + (int)e.v[sizeof(V) / 4 - 1]; };
    auto again = sum;
    return again();
}
template <class V> void copies() {
    V v[4] = {};
    for (int i = 0; i < 4; i++) for (unsigned k = 0; k < sizeof(V) / sizeof v[0][0]; k++) v[i][k] = i * 20 + k * one;
    Box<V, 3> b[3], to;
    std::memset(b, 0, sizeof b);
    std::memset(&to, 0, sizeof to);
    for (int i = 0; i < 3; i++) { b[i].c = (char)i; b[i].s = (short)-i; for (int k = 0; k < 3; k++) b[i].v[k] = v[(i + k) % 4]; }
    hash = 0;
    copy(&to, &b[1]); mix(&to.c, 1); mix(to.v, sizeof to.v); mix(&to.s, 2);
    for (int odd = 0; odd < 2; odd++) { to = chosen(b, 3, odd); mix(&to.c, 1); mix(to.v, sizeof to.v); mix(&to.s, 2); show(chosen(v, 4, odd)); }
    std::printf("copies: %016llx %d %d\n", hash, element(v, 0), element(v, 3));
}

int main() {
    sizes<signed char>("signed char"); sizes<unsigned char>("unsigned char"); sizes<short>("short"); sizes<unsigned short>("unsigned short");
    sizes<int>("int"); sizes<unsigned>("unsigned"); sizes<long long>("long long"); sizes<unsigned long long>("unsigned long long");
    sizes<float>("float"); sizes<double>("double");
    nans<float>(); nans<double>();
    Vec<float, 16> p[3] = {{1.0f * one, 2, 3, 4}, {0.5f, 1, 0.25f, 2}, {3, 1, 2, 5}};
    many(p, 3);
    parts();
    shuffles();
    roots();
    copies<Vec<int, 16>>(); copies<Vec<float, 32>>(); copies<Vec<unsigned short, 16>>(); copies<Vec<int, 8>>();
}
