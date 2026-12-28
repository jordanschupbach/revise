/* Tests embedding r++, using the generated single-file version. */
#define RCC_IMPLEMENTATION
#include "../build/rxx.h"

static int failures, ndiag;
static char last[512];
#define CHECK(x) ((x) ? (void)0 : (void)(failures++, printf("cxxapi.c:%d: failed: %s\n", __LINE__, #x)))
static void diag(void *user, const char *msg) { ++*(int *)user; strncpy(last, msg, sizeof last - 1); }
static int host_add(int a, int b) { return a + b + 1000; }

int main(int argc, char **argv) {
    union { void *p; int (*f)(int); int (*add)(int, int); } u;
    RCC_State *a = RCC_new(), *b;
    int i;
    (void)argc; (void)argv;
    /* C and C++ in one program, a host function, a constructor of a global, the library, exceptions */
    u.add = host_add;
    CHECK(!RCC_define_symbol(a, "host_add", u.p));
    CHECK(!RCC_compile_string(a, "a.c", "int new = 5; int helper(int class) { return class * new; }"));
    CHECK(!RCC_compile_string(a, "b.cpp",
        "#include <vector>\n#include <string>\n#include <stdexcept>\n"
        "extern \"C\" int host_add(int, int); extern \"C\" int helper(int);\n"
        "struct G { int v; G() : v(helper(4)) {} } g;\n"
        "extern \"C\" int entry(int n) { std::vector<std::string> v; for (int i = 0; i < n; i++) v.push_back(std::string(i, 'x')); int t = g.v; for (auto &s : v) t += s.size(); return host_add(t, 0); }\n"
        "extern \"C\" int caught(int n) { try { if (n) throw std::runtime_error(\"four\"); return 1; } catch (std::exception &e) { return std::string(e.what()).size(); } }\n"));
    CHECK(!RCC_relocate(a));
    u.p = RCC_symbol(a, "entry");
    CHECK(u.p && u.f(5) == 1030);
    u.p = RCC_symbol(a, "caught");
    CHECK(u.p && u.f(0) == 1 && u.f(1) == 4);
    RCC_delete(a);
    for (i = 0; i < 50; i++) { /* errors leave the state usable for deletion, also inside of templates */
        b = RCC_new();
        ndiag = 0;
        RCC_set_diag(b, diag, &ndiag);
        CHECK(RCC_compile_string(b, "bad.cpp", i % 2 ? "template <class T> struct A { typename T::x y; }; A<int> a;" : "class { int f( } x;") && ndiag >= 1);
        CHECK(strstr(last, "bad.cpp:1:"));
        RCC_delete(b);
        b = RCC_new();
        CHECK(!RCC_compile_string(b, "s.cpp", "struct S { int n; ~S(); }; int out; S::~S() { out = n; } int main(int argc, char **) { { S s{argc + 6}; } return out; }"));
        { char arg[] = "a", *args[2]; args[0] = arg; args[1] = NULL; CHECK(RCC_run(b, 1, args) == 7); }
        RCC_delete(b);
    }
    puts(failures ? "cxxapi: FAILED" : "cxxapi: ok");
    return failures != 0;
}
