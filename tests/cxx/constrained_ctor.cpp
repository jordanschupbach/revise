extern "C" int printf(const char *, ...);
template <bool B, class T = void> struct EI {};
template <class T> struct EI<true, T> {
    typedef T type;
};
template <bool B, class T> using EIt = typename EI<B, T>::type;
template <bool, class... E> struct TC {
    template <class... U> static constexpr bool conv() { return true; }
};
template <class... E> struct TC<false, E...> {
    template <class...> static constexpr bool conv() { return false; }
};
template <class... E> struct T {
    template <bool C> using TCC = TC<C, E...>;
    template <bool C, class... A> using Imp = EIt<TCC<C>::template conv<A...>(), bool>;
    template <class... U> static constexpr EIt<sizeof...(U) == 1, bool> valid() { return sizeof...(E) == 1; }
    template <class, class, class... X> static constexpr bool valid() { return sizeof...(X) + 2 == sizeof...(E); }
    int n;
    template <bool D = sizeof...(E) >= 1, Imp<D, const E &...> = true> constexpr T(const E &...e) : n(1) {}
    template <class... U, bool V = valid<U...>(), Imp<V, U...> = true> constexpr T(U &&...u) : n(2) {}
};
int main() {
    int i = 3;
    T<int &&> t(static_cast<int &&>(i));
    T<int> u(i);
    T<int, int> v(1, 2);
    printf("%d %d %d\n", t.n, u.n, v.n);
}
