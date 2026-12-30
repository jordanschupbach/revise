/* flags: -std=c++26 */
/* error: null reflection */
constexpr decltype(^^int) r; typename [: r :] x; int main() {}
