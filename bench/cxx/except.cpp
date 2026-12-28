/* exceptions thrown through frames that have something to destroy */
#include <cstdio>
#include <stdexcept>
#include <string>
struct Guard { int &n; explicit Guard(int &n) : n(n) { n++; } ~Guard() { n--; } };
static int work(int depth, int i, int &live) {
    Guard g(live);
    if (!depth) { if (i % 3 == 0) throw std::runtime_error("three"); if (i % 5 == 0) throw i; return i; }
    return work(depth - 1, i, live) + 1;
}
int main() {
    int live = 0, a = 0, b = 0;
    long sum = 0;
    for (int i = 0; i < 30000; i++) {
        try { sum += work(6, i, live); }
        catch (const std::exception &e) { a += e.what()[0] == 't'; }
        catch (int v) { b += v & 1; }
    }
    for (int i = 1; i < 2000000; i++) sum += work(1, i * 15 + 1, live);
    std::printf("%d %d %d %ld\n", live, a, b, sum);
}
