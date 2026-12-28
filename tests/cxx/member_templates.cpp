extern "C" int printf(const char *, ...);
template <class T> struct V {
    T *p;
    V();
    ~V() noexcept;
    V &operator=(const V &);
    template <class U> int f(U);
    static int s;
};
template <class T> inline V<T>::V() : p(new T(3)) {}
template <class T> inline V<T>::~V() noexcept {
    printf("del\n");
    delete p;
}
template <class T> V<T> &V<T>::operator=(const V<T> &o) {
    *p = *o.p;
    return *this;
}
template <class T> template <class U> int V<T>::f(U u) { return *p + (int)u; }
template <class T> int V<T>::s = 12;
int main() {
    V<int> a, b;
    *a.p = 7;
    b = a;
    printf("%d %d %d\n", *b.p, b.f(2.5), V<int>::s);
}
