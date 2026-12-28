extern "C" int printf(const char *, ...);
namespace N {
template <class T> struct NA {
    T v;
};
template <class T> struct A : public NA<T> {
    T w;
    int f() { return 1; }
};
template <> struct A<void> {};
extern template class A<char>;
extern template struct A<long>;
template <int P> struct C {
    void inc() { n++; }
    int n = 0;
    bool g();
    static int s;
};
template <> inline void C<0>::inc() { n += 10; }
template <int P> bool C<P>::g() { return false; }
template <> bool C<1>::g() { return true; }
} // namespace N
template struct N::A<short>;
int main() {
    N::C<0> a;
    N::C<1> b;
    a.inc();
    b.inc();
    printf("%d %d %d %d\n", a.n, b.n, a.g(), b.g());
    N::A<char> x;
    x.w = 1;
    x.v = 2;
    printf("%d\n", x.w + x.v);
}
