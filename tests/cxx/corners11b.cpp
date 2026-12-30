/* flags: -std=c++11 */
#include <cmath>
#include <cstdio>
/* thrown and captured in unusual ways */
struct S { int k; S() : k(1) {} S(S &o) : k(o.k + 1) {} };
struct Ex { int k; Ex() : k(5) {} explicit Ex(const Ex &o) : k(o.k + 1) {} };

/* packs that are not last can still be known from elsewhere */
template <class...> struct Tup {};
template <class... A, class... B> int split(Tup<A..., B...>, Tup<A...>, Tup<B...>) { return sizeof...(A) * 10 + sizeof...(B); }

int fn(int i) { return i; }
template <class T, class U> int size() { typedef __typeof__(T() + U()) R; return sizeof(R); }

/* the last value of an enumeration */
enum Big : long long { top = 0x7fffffffffffffffLL };

/* a friend of an explicit specialization is not one itself */
template <class T> class Msg;
template <class T> class Cvt {};
template <> class Cvt<int> { friend class Msg<int>; int k = 7; };
struct Cat { typedef int cat; };
template <class T> class Msg : public Cat { public: virtual int get(cat, const T &) const; virtual ~Msg() {} };
template <> int Msg<int>::get(cat c, const int &i) const { return Cvt<int>().k * c + i; }

int main() {
    std::printf("%d\n", Msg<int>().get(2, 1));
    try { S s; throw s; } catch (S &e) { std::printf("%d\n", e.k); }
    Ex x;
    std::printf("%d\n", [x] { return x.k; }());
    std::printf("%d\n", split(Tup<int, char, long>(), Tup<int, char>(), Tup<long>()));
    std::printf("%d %d %d\n", sizeof(&fn) == sizeof(void *), size<char, char>() == sizeof(int), size<int, double>() == sizeof(double));
    __typeof__(fn) *p = fn;
    std::printf("%d %.2f %.2f %lld\n", p(3), std::pow(2, 0.5), (double)std::fmod(7.5f, 2.0), (long long)top);
}
