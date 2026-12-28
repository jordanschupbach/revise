extern "C" int printf(const char *, ...);
struct dur {
    long r;
    constexpr explicit dur(int x) : r(x) {}
    constexpr long count() const { return r; }
};
constexpr bool lt(const dur &a, const dur &b) { return dur(a).count() < dur(b).count(); }
constexpr bool k = lt(dur(1), dur(2));
int main() { printf("%d\n", (int)k); }
