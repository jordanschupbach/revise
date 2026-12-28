/* error: wrong template arguments for 'A' */
template <class T, int N> struct A {};
A<int> a;
