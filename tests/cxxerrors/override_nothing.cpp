/* error: 'B::g()' does not override anything */
struct A { virtual void f(); };
struct B : A { void g() override; };
