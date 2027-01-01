// the addresses of members that only the clean-up after an exception needs
#include <stdio.h>
struct Part {
    const char *name; long pad[3];
    Part(const char *n) : name(n) {}
    ~Part();
};
__attribute__((noinline)) Part::~Part() { printf("~%s ", name); }
struct Whole {
    long before[4]; Part a, b, c, d, e;
    Whole(int n) : a("a"), b("b"), c("c"), d("d"), e("e") { fit(n); }
    void fit(int n);
};
__attribute__((noinline)) void Whole::fit(int n) { before[0] = n; if (n > 1) throw n; }
int main() {
    for (int i = 1; i < 4; i++) {
        try { Whole w(i); printf("built %d: ", i); } catch (int n) { printf("caught %d", n); }
        printf("\n");
    }
}
