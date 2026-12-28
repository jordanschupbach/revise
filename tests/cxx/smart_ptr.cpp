#include <memory>
#include <cstdio>
struct A {
    int n;
    A(int n) : n(n) { printf("A%d\n", n); }
    virtual ~A() { printf("~A%d\n", n); }
};
struct B : A {
    B() : A(9) {}
    ~B() { printf("~B\n"); }
};
int main() {
    std::unique_ptr<A> u(new A(5));
    std::shared_ptr<A> q = std::make_shared<B>();
    auto r = q;
    std::weak_ptr<A> w = q;
    printf("%ld %d %d\n", q.use_count(), u->n, q->n);
    q.reset();
    r = nullptr;
    printf("%d\n", w.expired());
    auto z = std::make_unique<int[]>(4);
    z[2] = 7;
    printf("%d\n", z[2] + z[1]);
}
