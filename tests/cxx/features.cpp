extern "C" int printf(const char *, ...);
template <class... Ts> auto sum(Ts... ts) { return (ts + ...); }
template <class... Ts> void pr(Ts... ts) {
    ((printf("%d,", (int)ts)), ...);
    printf("\n");
}
struct P {
    int x, y;
};
struct Q : P {
    int z = 9;
};
enum class E { a, b = 5 };
enum F { fa, fb };
union U {
    int i;
    float f;
};
struct Base {
    virtual ~Base() { printf("~Base\n"); }
    virtual const char *nm() const { return "Base"; }
};
struct D1 : virtual Base {
    int d1 = 1;
    const char *nm() const override { return "D1"; }
};
struct D2 : virtual Base {
    int d2 = 2;
};
struct DD : D1, D2 {
    int dd = 3;
    const char *nm() const override { return "DD"; }
    ~DD() { printf("~DD\n"); }
};
struct Num {
    int v;
    Num(int v = 0) : v(v) {}
    Num &operator++() {
        ++v;
        return *this;
    }
    Num operator++(int) {
        Num o = *this;
        v++;
        return o;
    }
    friend Num operator*(Num a, Num b) { return Num(a.v * b.v); }
    bool operator<(const Num &o) const { return v < o.v; }
    explicit operator bool() const { return v != 0; }
    operator int() const { return v; }
};
int g = sum(1, 2);
Num gn(77);
static Num gs = gn * Num(2);
struct S {
    static int cnt;
    int id;
    S() : id(++cnt) {}
    S(const S &) : id(++cnt) {}
    S(S &&o) noexcept : id(o.id) { o.id = -1; }
    S &operator=(const S &) = default;
    ~S() { printf("~S%d ", id); }
};
int S::cnt = 0;
S pass(S s) { return s; }
template <class T, class U = int> struct Pair {
    T a;
    U b;
    Pair(T a, U b) : a(a), b(b) {}
};
template <class T> Pair(T, T) -> Pair<T, T>;
int sw(E e) {
    switch (e) {
    case E::a:
        return 1;
    case E::b:
        return 2;
    }
    return 3;
}
int main() {
    printf("%d\n", sum(1, 2, 3));
    pr(1, 'a', 3.5);
    P p{1, 2};
    Q q{{3, 4}};
    auto [a, b] = p;
    auto &[c, d] = p;
    c = 10;
    printf("%d %d %d %d %d %d\n", a, b, p.x, d, q.x, q.z);
    U u;
    u.f = 1.0f;
    printf("%x %d %d\n", u.i, (int)E::b, sw(E::b));
    {
        DD x;
        Base *bp = &x;
        D2 *d2 = &x;
        printf("%s %s %d %d\n", bp->nm(), d2->nm(), d2->d2, x.dd);
        Base *h = new DD;
        delete h;
        D1 *dd = dynamic_cast<D1 *>(bp);
        printf("%d\n", dd ? dd->d1 : -1);
    }
    Num n(5);
    ++n;
    Num m = n++;
    printf("%d %d %d %d %d %d\n", n.v, m.v, (n * m).v, m < n, n ? 1 : 0, g);
    printf("%d\n", gs.v);
    {
        S s1;
        S s2 = pass(s1);
        S s3 = static_cast<S &&>(s2);
        s3 = s1;
        printf("[%d %d %d]\n", s1.id, s2.id, s3.id);
    }
    printf("\n");
    Pair pp(1.5, 2.5);
    Pair<int> pi(3, 4);
    printf("%g %d %d\n", pp.b, pi.b, (int)sizeof(Pair<char, double>));
    auto fib = [](auto self, int n) -> int { return n < 2 ? n : self(self, n - 1) + self(self, n - 2); };
    printf("%d\n", fib(fib, 15));
    int cap = 1;
    auto inc = [cap, &g = g]() mutable {
        g += 5;
        return ++cap;
    };
    inc();
    int ir = inc();
    printf("%d %d %d\n", ir, cap, g);
    int (*fp)(int) = [](int x) { return x * 3; };
    printf("%d\n", fp(7));
    int Num::*mp = &Num::v;
    printf("%d\n", n.*mp);
    const char *(Base::*mf)() const = &Base::nm;
    D1 d1;
    printf("%s\n", (d1.*mf)());
    if constexpr (sizeof(int) == 4)
        printf("four\n");
    else
        printf("other\n");
    const char *str = "abc"
                      "def";
    for (auto ch : "xy")
        printf("%d ", ch);
    printf("%s\n", str);
    static Num st(3);
    static int cnt2 = 5;
    printf("%d %d\n", st.v, cnt2++);
    goto end;
end:
    printf("%zu %zu\n", sizeof(DD), sizeof(E));
    return 0;
}
