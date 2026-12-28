extern "C" int printf(const char *, ...);
template <unsigned long I, class H> struct HB {
    H v;
    static H &get(HB &b) { return b.v; }
};
template <unsigned long I, class... T> struct TI;
template <unsigned long I, class H, class... T> struct TI<I, H, T...> : public TI<I + 1, T...>, private HB<I, H> {
    template <unsigned long, class...> friend struct TI;
    typedef TI<I + 1, T...> Inh;
    typedef HB<I, H> Base;
    H &head() { return HB<I, H>::get(*this); }
    Inh &tail() { return *this; }
};
template <unsigned long I, class H> struct TI<I, H> : private HB<I, H> {
    H &head() { return HB<I, H>::get(*this); }
};
int main() {
    TI<0, int, double, char> t;
    t.head() = 4;
    t.tail().head() = 2.5;
    t.tail().tail().head() = 'c';
    printf("%d %g %c\n", t.head(), t.tail().head(), t.tail().tail().head());
}
