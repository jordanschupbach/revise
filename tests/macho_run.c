/* Runs an arm64 macOS program on arm64 Linux, to test rcc's macOS output
   without a Mac: a minimal stand-in for Apple's loader. Not part of rcc, and
   the only C file here that needs GNU C (it builds with an arm64 Linux gcc).

   Symbols come from the image's dylibs, then from glibc without the leading
   '_'. Apple passes variadic arguments on the stack, so the printf family gets
   entry points that build glibc's va_list from the stack. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

typedef struct Image {
    const char *name;
    uint8_t *file, *linkedit;
    intptr_t slide;
    uint8_t *seg[8];
    int nseg, ndep;
    struct Image *dep[16];
    uint32_t info[10]; /* LC_DYLD_INFO */
    uint64_t entry;
} Image;

static void die(const char *what, const char *arg) { fprintf(stderr, "macho_run: %s %s\n", what, arg); exit(99); }

/* ---- variadic functions ---- */
/* A long double is a double on macOS, so "%Lf" must become "%f". */
static const char *fix(const char *f) {
    static char b[4][4096];
    static int k;
    char *to = b[k = (k + 1) & 3], *q = to;
    for (; *f && q < to + 4095; f++) if (*f != 'L' || !strchr("fFeEgGaA", f[1])) *q++ = *f;
    *q = 0;
    return to;
}
#define STACK_LIST(sp) { .__stack = (sp), .__gr_offs = 0, .__vr_offs = 0 }
int v_printf(const char *f, void *sp) { va_list a = STACK_LIST(sp); return vprintf(fix(f), a); }
int v_fprintf(FILE *o, const char *f, void *sp) { va_list a = STACK_LIST(sp); return vfprintf(o, fix(f), a); }
int v_sprintf(char *b, const char *f, void *sp) { va_list a = STACK_LIST(sp); return vsprintf(b, fix(f), a); }
int v_snprintf(char *b, size_t n, const char *f, void *sp) { va_list a = STACK_LIST(sp); return vsnprintf(b, n, fix(f), a); }
int v_sscanf(const char *b, const char *f, void *sp) { va_list a = STACK_LIST(sp); return vsscanf(b, fix(f), a); }
int v_open(const char *p, int flags, int *sp) { return open(p, flags, *sp); }
void v_flush(char *p, size_t n) { __builtin___clear_cache(p, p + n); }
/* Apple's va_list is a plain pointer to the arguments */
extern char e_printf[], e_fprintf[], e_sprintf[], e_snprintf[], e_sscanf[], e_open[], e_tlv[];
__asm__("e_printf: mov x1, sp\n b v_printf\n"
        "e_fprintf: mov x2, sp\n b v_fprintf\n"
        "e_sprintf: mov x2, sp\n b v_sprintf\n"
        "e_snprintf: mov x3, sp\n b v_snprintf\n"
        "e_sscanf: mov x2, sp\n b v_sscanf\n"
        "e_open: mov x2, sp\n b v_open\n"
        "e_tlv: ldr x16, [x0, 8]\n ldr x0, [x0, 16]\n add x0, x0, x16\n ret\n"); /* may change only x0, x16, x17 */

static const struct { const char *name; void *addr; } special[] = {
    {"_printf", e_printf}, {"_fprintf", e_fprintf}, {"_sprintf", e_sprintf}, {"_snprintf", e_snprintf}, {"_sscanf", e_sscanf}, {"_open", e_open},
    {"_vprintf", v_printf}, {"_vfprintf", v_fprintf}, {"_vsprintf", v_sprintf}, {"_vsnprintf", v_snprintf}, {"__tlv_bootstrap", e_tlv},
    {"_sys_icache_invalidate", v_flush}, {"_strtold", strtod}, {"dyld_stub_binder", e_tlv} /* never called: everything is bound at once */};

static uint64_t uleb(const uint8_t **p) {
    uint64_t v = 0;
    int s = 0;
    do v |= (uint64_t)(**p & 127) << s, s += 7; while (*(*p)++ & 128);
    return v;
}

static int64_t sleb(const uint8_t **p) {
    uint64_t v = 0;
    int s = 0;
    do v |= (uint64_t)(**p & 127) << s, s += 7; while (*(*p)++ & 128);
    if (s < 64 && (*p)[-1] & 64) v |= ~(uint64_t)0 << s;
    return (int64_t)v;
}

