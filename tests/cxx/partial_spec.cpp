extern "C" int printf(const char *, ...);
template <class...> struct L {};
template <class T, class... U> struct L<T, U...> : L<U...> {
    static constexpr unsigned long size = sizeof(T);
};
template <unsigned long S, class T, bool = (S <= T::size)> struct sel;
template <unsigned long S, class U, class... Us> struct sel<S, L<U, Us...>, true> {
    using type = U;
};
template <unsigned long S, class U, class... Us> struct sel<S, L<U, Us...>, false> : sel<S, L<Us...>> {};
int main() {
    printf("%d\n", (int)L<short, int>::size);
    printf("%d\n", (int)sizeof(sel<4, L<int, long long>>::type));
    printf("%d\n", (int)sizeof(sel<4, L<short, long long>>::type));
}
