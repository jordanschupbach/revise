/* flags: -std=c++26 */
/* error: use g instead */
void f(int) = delete("use g instead"); int main() { f(1); }
