extern "C" int printf(const char *, ...);
template <class V, class... W> struct R {
    typedef int type;
};
template <class V, class... W> using Rt = typename R<V, W...>::type;
template <class V, class... W> constexpr Rt<V, W...> visit(V &&, W &&...);
template <class V, class... W> constexpr Rt<V, W...> visit(V &&v, W &&...w) { return v + sizeof...(w); }
template <bool B, class T = void> struct EI {};
template <class T> struct EI<true, T> {
    typedef T type;
};
template <bool B, class T = void> using EIt = typename EI<B, T>::type;
template <class T> constexpr bool isint = false;
template <> constexpr bool isint<int> = true;
template <class T, class U> auto eq(const T &a, const U &b) -> EIt<isint<T> && !isint<U>, bool> { return a == b; }
int main() { printf("%d %d\n", visit(3, 1, 2), (int)eq(3, 3.0)); }
