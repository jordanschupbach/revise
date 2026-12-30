/* flags: -std=c++26 */
/* error: contracts on a virtual function */
struct A { virtual void f() pre(true); };
