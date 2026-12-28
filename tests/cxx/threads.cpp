#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <cstdio>
int main() {
    std::mutex m;
    int n = 0;
    std::atomic<int> a{0};
    std::vector<std::thread> v;
    for (int i = 0; i < 4; i++)
        v.emplace_back([&] {
            for (int k = 0; k < 1000; k++) {
                std::lock_guard<std::mutex> g(m);
                n++;
                a++;
            }
        });
    for (auto &t : v)
        t.join();
    printf("%d %d\n", n, a.load());
}
