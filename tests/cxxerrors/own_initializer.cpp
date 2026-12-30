/* error: 'x' is used in its own initializer */
int main() { auto *x = [=] { return x; }(); }
