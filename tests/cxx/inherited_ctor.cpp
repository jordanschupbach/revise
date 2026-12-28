extern "C" int printf(const char *, ...);
struct B {
    int n;
    B() : n(0) {}
    explicit B(int x) : n(x) {}
    template <class T, class... U> B(T a, U... u) : n(a + sizeof...(u) * 100) {}
    B(const char *s, int k = 3) : n(s[0] + k) {}
};
struct D : B {
    using B::B;
    int z = 7;
};
struct E : D {
    using D::D;
};
int main() {
    D a(5), b(1, 2, 3), c("a");
    E e(1L, 2.0), f("b", 1);
    printf("%d %d %d %d %d %d\n", a.n, b.n, c.n, e.n, f.n, a.z + e.z);
}
