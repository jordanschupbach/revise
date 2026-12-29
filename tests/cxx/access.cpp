#include <cstdio>
#include <type_traits>
#include <memory>
#include <vector>
#include <map>
#include <string>
#include <iostream>
class A { int x = 1; struct P { int v; }; P make(); static int s; enum E { e1 }; typedef int I;
  friend int peek(const A &); friend class F; template <class T> friend int tpeek(const A &, T); template <class T> friend struct G; friend struct N; 
protected: int y = 2; A(int) {} static int t() { return 5; } public: A() {} I get() { return x; } friend std::ostream &operator<<(std::ostream &o, const A &a) { return o << a.x; } };
A::P A::make() { P p; p.v = x; return p; }
int A::s = A::e1 + 3;
int peek(const A &a) { return a.x + a.y + A::s; }
class F { public: int f(A &a) { return a.x; } struct In { int f(A &a) { return a.y; } }; };
template <class T> int tpeek(const A &a, T t) { return a.x + t; }
template <class T> struct G { T g(A &a) { return a.x + a.y; } };
struct N { static int n(const A &a) { auto l = [&] { return a.x; }; struct L { int q(const A &a) { return a.y; } }; return l() + L().q(a); } };
class B : public A { public: B() : A(1) {} int f() { return y + t() + this->y + A::y; } int g(B &b) { return b.y + b.A::y; } using A::y; };
class C : private A { public: using A::get; int h() { return y; } A &up() { return *this; } };
struct D : C { int z() { return get(); } };
class S { S() {} ~S() {} static S *i; public: static S &inst() { static S s; return s; } int v = 9; void operator delete(void *) = delete; };
struct Copy { private: Copy(const Copy &); public: Copy() {} }; struct Holds { Copy c; };
static_assert(!std::is_copy_constructible<Copy>::value && !std::is_copy_constructible<Holds>::value && !std::is_destructible<S>::value);
class X { class Y; Y *p = nullptr; public: ~X(); X(); int v(); }; class X::Y { public: int q = 4; }; X::X() : p(new Y) {} X::~X() { delete p; } int X::v() { return p->q; }
template <class T> auto has(int) -> decltype(T().x, 1); template <class T> char has(...);
static_assert(sizeof(has<A>(0)) == 1);
template <class T> class Tm { T v; template <class U> friend class Tm; public: Tm(T v) : v(v) {} template <class U> Tm(const Tm<U> &o) : v(o.v) {} T get() const { return v; } };
struct M { private: int a; public: int b; M(int a, int b) : a(a), b(b) {} bool operator==(const M &o) const { return a == o.a; } int M::*pa() { return &M::a; } };
class Self : public std::enable_shared_from_this<Self> { int k = 3; public: std::shared_ptr<Self> me() { return shared_from_this(); } int kk() { return k; } };
int main() { A a; B b; C c; F f; G<int> g; D d; F::In in; M m(1, 2);
 printf("%d %d %d %d %d %d %d %d %d %d\n", peek(a), f.f(a), in.f(a), tpeek(a, 2), g.g(a), N::n(a), b.f(), b.g(b), b.y, c.h());
 printf("%d %d %d %g %d %d\n", d.z(), S::inst().v, X().v(), Tm<double>(Tm<int>(3)).get(), m.*m.pa(), std::make_shared<Self>()->me()->kk()); std::cout << a << "\n"; }
/* generated assignments use the protected ones of a base; friends that are members of templates */
template <class T> class MB { protected: MB() {} MB(const MB &o) : v(o.v) {} ~MB() {} MB &operator=(const MB &o) { v = o.v; return *this; } int v = 1; };
struct MD : MB<int> { MD &operator=(const MD &) = default; void set(int i) { v = i; } int g() const { return v; } };
template <class T> struct Q { int f(); }; class W { int i = 6; template <class T> friend int Q<T>::f(); }; template <class T> int Q<T>::f() { return W().i; }
class Outer { struct Base { int z = 7; }; friend struct Der; }; struct Der : Outer::Base {};
namespace PT { struct T { int v; }; }
namespace Op { int operator-(PT::T a, int b) { return a.v - b; } } template <class T> int sub(T t) { using Op::operator-; return t - 1; }
struct Late { Late() { MD a, b; a.set(4); b = a; printf("%d %d %d %d\n", b.g(), Q<char>().f(), Der().z, sub(PT::T{9})); } } late;
