extern "C" int printf(const char *, ...);
template <class T, unsigned long... D> struct MA {};
template <unsigned long... I> struct IS {};
template <class A, class S> struct G;
template <class R, class V, unsigned long... D, class... Vs, unsigned long... I>
struct G<MA<R (*)(V, Vs...), D...>, IS<I...>> {
    static constexpr int v = 1;
};
template <class R, class V, class... Vs, unsigned long... I> struct G<MA<R (*)(V, Vs...)>, IS<I...>> {
    static constexpr int v = 2;
};
int main() {
    printf("%d %d %d\n", G<MA<int (*)(char, long), 1, 2>, IS<>>::v, G<MA<int (*)(char, long)>, IS<0>>::v,
           G<MA<int (*)(char)>, IS<>>::v);
}