static void *exported(Image *im, const char *s) { /* walks the export trie */
    const uint8_t *t = im->linkedit + im->info[8], *p = t;
    if (!im->info[9]) return NULL;
    for (;;) {
        uint64_t n = uleb(&p);
        int kids;
        if (!*s) {
            if (!n) return NULL;
            uleb(&p);
            return im->seg[0] + uleb(&p);
        }
        p += n;
        for (kids = *p++; kids; kids--) {
            size_t len = strlen((const char *)p);
            if (!strncmp((const char *)p, s, len)) { s += len; p += len + 1; p = t + uleb(&p); break; }
            p += len + 1;
            uleb(&p);
        }
        if (!kids) return NULL;
    }
}

static void *lookup(Image *im, int ord, const char *s, int weak) {
    void *p = NULL;
    size_t i;
    for (i = 0; !p && i < sizeof special / sizeof *special; i++) if (!strcmp(s, special[i].name)) p = special[i].addr;
    if (ord > 0 && ord <= im->ndep && im->dep[ord - 1]) p = exported(im->dep[ord - 1], s);
    if (!p && *s == '_') p = dlsym(RTLD_DEFAULT, s + 1);
    if (!p && !strcmp(s, "_atexit")) p = (void *)atexit;
    if (!p && !weak) die("symbol not found:", s);
    return p;
}

static void rebase(Image *im) {
    const uint8_t *p = im->linkedit + im->info[0], *end = p + im->info[1];
    uint8_t *at = NULL;
    while (p < end) {
        int op = *p & 0xf0, imm = *p & 15;
        uint64_t n = (uint64_t)imm;
        p++;
        if (!op) break;
        if (op == 0x10) continue;
        if (op == 0x20) { at = im->seg[imm] + uleb(&p); continue; }
        if (op == 0x60) n = uleb(&p);
        else if (op != 0x50) die("rebase opcode", im->name);
        for (; n--; at += 8) *(uint64_t *)at += (uint64_t)im->slide;
    }
}

static void bind(Image *im, int lazy) {
    const uint8_t *p = im->linkedit + im->info[lazy ? 6 : 2], *end = p + im->info[lazy ? 7 : 3];
    uint8_t *at = NULL;
    const char *sym = "";
    int ord = 0, weak = 0;
    int64_t add = 0;
    while (p < end) {
        int op = *p & 0xf0, imm = *p & 15;
        p++;
        if (!op && lazy) continue;
        if (!op) break;
        switch (op) {
        case 0x10: ord = imm; break;
        case 0x20: ord = (int)uleb(&p); break;
        case 0x30: ord = imm ? imm - 16 : 0; break;
        case 0x40: weak = imm & 1; sym = (const char *)p; p += strlen(sym) + 1; break;
        case 0x50: break;
        case 0x60: add = sleb(&p); break;
        case 0x70: at = im->seg[imm] + uleb(&p); break;
        case 0x90: { char *v = lookup(im, ord, sym, weak); *(char **)at = v ? v + add : NULL; at += 8; break; }
        default: die("bind opcode", im->name);
        }
    }
}

static int gargc;
static char **gargv;
extern char **environ;

