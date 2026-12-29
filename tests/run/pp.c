#include "../check.h"
#include <string.h>
#define STR(x) #x
#define XSTR(x) STR(x)
#define CAT(a, b) a##b
#define XCAT(a, b) CAT(a, b)
#define F(x, ...) f(x, ##__VA_ARGS__)
#define V(...) STR(__VA_ARGS__)
#define V2(...) #__VA_ARGS__
#define EMPTY
#define ID(x) x
#define REC (REC + 1)
#define f(a) a*g
#define g(a) f(a)
#define obj() 7
#define NARG(...) NARG_(__VA_ARGS__, 3, 2, 1, 0)
#define NARG_(a, b, c, n, ...) n
#undef REC
static int REC = 4;
#define REC (REC + 1)
#undef f
static int f(int a, ...) { return a; }
#if defined(NOPE) || !defined STR || (1 ? 0 : 1) || -1 > 0u && 0
#error wrong
#elif 0x10 == 16 && 'a' == 97 && (3 - 5) / 2 == -1 && ~0 == -1 && 1 << 3 == 8 && UNDEFINED == 0
#define OK 1
#else
#error wrong
#endif
#if 0
#if 1
' unbalanced " text is fine here
#endif
#else
#define NESTED 1
#endif
#ifdef OK
#line 100 "renamed.c"
static int line = __LINE__; static const char *file = __FILE__;
#endif
int main(void) {
    int xy = 3, x1 = 8;
    CHECK(!strcmp(STR(a  +  "b\n" 'c'), "a + \"b\\n\" 'c'")); CHECK(!strcmp(XSTR(CAT(x, y)), "xy")); CHECK(CAT(x, y) == 3); CHECK(XCAT(x, ID(1)) == 8);
    CHECK(F(5) == 5 && F(5, 6, 7) == 5); CHECK(!strcmp(V2(a, b,c), "a, b,c")); CHECK(!strcmp(V2(), "")); CHECK(REC == 5); CHECK(obj() == 7);
    CHECK(!strcmp(XSTR(g(2)(3)), "f(2)(3)")); CHECK(NARG(a) == 1 && NARG(a, b, c) == 3);
    CHECK(line == 100 && !strcmp(file, "renamed.c")); CHECK(OK && NESTED); CHECK(!strcmp(__func__, "main")); CHECK(__COUNTER__ + 1 == __COUNTER__);
    CHECK(!strcmp(XSTR(ID()x), "x")); CHECK(__STDC__ == 1 && __STDC_VERSION__ >= 199901L); CHECK(sizeof __DATE__ == 12 && sizeof __TIME__ == 9);
    CHECK('\x41' == 'A' && '\101' == 'A' && '\0' == 0 && "a\
b"[1] == 'b'); CHECK(sizeof "\x41" "B" == 3); /* no // comment \
    CHECK(0); */ CHECK(1); // line comment \
    CHECK(0);
    CHECK(!strcmp(XSTR(XSTR(\u00C1b)), "\"\\u00C1b\""));
    CHECK(L'\u00e9' == 0xe9 && !strcmp("\u00e9", "\xc3\xa9")); CHECK(_Pragma("once") 1);
    DONE();
}
