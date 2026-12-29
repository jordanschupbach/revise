/* error: 'A::T' is private */
class A { typedef int T; };
A::T x;
int main() {}
