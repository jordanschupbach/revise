/* error: 'R' is not declared there */
namespace n { class A { friend struct R; }; }
struct n::R {};
int main() {}
