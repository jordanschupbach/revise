/* flags: -std=c++26 */
/* error: a reference to a temporary object is returned */
struct S { S(int); }; const S &f() { return 5; }
