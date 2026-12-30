/* error: is not an accessible base */
struct B { };
struct D : private B { };
int main() { B b; static_cast<D &>(b); }
