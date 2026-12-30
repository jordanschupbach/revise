/* flags: -std=c++26 */
/* error: static assertion failed: ab */
struct M { constexpr int size() const { return 2; } constexpr const char *data() const { return "ab"; } }; static_assert(sizeof(int) == 1, M{});
