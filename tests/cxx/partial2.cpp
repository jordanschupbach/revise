/* flags: -std=c++14 */
#include <cmath>
#include <cstdio>
/* partial specializations of member templates that are defined outside their class */
template <class T> struct A {
    template <class U> struct B;
    template <class U> struct B<U *>;
    template <class U> struct C { static int f() { return 1; } };
    template <class U> static const int v;
    template <class U> static const int w;
    template <class U> static const int w<U *>;
    template <class U> static T one;
};
template <class T> template <class U> struct A<T>::B { static int f() { return 2; } };
template <class X> template <class Y> struct A<X>::B<Y *> { static int f() { return 3 + sizeof(X) + sizeof(Y); } };
template <class T> template <class U> struct A<T>::B<U &> { static int f() { return 4; } };
template <class T> template <class U> struct A<T>::C<U *> { static int f() { return 5; } };
template <class T> template <class U> const int A<T>::v = 6;
template <class T> template <class U> const int A<T>::v<U *> = 7;
template <class T> template <class U> const int A<T>::w = 8;
template <class T> template <class U> const int A<T>::w<U *> = 9;
template <class T> template <class U> T A<T>::one = T(sizeof(U));
int main() {
    typedef A<short> S;
    std::printf("%d %d %d %d %d\n", S::B<int>::f(), S::B<char *>::f(), S::B<int &>::f(), S::C<int>::f(), S::C<int *>::f());
    std::printf("%d %d %d %d\n", S::v<int>, S::v<int *>, S::w<int>, S::w<int *>);
    S::one<int>++;
    std::printf("%d %d\n", S::one<int>, (int)A<char>::one<char>);
    int arr[S::w<int *>];
    std::printf("%d %.3f\n", (int)sizeof arr / 4, std::pow(2, 0.5));
}