static Image *load(const char *path) {
    Image *im = calloc(1, sizeof *im);
    FILE *f = fopen(path, "rb");
    uint32_t *h, i, k;
    uint8_t *p, *base = NULL, *tls = NULL;
    size_t tlsn = 0;
    long n;
    if (!f) return NULL;
    im->name = path;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    im->file = malloc((size_t)n);
    if (fread(im->file, 1, (size_t)n, f) != (size_t)n) die("cannot read", path);
    fclose(f);
    h = (uint32_t *)im->file;
    if (h[0] != 0xfeedfacf || h[1] != 0x0100000c) die("not an arm64 Mach-O file:", path);
    base = mmap(NULL, 256 << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); /* not where it asked to be */
    for (i = 0, p = im->file + 32; i < h[4]; i++, p += ((uint32_t *)p)[1]) {
        uint32_t *c = (uint32_t *)p;
        uint64_t *q = (uint64_t *)(p + 24);
        if (c[0] == 0x19) {
            if (!strcmp((char *)p + 8, "__PAGEZERO")) { im->seg[im->nseg++] = NULL; im->slide = -(intptr_t)q[1]; continue; }
            im->seg[im->nseg++] = base + (q[0] + (uint64_t)im->slide);
            if (q[0] & 16383 || q[2] & 16383 || q[2] + q[3] > (uint64_t)n) die("misplaced segment in", path);
            if (!strcmp((char *)p + 8, "__LINKEDIT")) { im->linkedit = im->file; continue; }
            if (mprotect(im->seg[im->nseg - 1], q[1], PROT_READ | PROT_WRITE)) die("cannot map", path);
            memcpy(im->seg[im->nseg - 1], im->file + q[2], q[3]);
        } else if (c[0] == 0x80000022) memcpy(im->info, c + 2, 40);
        else if (c[0] == 0x80000028) im->entry = *(uint64_t *)(p + 8);
        else if (c[0] == 0xc) im->dep[im->ndep++] = load((char *)p + c[2]);
    }
    im->slide += (intptr_t)base;
    rebase(im);
    bind(im, 0);
    bind(im, 1);
    for (k = 0; k < 2; k++) /* thread-local data first, then constructors */
        for (i = 0, p = im->file + 32; i < h[4]; i++, p += ((uint32_t *)p)[1]) {
            uint32_t j, ns = ((uint32_t *)p)[16];
            uint8_t *s = p + 72;
            if (((uint32_t *)p)[0] != 0x19) continue;
            for (j = 0; j < ns; j++, s += 80) {
                uint8_t *a = (uint8_t *)(*(uint64_t *)(s + 32) + (uint64_t)im->slide);
                uint64_t sz = *(uint64_t *)(s + 40), m;
                uint32_t type = *(uint32_t *)(s + 64) & 255;
                if (!k && (type == 0x11 || type == 0x12)) {
                    if (!tls) tls = a;
                    tlsn = (size_t)(a + sz - tls);
                }
                if (k && type == 0x13) {
                    char *copy = aligned_alloc(64, (tlsn + 127) & ~(size_t)63);
                    memcpy(copy, tls, tlsn);
                    for (m = 0; m < sz; m += 24) *(char **)(a + m + 8) = copy;
                }
            }
        }
    im->seg[0] = im->seg[0] ? im->seg[0] : im->seg[1]; /* exported addresses count from the header */
    for (i = 0, p = im->file + 32; i < h[4]; i++, p += ((uint32_t *)p)[1])
        if (((uint32_t *)p)[0] == 0x19 && !strcmp((char *)p + 8, "__TEXT")) {
            uint64_t *q = (uint64_t *)(p + 24);
            uint8_t *t = (uint8_t *)(q[0] + (uint64_t)im->slide);
            if (mprotect(t, q[1], PROT_READ | PROT_EXEC)) die("cannot protect", path);
            __builtin___clear_cache((char *)t, (char *)t + q[1]);
        }
    return im;
}

static void hooks(Image *im, uint32_t want) {
    uint32_t *h = (uint32_t *)im->file, i, j, m;
    uint8_t *p = im->file + 32;
    int d;
    for (d = 0; want == 9 && d < im->ndep; d++) if (im->dep[d]) hooks(im->dep[d], want);
    for (i = 0; i < h[4]; i++, p += ((uint32_t *)p)[1]) {
        uint8_t *s = p + 72;
        if (((uint32_t *)p)[0] != 0x19) continue;
        for (j = 0; j < ((uint32_t *)p)[16]; j++, s += 80) {
            void (**f)(int, char **, char **) = (void *)(*(uint64_t *)(s + 32) + (uint64_t)im->slide);
            uint32_t cnt = (uint32_t)(*(uint64_t *)(s + 40) / 8);
            if ((*(uint32_t *)(s + 64) & 255) != want) continue;
            for (m = 0; m < cnt; m++) f[want == 9 ? m : cnt - 1 - m](gargc, gargv, environ);
        }
    }
}

static Image *program;
static void atend(void) { hooks(program, 10); }

int main(int argc, char **argv) {
    int (*entry)(int, char **, char **);
    if (argc < 2) die("usage: macho_run", "PROGRAM [ARGUMENTS]");
    gargc = argc - 1;
    gargv = argv + 1;
    program = load(argv[1]);
    if (!program) die("cannot open", argv[1]);
    atexit(atend);
    hooks(program, 9);
    *(void **)&entry = program->seg[1] + program->entry;
    exit(entry(gargc, gargv, environ));
}
