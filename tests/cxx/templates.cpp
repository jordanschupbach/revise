extern "C" int printf(const char *, ...);
template <class T> T mx(T a, T b) { return a < b ? b : a; }
template <class T, int N> struct Arr {
    T v[N];
    int size() const { return N; }
    T &operator[](int i) { return v[i]; }
};
template <class... Ts> int cnt(Ts... ts) { return sizeof...(ts); }
template <class... Ts> auto sum(Ts... ts) { return (ts + ...); }
template <class T> struct is_ptr {
    static constexpr bool value = false;
};
template <class T> struct is_ptr<T *> {
    static constexpr bool value = true;
};
constexpr int fact(int n) { return n < 2 ? 1 : n * fact(n - 1); }
int main() {
    Arr<int, fact(3)> a;
    for (int i = 0; i < a.size(); i++)
        a[i] = i * i;
    static_assert(is_ptr<int *>::value && !is_ptr<int>::value, "x");
    printf("%d %g %d %d %d %d\n", mx(3, 4), mx(2.5, 1.5), a[5], a.size(), cnt(1, 2.0, 'c'), sum(1, 2, 3));
    return 0;
}
