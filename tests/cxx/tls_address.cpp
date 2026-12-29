/* flags: -std=c++20 */
/* skip-run: thread-local variables do not work from memory */
// thread_local variables that contain addresses: each thread needs its own
#include <cstdio>
#include <string>
#include <thread>
struct Self { int v; const int *p; constexpr Self(int n) : v(n), p(&v) {} };
static int plain = 3;
static thread_local int own = 4;
thread_local Self self{1};             // points into itself: each thread needs its own address
thread_local int *mine = &own;         // the address of another thread's variable would be wrong
thread_local int *shared = &plain;     // the same in every thread
thread_local std::string name = "main";
constinit thread_local const char *text = "abc";
thread_local const int &ref = own;
Self global{5};
int main() {
    auto ok = [] { static thread_local Self local{2}; return (self.p == &self.v) * 10000 + (local.p == &local.v) * 1000 + (mine == &own) * 100 + (shared == &plain) * 10 + (&ref == &own); };
    int there = 0;
    int here = ok();
    std::string got;
    std::thread([&] { there = ok(); got = name; name = "other"; got += name; }).join();
    std::printf("%d %d %s %s %s %d\n", here, there, name.c_str(), got.c_str(), text, *global.p);
}
