/* Tests the embedding API, using the generated single-file version. */
#define RCC_IMPLEMENTATION
#include "../build/rcc.h"

static int failures, ndiag;
static char last[512];
#define CHECK(x) ((x) ? (void)0 : (void)(failures++, printf("api.c:%d: failed: %s\n", __LINE__, #x)))
static void diag(void *user, const char *msg) { ++*(int *)user; strncpy(last, msg, sizeof last - 1); }
static int host_add(int a, int b) { return a + b + 1000; }

int main(int argc, char **argv) {
    union { void *p; int (*f)(int); int (*add)(int, int); } u;
    RCC_State *a = RCC_new(), *b = RCC_new(), *c;
    int i, *v;
    (void)argc; (void)argv;
    /* two states at once, a host function, a host-visible variable */
    CHECK(!RCC_option(a, "-O2") && !RCC_option(a, "-DN=3") && RCC_option(a, "--nonsense") == -1);
    CHECK(!RCC_compile_string(a, "a.c", "int counter = N; int twice(int x) { counter++; return x * 2; }"));
    u.add = host_add;
    CHECK(!RCC_define_symbol(b, "host_add", u.p));
    CHECK(!RCC_compile_string(b, "b1.c", "int helper(int); int host_add(int, int); int entry(int x) { return host_add(helper(x), 1); }"));
    CHECK(!RCC_compile_string(b, "b2.c", "static int k = 7; int helper(int x) { return x * k; }"));
    CHECK(!RCC_relocate(a) && !RCC_relocate(b));
    u.p = RCC_symbol(a, "twice");
    CHECK(u.p && u.f(21) == 42);
    v = RCC_symbol(a, "counter");
    CHECK(v && *v == 4 && !RCC_symbol(a, "nothing"));
    u.p = RCC_symbol(b, "entry");
    CHECK(u.p && u.f(3) == 1022);
    RCC_delete(a);
    CHECK(u.f(4) == 1029);
    RCC_delete(b);
    /* errors are reported, and leave the state usable for deletion */
    for (i = 0; i < 3; i++) {
        static const char *const bad[] = {"int f(void) { return x; }", "int f( {", "int g(void); int f(void) { return g(); }"};
        c = RCC_new();
        ndiag = 0;
        RCC_set_diag(c, diag, &ndiag);
        CHECK((RCC_compile_string(c, "bad.c", bad[i]) || RCC_relocate(c)) && ndiag >= 1);
        CHECK(i != 0 || strstr(last, "bad.c:1:"));
        RCC_delete(c);
    }
    /* many short-lived states */
    for (i = 0; i < 200; i++) {
        c = RCC_new();
        CHECK(!RCC_compile_string(c, "s.c", "int main(int argc, char **argv) { return argc + argv[0][0]; }"));
        { char arg[] = "a", *args[2]; args[0] = arg; args[1] = NULL; CHECK(RCC_run(c, 1, args) == 'a' + 1); }
        RCC_delete(c);
    }
    puts(failures ? "api: FAILED" : "api: ok");
    return failures != 0;
}
