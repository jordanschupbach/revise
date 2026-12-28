extern "C" int printf(const char *, ...);
struct P {
    int x, y;
    constexpr int sum() const { return x + y; }
};
template <int N> struct I {
    static constexpr int v = N;
};
int main() {
    constexpr bool dw = sizeof(long long) == 8;
    constexpr int wb = 32;
    constexpr int sb = dw ? wb : 0;
    constexpr P p{3, 4};
    constexpr int s = p.sum();
    constexpr int t = p.x * 2;
    const int k = 5;
    int a[k + t];
    constexpr int arr[] = {1, 2, 3};
    constexpr int m = arr[1];
    static constexpr P q{5, 6};
    constexpr const P &r = q;
    constexpr const int *pp = &q.y;
    printf("%d %d %d %d %d %d %d %d %d\n", sb, s, t, (int)sizeof a, I<sb>::v, I<p.sum() + m>::v, I<arr[2]>::v, r.y,
           *pp);
    constexpr auto f = [](int z) { return z * 3; };
    constexpr int g = f(4);
    printf("%d %d\n", g, I<f(2)>::v);
}
