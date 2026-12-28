/* error: overrides a final function */
struct A { virtual void f() final; };
struct B : A { void f(); };
