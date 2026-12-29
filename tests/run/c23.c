/* flags: -std=c23 */
/* What C23 added to the language. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define F(a, ...) f(0 __VA_OPT__(+ a,) a __VA_OPT__(,) __VA_ARGS__)
#define STR_(...) #__VA_ARGS__
#define STR(...) STR_(__VA_ARGS__)
#define O1(x, ...) #__VA_OPT__(x ## x : __VA_ARGS__)
#define O2(...) a ## __VA_OPT__(b) ## c __VA_OPT__(x ## __VA_ARGS__ ## y)
#define EMPTY
#define KIND(x) _Generic((x), bool: "bool", char: "char", signed char: "schar", unsigned char: "uchar", short: "short", int: "int", unsigned: "uint", \
    long: "long", unsigned long: "ulong", long long: "llong", unsigned long long: "ullong", float: "float", double: "double", \
    char *: "char *", const char *: "const char *", int *: "int *", const int *: "const int *", nullptr_t: "nullptr_t", void *: "void *", default: "other")

[[nodiscard("why")]] static int seven [[maybe_unused]] (void);
[[noreturn]] void end(int);
struct [[gnu::packed]] Pk { char c; int i [[deprecated]]; };
enum E : unsigned char { EA = 200, EB, EC [[deprecated]] = 255 };
enum E2 : short;
enum E2 : short { E2A = -5 };
enum Big { BA = 1, BB = 0x100000000, BC };
enum Huge { HA = 0xffffffffffffffff, HB = 3 };
struct Tag { int a; struct Tag *next; union { int b; float c; }; };
struct Tag { int a; struct Tag *next; union { int b; float c; }; };
enum T3 { T3A, T3B = 5 };
enum T3 { T3A, T3B = 5 };
constexpr int n = 4;
constexpr int m = n * 2;
constexpr double half = 0.5;
constexpr char text[] = "text";
struct P { int x; unsigned y : 5, z : 3; double d; int *p; };
constexpr struct P pt = {3, 17, 5, 2.25, nullptr};
static int arr[m + pt.x];
static double darr[] = {half, pt.d};
_Static_assert(pt.y == 17 && pt.z == 5 && half == 0.5);
static auto sa = 3.5f;
auto cp = text;
static const unsigned char emb[] = {
#embed "embed.bin"
};
static const unsigned char emb2[] = {
#embed "embed.bin" limit(2 + 1) prefix(9, ) suffix(, 'x', (3)) if_empty(5)
};
static const int emb3[] = {
#embed "embed.bin" limit(0) __prefix__(9, ) if_empty(5, 6)
};

static int seven(void) { return 7; }
static int unnamed(int, int b, char *) { return b; }
static int any(...) { va_list ap; int r; va_start(ap); r = va_arg(ap, int); va_end(ap); return r; }
static int scope(struct Tag { int a; struct Tag *next; union { int b; float c; }; } *t) { return t->a; }
static int *counter(void) { return (static int[]){10}; }
static int jump(int i) {
    switch (i) {
    case 1: [[fallthrough]];
    case 2: int k = i * 2; return k;
    [[maybe_unused]] other: case 3: return 9;
    }
    if (i > 5) [[likely]] return 1;
    goto end;
end:
}
static unsigned long total(int k) { int v[k] = {}; unsigned long s = 0; for (auto i = 0; i < k; i++) s += v[i] + i; memset(v, 1, sizeof v); return s; }
static const char *kind(nullptr_t) { return "null"; }

int main(void) {
    printf("%s | %s | %s | %s\n", STR(F(1)), STR(F(1, 2)), STR(F(1, EMPTY)), STR(F(EMPTY, 2 , 3)));
    printf("%s | %s | %s | %s\n", O1(a), O1(a, 1, "s"), STR(O2()), STR(O2(1)));
    printf("%d %d %d %d\n", seven(), (int)sizeof(struct Pk), unnamed(1, 2, nullptr), any(5, 6));
    printf("%d %d %d %d %d\n", EB, (int)sizeof(enum E), (int)sizeof(enum E2), E2A, EC);
    printf("%d %d %d %d\n", (int)sizeof(enum Big), (int)sizeof BA, (int)sizeof BC, BC == 0x100000001);
    printf("%d %d %d\n", (int)sizeof HB, HA > 0, T3B);
    printf("%d %d %g %g %s %d %d\n", (int)(sizeof arr / sizeof *arr), m, darr[0], darr[1], cp, pt.x, pt.p == nullptr);
    printf("%s %s %s %s %s %s\n", KIND(true), KIND(nullptr), KIND(sa), KIND(cp), KIND(u8'a'), KIND(&u8"a"[0]));
    { struct Tag t = {4}; const int ci = 3; auto a = ci; auto b = &ci; auto c = 1 ? nullptr : &a; typeof_unqual(ci) d = 1; typeof(ci) e = 2; a++; d++;
      volatile const char vc[3] = "ab"; typeof_unqual(vc) w = "cd"; w[0] = 'e';
      constexpr int k = 6; static int s = k + 1; int sw = 6; switch (sw) { case k: s++; }
      __auto_type z = 2.5; const auto q = &a;
      printf("%d %s %s %s %d %d %s %d %s %d\n", scope(&t), KIND(a), KIND(b), KIND(c), d, e, w, s, KIND(z), *q); }
    for (int i = 0; i < 3; i++) printf("%d ", (*counter())++);
    printf("%d %d %d %d %d %lu\n", jump(1), jump(2), jump(3), jump(7), (constexpr int){8} + (static const int){1}, total(5));
    for (size_t i = 0; i < sizeof emb; i++) printf("%d ", emb[i]);
    for (size_t i = 0; i < sizeof emb2; i++) printf("%d ", emb2[i]);
    printf("%d %d\n", (int)(sizeof emb3 / sizeof *emb3), emb3[1]);
    { bool b = nullptr; int *p = {}; int i = {}; struct Tag t = {}; nullptr_t np = nullptr; p = np; printf("%d %d %d %d %s %d %d\n", b, p == nullptr, i, t.a, kind(np), !np, np == p); }
    printf("%d %d %d %d\n", 0b1011, 1'000'000, (int)sizeof(typeof(int[3])), (int)alignof(max_align_t) > 0);
#if true && !false && __has_c_attribute(nodiscard) >= 202003L && __has_c_attribute(__deprecated__) && !__has_c_attribute(nothing)
    puts("attributes");
#endif
#if __has_embed("embed.bin") == __STDC_EMBED_FOUND__ && __has_embed("embed.bin" limit(0)) == __STDC_EMBED_EMPTY__ && __has_embed("nothing") == __STDC_EMBED_NOT_FOUND__ && __has_embed("embed.bin" other(1)) == 0
    puts("embed");
#endif
    end(3);
}
[[noreturn]] void end(int) { extern void exit(int); exit(0); }
