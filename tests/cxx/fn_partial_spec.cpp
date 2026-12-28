extern "C" int printf(const char *, ...);
template <class S> struct Fn;
template <class R, class... A> struct Fn<R(A...)> {
    static constexpr int n = sizeof...(A);
    R (*f)(A...);
    R operator()(A... a) { return f(a...); }
};
bool isa(char c) { return c == 'a'; }
template <bool> struct NH {
    static int f() { return 1; }
};
template <> struct NH<true> {
    template <class T> static T f(T x) { return x; }
};
int main() {
    Fn<bool(char)> f{isa};
    Fn<void()> g{};
    printf("%d %d %d %d\n", f('a'), f('b'), Fn<bool(char)>::n, g.n);
    printf("%d %d\n", NH<false>::f(), NH<true>::f(5));
}
