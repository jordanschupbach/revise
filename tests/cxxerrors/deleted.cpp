/* error: use of deleted function 'A::A(const A&)' */
struct A { A(const A &) = delete; A(); };
int main() { A a; A b(a); }
