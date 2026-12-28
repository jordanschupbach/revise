extern "C" int printf(const char *, ...);
namespace n {
int f(int a) { return a + 1; }
double f(double d) { return d * 2; }
namespace m {
int x = 5;
}
} // namespace n
int add(int a, int b = 10) { return a + b; }
void inc(int &x) { x++; }
int *make() { return new int(7); }
int main() {
    int v = 3;
    inc(v);
    inc(v);
    auto q = n::f(2.5);
    using namespace n;
    int *p = make();
    int arr[4] = {1, 2, 3, 4};
    int s = 0;
    for (int e : arr)
        s += e;
    for (int i = 0; i < 4; i++) {
        if (i == 2)
            continue;
        s += i;
    }
    printf("%d %g %d %d %d %d %d\n", v, q, f(1), add(1), *p, m::x, s);
    delete p;
    return 0;
}
