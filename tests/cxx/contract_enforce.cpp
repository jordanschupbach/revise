/* flags: -std=c++26 */
#include <contracts>
#include <cstdio>
#include <cstdlib>
/* A violated contract ends the program, but the handler runs first. */
void handle_contract_violation(const std::contracts::contract_violation &v) {
    std::printf("%s: %s, %s\n", v.location().function_name(), v.comment(), v.is_terminating() ? "ends" : "goes on");
    std::exit(0);
}
constexpr int half(int n) pre(n % 2 == 0) post(r: r >= 0) { return n / 2; }
static_assert(half(8) == 4);
int main() { std::printf("%d\n", half(6)); return half(7); }
