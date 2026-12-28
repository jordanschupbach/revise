/* error: too small */
template <class T> struct S { static_assert(sizeof(T) > 4, "too small"); };
S<char> s;
