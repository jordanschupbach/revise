#include "mix.h"
namespace vec {
template <class V> void p(const char *n, V v) { printf("%s", n); for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) printf(" %g", double(v[i])); printf("\n"); }
void vectors() {
    F4 a = {1, 2, 3, 4}, b = {.5f, .25f, 8, -1}; I4 i = {1, -2, 3, 9}; F2 f = {1.5f, 2.5f}; S4 s = {1, 2, 3, 4};
    p("v1", v1(a, i, 2)); p("v2", v2(f, s)); Derived d; d.v = b; p("v3", v3(One{a}, 3, d).v); Two t = v4(Two{a, b}, a); p("v4", t.a); p("v4", t.b);
    Mixed m = v5(Mixed{i, 5}); p("v5", m.v); printf("%d\n", m.n); p("v6", v6(Small{f}, Pair{f, f}).v); Both o = v8(Both{f, 3}); p("v8", o.a); printf("%d\n", o.b);
    p("v9", v9(a, b, a, b, a, b, a, b, a, 7, b)); p("v10", v10(2, s, 3, s)); Pair q = v11(Pair{f, f}, One{a}); p("v11", q.a); p("v11", q.b);
    printf("v12 %g\n", v12(5, a, 1.0, dots(b), b, 2.0, dots(a), a, 3.0, dots(a), b, 4.0, dots(b), a, 5.0, dots(a)));
    Acc c(D2{1, 2}); const Acc &r = c; p("acc", r.add(D2{3, 4}).sum);
}
}
static auto same = [](int x) { return x + 2000; };
int main() {
    Small s = small({1, 'a'}, 5); Pair p = pair({1, 2}, Empty(), 10); Mixed m = mixed({1.5, 3}, 2.0f); Two t = two({1, 2}, {3, 4}); Big b = big({{1, 2, 3, 4, 5}}, 10); NonTriv n = nontriv(NonTriv(1), NonTriv(2)), n2 = nontriv(n, n);
    printf("%d%c %ld %ld %g %d %g %g %ld %ld %d %d\n", s.a, s.b, p.a, p.b, m.d, m.i, t.x, t.y, b.v[0], b.v[4], n.i, n2.i);
    printf("%d\n", many(1, 2.5, p, s, 3, 4, 5, m, b, n, 1.5f, 6, 7.5));
    for (int i = 0; i < 3; i++) { Base *q = make(i); Bottom *z = dynamic_cast<Bottom *>(q); printf("%d %s %d %d ", q->id(), typeid(*q).name(), q->self() == q, z ? z->other() + z->d : -1); if (z) printf("%d %d ", dynamic_cast<Other *>(q)->other(), dynamic_cast<Left *>(q)->l); delete q; puts(""); }
    for (int i = 1; i < 6; i++) try { fail(i); } catch (const std::runtime_error &e) { printf("%s %d\n", e.what(), typeid(e) == errinfo); } catch (int k) { printf("int %d\n", k); } catch (std::string &e) { printf("%s\n", e.c_str()); } catch (Other *o) { printf("ptr %d ", o->other()); delete o; puts(""); } catch (Diamond d) { printf("diamond %d ", d.id()); } puts("");
    NonTriv g(9); printf("%d ", guarded([&] { throw Err(g.i); })); printf("%d ", guarded([] { NonTriv x(1); throw 3; })); printf("%d ", guarded([] { throw Bottom(); })); printf("%d\n", guarded([] {}));
    try { rethrow(std::make_exception_ptr(Err(8))); } catch (Err &e) { printf("again %d\n", e.code); }
    printf("%s\n", join({"a", "long enough to need the heap", "c"}, '-').c_str()); for (auto &[k, v] : count("hello")) printf("%s%d ", k.c_str(), v); puts("");
    { auto u = uniq(); auto h = sh(4), h2 = h; printf("%d %ld ", u->id(), h.use_count()); } puts("");
    Bottom z; printf("%d %d %d %Lg %d\n", z.*member(), (z.*method())(), call([](int k) { return k * 3; }, 4), ld(1.5L, true, L'a', 200), ref(Bottom()).b); int arr[3] = {1, 2, 3}; printf("%d\n", deep::tmpl(arr, deep::Color::green)); tls++; tlss += "!"; printf("%d %s\n", tls, tlss.c_str());
    First f; for (int i = 0; i < 4; i++) printf("%d %d %d ", use(pick(i), f), pick(i) ? (f.*pick(i))() : -1, pick(i) == &First::one); printf("%d\n", use(&First::one, f) + use(nullptr, f));
    Holder<int> h(3); int c = counter(); printf("%d %d %d\n", c, h.get(), libcount()); printf("%d %d %d\n", counter(), Holder<int>::n, shared);
    printf("%d %d %d %d\n", spec(), Spec<int>().f(), Spec<char>().f(), Spec<int>::s + Spec<char>::s);
    { Local l; int a = l.one(), b = l.two(); printf("%d %d %d %d %d %s| %s\n", a, b, l.a, l.b, nested(4) + closure(2) + same(1), l.out.c_str(), locals().c_str()); }
    vec::vectors();
}
