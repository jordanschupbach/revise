/* flags: -std=c++26 */
/* error: no operator '<' */
constexpr bool b = ^^int < ^^long; int main() {}
