extern "C" int printf(const char *, ...);
struct A {
    int a;
    A(int x) : a(x) { printf("A(%d)\n", a); }
    A(const A &o) : a(o.a + 100) { printf("copy %d\n", a); }
    ~A() { printf("~A(%d)\n", a); }
    virtual int f() { return a; }
};
struct B : A {
    int b;
    B(int x, int y) : A(x), b(y) {}
    int f() override { return a * 1000 + b; }
    A operator+(const B &o) { return A(b + o.b); }
};
A mk(int i) {
    A r(i);
    return r;
}
int main() {
    B b(1, 2);
    A *p = &b;
    printf("%d\n", p->f());
    A c = mk(5);
    A d = c;
    printf("%d\n", d.a);
    A e = b + b;
    printf("%d\n", e.f());
    auto l = [&](int k) { return k + b.b; };
    printf("%d\n", l(4));
    A *arr = new A[2]{A(8), A(9)};
    delete[] arr;
    return 0;
}
