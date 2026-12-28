extern "C" int printf(const char *, ...);
template <bool B, class T = void> struct EI {};
template <class T> struct EI<true, T> {
    typedef T type;
};
template <bool B, class T = void> using EIt = typename EI<B, T>::type;
template <class T> struct A {
    static constexpr bool value = false;
};
template <> struct A<int> {
    static constexpr bool value = true;
};
template <class T> struct Q {
    template <bool C> static constexpr bool imp() { return C; }
    template <bool C> static constexpr bool ex() { return !C; }
};
template <class T> EIt<A<T>::value> f(T) { printf("f1\n"); }
template <class T> EIt<!A<T>::value> f(T) { printf("f2\n"); }
template <class T> struct S {
    template <bool B> using I = EIt<Q<T>::template imp<B>(), bool>;
    template <bool B> using E = EIt<Q<T>::template ex<B>(), bool>;
    template <class U, bool V = A<U>::value, I<V> = true> S(U) { printf("i\n"); }
    template <class U, bool V = A<U>::value, E<V> = false> S(U) { printf("e\n"); }
};
template <class T, EIt<A<T>::value, int> = 0> void g(T) { printf("g1\n"); }
template <class T, EIt<!A<T>::value, int> = 0> void g(T) { printf("g2\n"); }
template <class T> auto h(T t) -> decltype(t.a) { return 1; }
template <class T> auto h(T t) -> decltype(t.b) { return 2; }
template <class T> struct D {
    void m();
};
struct X {
    int a;
};
struct Y {
    int b;
};
int main() {
    f(1);
    f(1.5);
    S<int> a(1), b(2.5);
    g(1);
    g('a');
    printf("%d %d\n", h(X()), h(Y()));
}
