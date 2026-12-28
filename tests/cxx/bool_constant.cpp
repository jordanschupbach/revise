extern "C" int printf(const char *, ...);
template <class T, T v> struct IC {
    static constexpr T value = v;
    typedef T value_type;
    constexpr operator value_type() const noexcept { return value; }
};
template <class...> struct And : IC<bool, true> {};
template <class A, class... B> struct And<A, B...> : IC<bool, A::value && And<B...>::value> {};
template <bool B, class T> struct En {
    int x = B;
};
template <class A, class B> using E = En<And<A, B>{}, int>;
int main() {
    E<IC<bool, true>, IC<bool, true>> a;
    E<IC<bool, true>, IC<bool, false>> b;
    printf("%d %d\n", a.x, b.x);
}
