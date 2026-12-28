// temporaries bound to references with static lifetime
extern "C" int printf(const char *, ...);
struct A {
    int n;
    A(int n) : n(n) { printf("A%d\n", n); }
    ~A() { printf("~A%d\n", n); }
};
int four() { return 4; }
const A &g = A(1);
const int &gi = four();
static int &&gr = four() + 1;
const A &local() {
    static const A &r = A(2);
    return r;
}
struct Pair {
    const A &a;
    int k;
};
Pair p{A(3), 9};
int main() {
    printf("main %d %d %d\n", g.n, gi, gr);
    gr++;
    printf("%d %d %d %d\n", local().n, local().n, gr, p.a.n + p.k);
}
