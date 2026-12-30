/* flags: -std=c++26 -freflection */
#include <cstdio>
#include <meta>
#include <vector>
/* less common questions to ask about a program */
using namespace std::meta;
constexpr auto all = access_context::unchecked();
#define P(...) { constexpr long v = (long)(__VA_ARGS__); std::printf("%s = %ld\n", #__VA_ARGS__, v); }

/* local variables of a function that runs in the compiler */
struct Pt { int x, y; };
consteval int f1() { int a = 4; a += 3; return extract<int>(^^a); }
consteval int f2(int p) { p++; extract<int &>(^^p) = 40; return p + 2; }
consteval int f3() { Pt q{1, 2}; q.y = 9; int &r = q.x; r = 5; return extract<const Pt &>(^^q).y * 10 + extract<const Pt &>(^^q).x; }
consteval int f4(int n) { int here = n; if (n) f4(n - 1); return extract<int>(^^here); }
consteval bool f5() { long a = 1; try { return extract<int>(^^a); } catch (exception &) { return true; } }

/* parameters in default arguments, "void" by another name */
int dflt(int a, int b = sizeof(a), long c = sizeof(b) + alignof(decltype(a))) { return b * 10 + c; }
consteval bool df2(int a, info b = ^^a) { return is_variable(b); }
int fv(typename [:^^void:]) { return 12; }
struct A { const int ci = 0; int nci; };
A arr[2];
const A &r = arr[1];

/* namespaces: hidden variables, annotations of each part */
namespace N1 { auto [x, y] = Pt{1, 2}; }
namespace N4 { static union { int i; long l; }; }
namespace [[=1]] N5 { }
namespace [[=2, =3]] N5 { }

/* names and annotations of parameters come from the declarations so far */
void qux(int, int b, int c, int d, int);
constexpr auto p0 = parameters_of(^^qux)[0], p1 = parameters_of(^^qux)[1], p3 = parameters_of(^^qux)[3], p4 = parameters_of(^^qux)[4];
void h1() { P(has_identifier(p0)); P(has_identifier(p1)); P(has_identifier(p3)); }
void qux(int a, int, int c, int e, int);
void h2() { P(has_identifier(p0)); P(has_identifier(p1)); P(has_identifier(p3)); }
void qux(int a, int, int, int e, int) {
    P(has_identifier(p0)); P(has_identifier(p1)); P(has_identifier(p3)); P(has_identifier(p4));
    P(has_identifier(variable_of(p0))); P(has_identifier(variable_of(p1))); P(has_identifier(variable_of(p3)));
}
void foo([[=1]] int x);
constexpr auto rf = parameters_of(^^foo)[0];
void foo([[=2, =3]] int x);
void foo([[=4, =5]] int x) { P(annotations_of(^^x).size()); P(annotations_of(rf).size()); }

/* classes */
enum F1 { a1, F2 = parent_of(^^a1) == ^^F1 };
struct U { int a; union { int b; long c; }; };
struct K { int g : 5; long : 4; int : 0; static constexpr int z = 1; auto later(); auto now() { return 1; } };
struct Base { int a = 0; consteval Base(int p) : a(p) {} };
struct Der : Base { using Base::Base; consteval Der(int p, int q) : Base(p * q) {} info s = access_context::current().scope(); };
template <class T> struct Lazy { static inline auto m = T{}; auto h() { return T{}; } };

/* closures */
void clos() {
    auto a = []() { int b; P(is_function(parent_of(^^b))); P(is_class_type(parent_of(parent_of(^^b)))); P(parent_of(parent_of(parent_of(^^b))) == ^^clos); };
    a();
    using t = decltype(a);
    P(parent_of(type_of(^^a)) == ^^clos); P(has_identifier(^^t)); P(has_identifier(dealias(^^t)));
}

/* what may annotate a member */
constexpr int ci = 42, ca[1] = {1};
consteval bool ann(info n) { try { data_member_spec(^^int, {.name = "a", .annotations = {n}}); return true; } catch (exception &) { return false; } }

/* a class defined by a block in a function whose return type is deduced */
consteval void fill(info o, info s) {
    std::vector<info> v;
    for (info m : nonstatic_data_members_of(s, all)) v.push_back(data_member_spec(type_of(m), {.name = identifier_of(m)}));
    define_aggregate(o, v);
}
template <class T> auto same(int n) { struct Opts; consteval { fill(^^Opts, ^^T); } Opts o{n, 2}; return o.x * 10 + o.y; }

struct T0 { template <class U> struct C { U u; }; };
template <class T> constexpr auto f23() -> [:^^typename T::C<int>:] { return {7}; }

/* no 'template' is needed where only a type can follow */
struct Outer { template <class U> struct In { U u; }; };
template <class T> constexpr auto inner() -> typename T::In<int> { return {}; }
template <class T> struct Derived : T::In<long> { typename T::In<T> *p; };
static_assert(inner<Outer>().u == 0 && sizeof(typename Derived<Outer>::In) == sizeof(long));

int main() {
    P(f1()); P(f2(1)); P(f3()); P(f4(3)); P(f5()); P(df2(1));
    std::printf("%d %d\n", dflt(1), fv());
    P(type_of(object_of(^^r)) == ^^A);
    P(members_of(^^N1, all).size()); P(members_of(^^N4, all).size()); P(annotations_of(^^N5).size());
    h1(); h2(); qux(1, 2, 3, 4, 5); foo(1); clos();
    P(F2); P(is_union_type(parent_of(^^U::b))); P(members_of(^^K, all).size());
    P(Der(1).s == ^^Der); P(is_constructor(Der{1, 2}.s));
    P(type_of(^^Lazy<int>::m) == ^^int); P(is_type(type_of(^^Lazy<int>::h)));
    P(ann(^^ci)); P(ann(^^ca)); P(ann(^^clos)); P(ann(^^int)); P(ann(reflect_constant(3)));
    std::printf("%d %d\n", same<Pt>(4), f23<T0>().u);
}
