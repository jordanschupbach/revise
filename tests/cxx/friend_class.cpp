// friend classes that are declared later, or by nothing else, and functions that only share their name with C's
#include <stdio.h>
#include <string.h>
namespace n {
class A { friend struct R; friend class Q; int x = 7; struct In { friend struct R; int y = 8; }; public: In in; };
struct R { static int get(A &a) { return a.x * 10 + a.in.y; } };
template <class T> class B { friend struct U; T v = 5; };
class Q *q;
class Q { public: int get(A &a) { return a.x; } };
B<int> b;
struct U { int get(B<int> &b) { return b.v; } };
void *memcpy(void *, const void *, size_t);
double sqrt(double);
}
struct Q2;
class C { friend Q2; friend struct Q3; friend struct Never; int z = 9; };
struct Q2 { int get(C &c) { return c.z; } };
struct Q3 { int get(C &c) { return c.z + 1; } };
int main() {
    n::A a; n::Q q; C c;
    printf("%d %d %d %d %d\n", n::R::get(a), q.get(a), n::U().get(n::b), Q2().get(c), Q3().get(c));
    char to[9] = "--------", from[9] = "abcdefgh";
    n::memcpy(to, from, 8);
    printf("%s %g\n", to, n::sqrt(4));
    ::memcpy(to, from, 8);
    printf("%s\n", to);
}
void *n::memcpy(void *a, const void *, size_t k) { static_cast<char *>(a)[k - 1] = '!'; return a; }
double n::sqrt(double x) { return x * 10; }
