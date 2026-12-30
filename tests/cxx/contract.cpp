/* flags: -std=c++26 -fcontract-evaluation-semantic=observe */
#include <contracts>
#include <cstdio>
#include <string>
static const char *const kinds[] = {"", "pre", "post", "assert"};
void handle_contract_violation(const std::contracts::contract_violation &v) {
    std::printf("%s(%s) line %d\n", kinds[(int)v.kind()], v.comment(), (int)v.location().line());
}

/* on members, and on the first declaration only */
struct S {
    int v;
    S(const int a) pre(a >= 0) post(v == a) : v(a) {}
    ~S() pre(v != 9) {}
    int get() const pre(v > 0) post(r: r == v);
    void h() { contract_assert(v < 0); }
};
int S::get() const { return v; }

/* the definition has other names */
int k(int a, const int b) pre(a < b) post(b != 3);
int k(int first, const int second) {
    if (first == 1) { int b = 7; return b; }
    return second > 100;
}

/* templates, and a specialization with contracts of its own */
template <class T> T sq(const T x) pre(x < 10) post(r: r > x && "a b") { return x * x; }
template <> char sq(const char x) pre(x != 'c') { return x; }
template <class T> struct Box { T t; T at(int i) const pre(i == 0) { return t; } };

/* results of each kind */
void none(const int n) post(n == 0) { if (n > 1) return; }
std::string str(const std::string &a) post(r: r.size() > a.size()) { return a; }
int &ref(int &x) post(r: &r != &x) { return x; }

/* the postcondition comes after the local variables are gone */
struct D { ~D() { std::puts("~D"); } };
int order() pre(std::puts("before") >= 0) post(r: std::puts("after") >= 0 && r == 1) { D d; return 1; }

int main() {
    S s{0};
    s.get();
    s.h();
    { S neg(-1); S n(9); }
    k(2, 1);
    k(1, 3);
    sq(12);
    sq(1.0);
    sq('c');
    Box<int>{4}.at(1);
    none(0);
    none(1);
    none(2);
    str("abc");
    int i = 0;
    ref(i);
    std::printf("%d\n", order());
    auto l = [](int q) pre(q) { return q; };
    l(0);
    auto t = [](int q) -> int post(r: r == 0) { return 5; };
    t(0);
    int j = 0;
    while (j < 3) { contract_assert(j != 1); j++; }
}
