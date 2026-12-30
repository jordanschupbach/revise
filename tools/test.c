/* The test runner. Usage: test [options] file.c...
     -rcc CMD     the compiler to test (default build/rcc)
     -flags STR   extra options for every compilation
     -wrap CMD    runs the compiled programs, e.g. "wine" or "qemu-aarch64"
     -tmp DIR     where to put them (default build)
     -norun       skip the run-from-memory variant
     -v           name each test
   Each program is built at -O0, -O1 and -O2 and must exit with status 0; it is
   also run from memory. If there is a TEST.out next to TEST.c or TEST.cpp, the
   program must print exactly that. A comment can change that:
     "error: TEXT"     compiling must fail with a message containing TEXT
     "warning: TEXT"   compiling must succeed with such a warning
     "skip-run"        do not run from memory
     "flags: X"        extra options */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *rcc = "build/rcc", *flags = "", *wrap = "", *tmp = "build";
static int fails, passes, verbose, norun;
static char text[65536], cmd[8192];

static size_t slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    if (f) { n = fread(text, 1, sizeof text - 1, f); fclose(f); }
    text[n] = 0;
    return n;
}

/* Copies the rest of the comment line that follows key, if there is one. */
static int directive(const char *key, char *out, size_t cap) {
    char *p = strstr(text, key), *e;
    size_t n;
    if (!p || p - text > 2000) return 0;
    p += strlen(key);
    while (*p == ' ') p++;
    e = p + strcspn(p, "\n");
    if (strstr(p, "*/") && strstr(p, "*/") < e) e = strstr(p, "*/");
    while (e > p && (e[-1] == ' ' || e[-1] == '\r')) e--;
    n = (size_t)(e - p);
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n);
    out[n] = 0;
    return 1;
}

static int run(void) {
    fflush(stdout);
    return system(cmd);
}

/* Whether the program printed what file.out holds, if there is one. */
static int matches(const char *file) {
    static char want[65536];
    size_t n;
    FILE *f;
    char *dot;
    snprintf(cmd, sizeof cmd - 8, "%s", file);
    dot = strrchr(cmd, '.');
    strcpy(dot ? dot : cmd + strlen(cmd), ".out");
    f = fopen(cmd, "rb");
    if (!f) return 1;
    n = fread(want, 1, sizeof want - 1, f);
    fclose(f);
    want[n] = 0;
    snprintf(cmd, sizeof cmd, "%s/test.log", tmp);
    slurp(cmd);
    for (dot = strchr(text, '\r'); dot; dot = strchr(dot, '\r')) memmove(dot, dot + 1, strlen(dot)); /* Windows */
    snprintf(cmd, sizeof cmd, "wrong output");
    return !strcmp(text, want);
}

static void result(int ok, const char *file, const char *how) {
    if (ok) { passes++; if (verbose) printf("ok    %s %s\n", file, how); return; }
    fails++;
    printf("FAIL  %s %s\n      %s\n", file, how, cmd);
    slurp(strcat(strcpy(cmd, tmp), "/test.log"));
    printf("%.2000s", text);
}

static void test(const char *file) {
    static const char *const opts[] = {"-O0", "-O1", "-O2"};
    char want[256], extra[256] = "";
    int i, neg, rc;
    if (!slurp(file)) { snprintf(cmd, sizeof cmd, "cannot read it"); result(0, file, ""); return; }
    directive("flags: ", extra, sizeof extra);
    neg = directive("/* error: ", want, sizeof want);
    if (neg || directive("/* warning: ", want, sizeof want)) {
        snprintf(cmd, sizeof cmd, "%s %s %s -c %s -o %s/test.o > %s/test.log 2>&1", rcc, flags, extra, file, tmp, tmp);
        rc = run();
        snprintf(cmd, sizeof cmd, "%s/test.log", tmp);
        slurp(cmd);
        snprintf(cmd, sizeof cmd, "expected %s: %s", neg ? "error" : "warning", want);
        result((rc != 0) == neg && strstr(text, want) && !strstr(text, " fault"), file, "");
        return;
    }
    i = directive("skip-run", want, sizeof want);
    if (!norun && !i) {
        snprintf(cmd, sizeof cmd, "%s %s %s -run %s > %s/test.log 2>&1", rcc, flags, extra, file, tmp);
        result(!run() && matches(file), file, "-run");
    }
    for (i = 0; i < 3; i++) {
        snprintf(cmd, sizeof cmd, "%s -w %s %s %s %s -o %s/test.exe > %s/test.log 2>&1", rcc, flags, extra, opts[i], file, tmp, tmp);
        if (run()) { result(0, file, opts[i]); continue; }
        if (wrap[0]) snprintf(cmd, sizeof cmd, "%s %s/test.exe > %s/test.log 2>&1", wrap, tmp, tmp);
        else {
            char *p;
            snprintf(cmd, sizeof cmd, "%s/test.exe > %s/test.log 2>&1", tmp, tmp);
            for (p = cmd; *p && *p != '>'; p++) if (*p == '/' && RAND_MAX == 32767) *p = '\\'; /* cmd.exe */
        }
        result(!run() && matches(file), file, opts[i]);
    }
}

int main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "-norun")) norun = 1;
        else if (argv[i][0] == '-' && i + 1 < argc) {
            const char *v = argv[i + 1];
            if (!strcmp(argv[i], "-rcc")) rcc = v;
            else if (!strcmp(argv[i], "-flags")) flags = v;
            else if (!strcmp(argv[i], "-wrap")) wrap = v;
            else if (!strcmp(argv[i], "-tmp")) tmp = v;
            i++;
        } else test(argv[i]);
    }
    printf("%d passed, %d failed\n", passes, fails);
    return fails != 0;
}
