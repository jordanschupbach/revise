/* error: deleted function 'B::B()' */
struct A { A(int); };
struct B { A a; };
B b;
