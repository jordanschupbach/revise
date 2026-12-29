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
struct Loud { // not trivial, so that D's functions have something to do
    int v = 1;
    Loud() {}
    Loud(const Loud &o) : v(o.v + 1) {}
    Loud &operator=(const Loud &o) { v = o.v + 10; return *this; }
    ~Loud() { printf("~%d\n", v); }
};
template <class T> struct D { // "= default" functions come from no other file
    T t;
    D() = default;
    D(const D &) = default;
    D &operator=(const D &) = default;
    ~D() = default;
};
extern template struct D<Loud>;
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
    D<Loud> d, e(d);
    d = e;
}
