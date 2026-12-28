extern "C" int printf(const char *, ...);
template <class T> struct TL {
    static constexpr bool value = false;
};
template <bool B, class T = void> struct EI {};
template <class T> struct EI<true, T> {
    typedef T type;
};
template <class T> typename EI<!TL<T>::value>::type s1(T &, T &) { printf("s1\n"); }
template <class T> typename EI<sizeof(T) == 8>::type s2(T &, T &) { printf("s2\n"); }
template <class T> T s3(T &, T &) {
    printf("s3\n");
    return T();
}
struct A {
    int n;
};
int main() {
    A *p = 0;
    int *q = 0;
    A a;
    s3(p, p);
    s2(p, p);
    s1(q, q);
    s1(a, a);
    s1(p, p);
}
