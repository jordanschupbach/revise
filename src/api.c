/* The public API and the command-line driver. */

RCC_State *RCC_new(void) {
    RCC_State *S = calloc(1, sizeof *S);
    if (!S) return NULL;
    S->arch = RCC_HOST_ARCH;
    S->os = RCC_HOST_OS;
    S->unit = 1;
    S->cstd = 2017;
    S->cgnu = 1;
    S->defaultlibs = S->gotdata = 1; /* the result may be run from memory */
    return S;
}

void RCC_delete(RCC_State *S) {
    int i;
    RCC_Decl *d;
    if (!S) return;
    RCC_unload(S);
    RCC_EXT_FREE(S);
    for (i = 0; i < S->nfilev; i++) free(S->filetab[i]->buf);
    for (i = 0; i < S->nsec; i++) { free(S->sec[i].d.p); free(S->sec[i].rel); }
    for (d = S->fnhead; d; d = d->fnnext) if (d->fn != S->f) RCC_dropfunc(S, d->fn, 1);
    RCC_dropfunc(S, S->freefn, 1);
    RCC_dropfunc(S, S->f, 1);
    free(S->filetab); free(S->inc); free(S->ipath); free(S->sysinc); free(S->defs.p); free(S->syms); free(S->ctx); free(S->tv); free(S->ifs);
    free(S->packs); free(S->scope); free(S->cases); free(S->labels); free(S->ltaken); free(S->ib.p); free(S->ibrel);
    free(S->loc); free(S->freehome); free(S->var); free(S->phis); free(S->seg); free(S->homes); free(S->land); free(S->fix); free(S->sec); free(S->lsym); free(S->dlls); free(S->libpath); free(S->host); free(S->dr); free(S->groups); free(S->weakal);
    RCC_release(&S->perm);
    RCC_release(&S->tmp);
    RCC_release(&S->toks);
    RCC_release(&S->bodytoks);
    free(S);
}

void RCC_set_diag(RCC_State *S, RCC_DiagFn *fn, void *user) { S->diag = fn; S->diaguser = user; }

static void RCC_addpath(RCC_State *S, const char ***v, int *n, int *cap, const char *s, size_t len) {
    if (*n >= *cap) *v = RCC_grow(S, *v, cap, sizeof **v);
    (*v)[(*n)++] = RCC_strn(S, s, len);
}

/* Adds the directories of a ':' (or, on Windows, ';') separated list. */
static void RCC_addpaths(RCC_State *S, const char ***v, int *n, int *cap, const char *s) {
    const char *e;
    int sep = RCC_HOST_OS == RCC_WINDOWS ? ';' : ':';
    if (!s) return;
    for (; *s; s = *e ? e + 1 : e) {
        for (e = s; *e && *e != sep; e++) {}
        if (e > s) RCC_addpath(S, v, n, cap, s, (size_t)(e - s));
    }
}

/* Reads RCC_<name>, or for other targets e.g. RCC_ARM64_LINUX_<name>. */
static const char *RCC_targetenv(RCC_State *S, int native, const char *name) {
    static const char *const cpus[] = {"X64", "ARM64"}, *const oses[] = {"LINUX", "MACOS", "WINDOWS"};
    return getenv(native ? RCC_fmt(S, "RCC_%s", name) : RCC_fmt(S, "RCC_%s_%s_%s", cpus[S->arch], oses[S->os], name));
}

/* Apple's headers and library stubs, wherever they are installed. */
static void RCC_addsdk(RCC_State *S, const char ***v, int *n, int *cap, const char *dir) {
    const char *root = getenv("SDKROOT"), *p;
    p = RCC_fmt(S, "%s/%s", root ? root : "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk", dir);
    RCC_addpath(S, v, n, cap, p, strlen(p));
    if (root) return;
    p = RCC_fmt(S, "/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/%s", dir);
    RCC_addpath(S, v, n, cap, p, strlen(p));
}

/* Settles everything that depends on the options, once. */
static void RCC_setup(RCC_State *S) {
    static const uint8_t kinds[] = {RCC_VOID, RCC_BOOL, RCC_CHAR, RCC_SCHAR, RCC_UCHAR, RCC_SHORT, RCC_USHORT, RCC_INT, RCC_UINT,
                                    RCC_LONG, RCC_ULONG, RCC_LLONG, RCC_ULLONG, RCC_FLOAT, RCC_DOUBLE, RCC_LDOUBLE};
    int i, native = S->os == RCC_HOST_OS && S->arch == RCC_HOST_ARCH;
    if (S->A) return;
    S->A = S->arch == RCC_ARM64 ? &RCC_a64 : S->os == RCC_WINDOWS ? &RCC_x64win : &RCC_x64sysv;
    S->longsize = S->os == RCC_WINDOWS ? 4 : 8;
    S->ld64 = S->os == RCC_MACOS && S->arch == RCC_ARM64;
    S->ldsize = S->ld64 ? 8 : 16;
    S->ms_bitfields = S->os == RCC_WINDOWS;
    if (S->arch == RCC_ARM64 && S->os == RCC_LINUX) S->unsigned_char = 1;
    RCC_lex_init(S);
    RCC_link_init(S);
    for (i = 0; i < (int)sizeof kinds; i++) { S->types[i].kind = kinds[i]; S->types[i].uq = &S->types[i]; }
    S->t_size = &S->types[S->longsize == 8 ? RCC_ULONG : RCC_ULLONG];
    S->t_ptrdiff = &S->types[S->longsize == 8 ? RCC_LONG : RCC_LLONG];
    S->t_nullptr = NULL;
    S->t_wchar = &S->types[S->os == RCC_WINDOWS ? RCC_USHORT : S->unsigned_char ? RCC_UINT : RCC_INT];
    S->t_voidp = RCC_ptrto(S, &S->types[RCC_VOID]);
    S->t_charp = RCC_ptrto(S, &S->types[RCC_CHAR]);
    S->t_valist = S->t_charp;
    if (S->os == RCC_LINUX) { /* a struct; on x64, an array of one struct */
        RCC_Type *t = RCC_newtype(S, RCC_STRUCT, NULL);
        t->rec = RCC_alloc(S, &S->perm, sizeof *t->rec);
        t->rec->size = S->arch == RCC_X64 ? 24 : 32;
        t->rec->align = 8;
        t->rec->complete = 1;
        S->t_valist = S->arch == RCC_X64 ? RCC_arrayof(S, t, 1) : t;
    }
    /* header search order: -I, the compiler's own, then the system's */
    S->nuserinc = S->nipath;
    if (!S->nostdinc) RCC_EXT_PATHS(S, native)
    RCC_addpath(S, &S->ipath, &S->nipath, &S->cipath, "", 0);
    if (!S->nostdinc) {
        for (i = 0; i < S->nsysinc; i++) RCC_addpath(S, &S->ipath, &S->nipath, &S->cipath, S->sysinc[i], strlen(S->sysinc[i]));
        RCC_addpaths(S, &S->ipath, &S->nipath, &S->cipath, RCC_targetenv(S, native, "INCLUDE_PATH"));
#ifdef RCC_DEFAULT_INCLUDE
        if (native) RCC_addpaths(S, &S->ipath, &S->nipath, &S->cipath, RCC_DEFAULT_INCLUDE);
#endif
        if (S->os == RCC_LINUX) {
            RCC_addpaths(S, &S->ipath, &S->nipath, &S->cipath, S->arch == RCC_X64 ? "/usr/local/include:/usr/include/x86_64-linux-gnu" : "/usr/include/aarch64-linux-gnu");
            RCC_addpath(S, &S->ipath, &S->nipath, &S->cipath, "/usr/include", 12);
        }
        if (S->os == RCC_MACOS) RCC_addsdk(S, &S->ipath, &S->nipath, &S->cipath, "usr/include");
    }
    RCC_addpaths(S, &S->libpath, &S->nlibpath, &S->clibpath, RCC_targetenv(S, native, "LIBRARY_PATH"));
    if (!S->dynlinker) S->dynlinker = RCC_targetenv(S, native, "DYNAMIC_LINKER");
#ifdef RCC_DEFAULT_LIBRARY
    if (native) RCC_addpaths(S, &S->libpath, &S->nlibpath, &S->clibpath, RCC_DEFAULT_LIBRARY);
#endif
#ifdef RCC_DEFAULT_LINKER
    if (native && !S->dynlinker) S->dynlinker = RCC_DEFAULT_LINKER;
#endif
    if (S->os == RCC_MACOS) RCC_addsdk(S, &S->libpath, &S->nlibpath, &S->clibpath, "usr/lib");
    if (S->os == RCC_LINUX)
        RCC_addpaths(S, &S->libpath, &S->nlibpath, &S->clibpath, S->arch == RCC_X64 ?
            "/usr/local/lib:/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu:/usr/lib64:/lib64:/usr/lib:/lib" : "/usr/local/lib:/usr/lib/aarch64-linux-gnu:/lib/aarch64-linux-gnu:/usr/lib64:/lib64:/usr/lib:/lib");
}

/* Runs fn with errors caught; the pattern behind every API entry point. */
static int RCC_try(RCC_State *S, void (*fn)(RCC_State *, const char *, const char *), const char *a, const char *b) {
    jmp_buf jb, *old = S->err;
    int n = S->nerrors;
    S->err = &jb;
    if (!setjmp(jb)) { RCC_setup(S); fn(S, a, b); }
    S->err = old;
    return S->nerrors > n ? -1 : 0;
}

static void RCC_dolib(RCC_State *S, const char *name, const char *unused) { (void)unused; RCC_loadlib(S, name); }

/* One more directory where a program looks for shared libraries, or several with ':' between. */
static void RCC_addrpath(RCC_State *S, const char *p, size_t n) {
    size_t k = S->rpath ? strlen(S->rpath) + 1 : 0;
    char *d = RCC_alloc(S, &S->perm, k + n + 1);
    if (k) { memcpy(d, S->rpath, k - 1); d[k - 1] = ':'; }
    memcpy(d + k, p, n);
    S->rpath = d;
}

/* The linker options that make sense here: -Wl,name=value or -Wl,name,value. */
static int RCC_linkopts(RCC_State *S, const char *o) {
    static const char *const names[] = {"-soname", "-rpath", "-dynamic-linker", "-e", "--entry", "-h", "-install_name"};
    const char **to[7], *v;
    size_t i, n;
    to[0] = to[5] = to[6] = &S->soname; to[1] = &S->rpath; to[2] = &S->dynlinker; to[3] = to[4] = &S->entry;
    while (*o) {
        n = strcspn(o, ",=");
        for (i = 0; i < 7; i++) if (strlen(names[i]) == n && !strncmp(o, names[i], n)) break;
        if (i < 7 && o[n]) {
            v = o + n + 1;
            n = strcspn(v, ",");
            if (i == 1) RCC_addrpath(S, v, n); else *to[i] = RCC_strn(S, v, n);
            o = v + n;
        } else {
            if (!strncmp(o, "-E", n) || !strncmp(o, "--export-dynamic", n)) S->rdynamic = 1;
            o += strcspn(o, ","); /* others only tune other linkers */
        }
        if (*o) o++;
    }
    return 0;
}

/* The version of the language, the text after -std=. */
static int RCC_setstd(RCC_State *S, const char *v) {
    static const struct { char name[7]; short year; } vs[] = {{"89", 1989}, {"90", 1989}, {"1990", 1989}, {"95", 1995}, {"199409", 1995},
        {"99", 1999}, {"9x", 1999}, {"1999", 1999}, {"11", 2011}, {"1x", 2011}, {"2011", 2011}, {"17", 2017}, {"18", 2017}, {"2017", 2017}, {"2018", 2017},
        {"23", 2023}, {"2x", 2023}, {"2024", 2023}};
    int gnu = !strncmp(v, "gnu", 3), i;
    size_t n = gnu ? 3 : !strncmp(v, "iso9899:", 8) ? 8 : 1;
    if (n == 1 && *v != 'c') return -1;
    if (v[n] == '+') return RCC_EXT_STD(S, v + n, gnu);
    for (i = 0; i < (int)(sizeof vs / sizeof *vs); i++)
        if (!strcmp(v + n, vs[i].name)) { S->cstd = vs[i].year; S->cgnu = gnu; return 0; }
    return -1;
}

int RCC_option(RCC_State *S, const char *o) {
    jmp_buf jb, *old = S->err;
    int r;
    S->err = &jb;
    if (setjmp(jb)) { S->err = old; return -1; }
    r = 0;
    if (o[0] != '-') r = -1;
    else if (o[1] == 'O') S->opt = !o[2] ? 1 : o[2] >= '0' && o[2] <= '9' ? o[2] - '0' : 2;
    else if (o[1] == 'I') RCC_addpath(S, &S->ipath, &S->nipath, &S->cipath, o + 2, strlen(o + 2));
    else if (o[1] == 'L') RCC_addpath(S, &S->libpath, &S->nlibpath, &S->clibpath, o + 2, strlen(o + 2));
    else if (o[1] == 'D' || o[1] == 'U') {
        const char *eq = strchr(o, '=');
        RCC_puts(S, &S->defs, o[1] == 'D' ? "#define " : "#undef ");
        RCC_put(S, &S->defs, o + 2, eq ? (size_t)(eq - o - 2) : strlen(o + 2));
        if (o[1] == 'D') { RCC_puts(S, &S->defs, " "); RCC_puts(S, &S->defs, eq ? eq + 1 : "1"); }
        RCC_puts(S, &S->defs, "\n");
    } else if (!strcmp(o, "-w")) S->nowarn = 1;
    else if (!strcmp(o, "-Wall") || !strcmp(o, "-Wextra")) S->wall = 1;
    else if (!strcmp(o, "-Werror")) S->werror = 1;
    else if (!strcmp(o, "-nostdinc")) S->nostdinc = 1;
    else if (!strcmp(o, "-fPIC") || !strcmp(o, "-fpic")) S->pic = 1;
    else if (!strcmp(o, "-funsigned-char")) S->unsigned_char = 1;
    else if (!strcmp(o, "-fno-exceptions")) S->noeh = 1;
    else if (!strcmp(o, "-Wno-narrowing")) S->narrow = 1;
    else if (RCC_EXT_OPTION(S, o)) {}
    else if (!strcmp(o, "-shared")) S->shared = S->pic = 1;
    else if (!strcmp(o, "-static")) S->staticlink = 1;
    else if (!strcmp(o, "-pie")) S->pie = S->gotdata = 1;
    else if (!strcmp(o, "-no-pie")) S->pie = 0;
    else if (!strcmp(o, "-mwindows")) S->subsystem = 2;
    else if (!strcmp(o, "-mconsole")) S->subsystem = 3;
    else if (!strcmp(o, "-rdynamic")) S->rdynamic = 1;
    else if (!strcmp(o, "-nostdlib")) S->nostdlib = 1;
    else if (!strncmp(o, "-stdlib=", 8)) S->cxxlib = o + 8;
    else if (!strncmp(o, "-std=", 5)) r = RCC_setstd(S, o + 5);
    else if (!strcmp(o, "-ansi")) { r = RCC_setstd(S, "c89"); (void)RCC_setstd(S, "c++98"); }
    else if (!strcmp(o, "-g")) S->dbg = 1;
    else if (!strcmp(o, "-s")) S->dbg = 0;
    else if (!strncmp(o, "-Wl,", 4)) r = RCC_linkopts(S, o + 4);
    else if (!strncmp(o, "--target=", 9)) {
        const char *t = o + 9;
        S->arch = strstr(t, "aarch64") || strstr(t, "arm64") ? RCC_ARM64 : RCC_X64;
        S->os = strstr(t, "windows") || strstr(t, "mingw") ? RCC_WINDOWS : strstr(t, "darwin") || strstr(t, "macos") ? RCC_MACOS : RCC_LINUX;
    } else if (o[1] == 'l') r = RCC_try(S, RCC_dolib, o + 2, NULL);
    else if (!strncmp(o, "-W", 2) || !strncmp(o, "-f", 2) || !strncmp(o, "-m", 2) || !strncmp(o, "-g", 2) || !strcmp(o, "-pthread") ||
             !strcmp(o, "-pipe") || !strcmp(o, "-pedantic")) {} /* accepted for compatibility */
    else r = -1;
    S->err = old;
    return r;
}

static void RCC_dosource(RCC_State *S, const char *path, const char *src) {
    size_t n;
    char *buf;
    S->stack = (uintptr_t)&n;
    if (src) {
        n = strlen(src);
        buf = RCC_xrealloc(S, NULL, n + 1);
        memcpy(buf, src, n + 1);
    } else {
        buf = RCC_slurp(S, path, &n);
        if (!buf) RCC_error(S, 0, "cannot read '%s'", path);
    }
    S->unit++;
    S->std = *path == '<' ? 2017 : S->cstd; /* <...> is code of the compiler's own */
    S->gnu = *path == '<' || S->cgnu;
    RCC_EXT_SOURCE(S, path)
    RCC_pp_start(S, path, buf, n);
    if (S->pponly) RCC_pp_print(S, stdout);
    else RCC_EXT_UNIT(S) RCC_unit(S);
}

static void RCC_doobject(RCC_State *S, const char *path, const char *unused) { (void)unused; if (S->os == RCC_WINDOWS) RCC_coff_object(S, path); else if (S->os == RCC_MACOS) RCC_macho_object(S, path); else RCC_elf_object(S, path); }
static void RCC_doexe(RCC_State *S, const char *path, const char *unused) { (void)unused; if (S->os == RCC_WINDOWS) RCC_pe_exe(S, path); else if (S->os == RCC_MACOS) RCC_macho_exe(S, path); else RCC_elf_exe(S, path); }

/* C source, or anything a linker takes. */
static void RCC_dofile(RCC_State *S, const char *path, const char *unused) {
    size_t n = strlen(path);
    (void)unused;
    if (S->lang || RCC_EXT_ISSRC(S, path) || (n > 2 && path[n - 2] == '.' && (path[n - 1] == 'c' || path[n - 1] == 'h' || path[n - 1] == 'i'))) RCC_dosource(S, path, NULL);
    else RCC_loadfile(S, path);
}

int RCC_compile_string(RCC_State *S, const char *name, const char *src) { return RCC_try(S, RCC_dosource, name, src); }
int RCC_add_file(RCC_State *S, const char *path) { return RCC_try(S, RCC_dofile, path, NULL); }
int RCC_write_object(RCC_State *S, const char *path) { return RCC_try(S, RCC_doobject, path, NULL); }
int RCC_write_exe(RCC_State *S, const char *path) { return RCC_try(S, RCC_doexe, path, NULL); }
int RCC_relocate(RCC_State *S) { return RCC_try(S, RCC_dorelocate, NULL, NULL); }

int RCC_define_symbol(RCC_State *S, const char *name, void *addr) {
    jmp_buf jb, *old = S->err;
    S->err = &jb;
    if (setjmp(jb)) { S->err = old; return -1; }
    RCC_GROW(S, S->host, S->nhost, S->chost);
    S->host[S->nhost].name = RCC_strn(S, name, strlen(name));
    S->host[S->nhost++].addr = addr;
    S->err = old;
    return 0;
}

void *RCC_symbol(RCC_State *S, const char *name) {
    int i;
    if (S->relocated)
        for (i = 1; i < S->nlsym; i++) {
            RCC_LSym *y = &S->lsym[i];
            if (y->bind != RCC_LOCAL && y->sec > 0 && !strcmp(y->name + (S->os == RCC_MACOS), name)) return S->image + S->sec[y->sec].foff + y->val;
        }
    return NULL;
}

int RCC_run(RCC_State *S, int argc, char **argv) {
    union { void *p; int (*f)(int, char **); } u;
    if (!S->relocated && RCC_relocate(S)) return -1;
    u.p = RCC_symbol(S, "main");
    if (!u.p) { RCC_warn(S, 0, "the program has no 'main'"); return -1; }
    return u.f(argc, argv);
}

/* ---- the command line ---- */

static RCC_State *RCC_running; /* the program of -run, which may call exit */
static void RCC_atend(void) { if (RCC_running) RCC_unload(RCC_running); }

static const char RCC_usage[] =
    "usage: " RCC_PROG " [options] file...\n"
    "       " RCC_PROG " [options] -run file.c [arguments]\n"
    "  -c             compile to an object file\n"
    "  -E             preprocess only\n"
    "  -o FILE        name of the output\n"
    "  -run           compile, then run from memory\n"
    "  -x LANGUAGE    of the files after it, whatever their names\n"
    "  -O0 -O1 -O2    optimization level\n"
    "  -std=c89 c95 c99 c11 c17 c23, or gnu89 ... gnu23    version of C (gnu17)\n"
    RCC_EXT_USAGE
    "  -IDIR -DX=Y -UX -include FILE   preprocessor options\n"
    "  -LDIR -lNAME -shared -static -pie -rdynamic -nostdlib -Wl,...   linker options\n"
    "  -g             keep the symbol table in programs\n"
    "  -MD -MMD -MF FILE   write a makefile fragment listing the headers used\n"
    "  -w -Wall -Werror    warnings\n"
    "  --target=x86_64-linux | aarch64-linux | aarch64-macos | x86_64-windows\n";

/* path with its directories removed and its extension replaced */
static char *RCC_outname(const char *path, const char *ext) {
    const char *b = path, *p, *dot;
    char *r;
    for (p = path; *p; p++) if (*p == '/' || (RCC_HOST_OS == RCC_WINDOWS && *p == '\\')) b = p + 1;
    dot = strrchr(b, '.');
    if (!dot) dot = p;
    r = malloc((size_t)(dot - b) + strlen(ext) + 1);
    if (r) { memcpy(r, b, (size_t)(dot - b)); strcpy(r + (dot - b), ext); }
    return r;
}

static int RCC_writedeps(RCC_State *S, const char *path, const char *target, int system) {
    FILE *f = fopen(path, "w");
    int i;
    if (!f) { fprintf(stderr, RCC_PROG ": cannot write '%s'\n", path); return -1; }
    fprintf(f, "%s:", target);
    for (i = 0; i < S->nfilev; i++)
        if (S->filetab[i]->path[0] != '<' && (system || S->filetab[i]->dir <= S->nuserinc)) fprintf(f, " \\\n  %s", S->filetab[i]->path);
    fputc('\n', f);
    return fclose(f);
}

/* Replaces the argument @FILE by the arguments in it, which spaces separate and quotes or \ keep together.
   They live until the process ends. Returns the new list, or NULL if there is a file that cannot be read. */
static char **RCC_atfiles(int *argc, char **argv) {
    int i, n = 0, cap = *argc + 1;
    char **v = malloc((size_t)cap * sizeof *v), **w, *s, *o;
    for (i = 0; v && i < *argc; i++) {
        FILE *f;
        size_t len = 0, got, max = 0;
        if (argv[i][0] != '@' || !i) { v[n++] = argv[i]; continue; }
        if (!(f = fopen(argv[i] + 1, "rb"))) { fprintf(stderr, RCC_PROG ": cannot read '%s'\n", argv[i] + 1); free(v); return NULL; }
        s = NULL;
        do {
            if (!(o = realloc(s, (max = max * 2 + 4096) + 1))) { free(s); free(v); fclose(f); return NULL; }
            s = o;
            len += got = fread(s + len, 1, max - len, f);
        } while (got);
        fclose(f);
        s[len] = 0;
        for (;;) {
            int q = 0;
            while (*s && strchr(" \t\r\n", *s)) s++;
            if (!*s) break;
            if (n + *argc - i >= cap) { if (!(w = realloc(v, (size_t)(cap *= 2) * sizeof *v))) { free(v); return NULL; } v = w; }
            v[n++] = o = s;
            for (; *s && (q || !strchr(" \t\r\n", *s)); s++) {
                if (*s == q) q = 0;
                else if (!q && (*s == '"' || *s == '\'')) q = *s;
                else { if (*s == '\\' && s[1] && q != '\'') s++; *o++ = *s; }
            }
            if (*s) s++;
            *o = 0;
        }
    }
    if (v) v[*argc = n] = NULL;
    return v;
}

int RCC_main(int argc, char **argv) {
    static const char *const joined[] = {"-I", "-D", "-U", "-L", "-l", "-framework", "-install_name"}; /* the value may be a separate argument */
    const char *out = NULL, *dep = NULL, *target = NULL;
    RCC_State *S = NULL;
    int i, r = 0, mode = 0, md = 0, nsrc = 0, last, pass;
    for (i = 1; i < argc && strcmp(argv[i], "-run"); i++) if (argv[i][0] == '@') { if (!(argv = RCC_atfiles(&argc, argv))) return 1; break; }
    last = argc;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(a, "-c") || !strcmp(a, "-E")) mode = a[1];
        else if (!strcmp(a, "-S")) { fprintf(stderr, RCC_PROG ": -S is not supported: machine code is written directly\n"); return 1; }
        else if (!strcmp(a, "-run")) { mode = 'r'; if (i + 1 < argc) { last = i + 2; nsrc++; } break; }
        else if (!strcmp(a, "-MD")) md = 2;
        else if (!strcmp(a, "-MMD")) md = 1;
        else if (!strcmp(a, "-MF") && i + 1 < argc) dep = argv[++i];
        else if (!strcmp(a, "-MT") && i + 1 < argc) target = argv[++i];
        else if (!strcmp(a, "-v") || !strcmp(a, "--version")) { printf(RCC_PROG " %s\n", RCC_VERSION); return 0; }
        else if (!strcmp(a, "-h") || !strcmp(a, "--help")) { fputs(RCC_usage, stdout); return 0; }
        else if (!strcmp(a, "-include") || !strcmp(a, "-isystem") || !strcmp(a, "-x")) i++;
        else if (a[0] != '-') nsrc++;
    }
    if (!nsrc) { fputs(RCC_usage, stderr); return 1; }
    if (out && mode == 'c' && nsrc > 1) { fprintf(stderr, RCC_PROG ": -o cannot name the output of several files\n"); return 1; }
    /* With -c, each file gets a state of its own. pass counts the files done. */
    for (pass = 0; pass < (mode == 'c' ? nsrc : 1) && !r; pass++) {
        int src = 0, ran = 0, inputs = 0;
        char *made = NULL;
        const char *file = NULL;
        if (!(S = RCC_new())) return 1;
        S->gotdata = mode == 'r';
        S->pponly = mode == 'E';
        for (src = 0; src < 2 && !r; src++) /* options first, then files and libraries in order */
            for (i = 1; i < last && !r; i++) {
                char *a = argv[i], *tmp = NULL;
                size_t k;
                if (!strcmp(a, "-o") || !strcmp(a, "-MF") || !strcmp(a, "-MT")) { i++; continue; }
                if (!strcmp(a, "-x") && i + 1 < last) { i++; S->lang = src && strcmp(argv[i], "none") ? argv[i] : NULL; continue; } /* for the files after it */
                if (!strcmp(a, "-c") || !strcmp(a, "-E") || !strcmp(a, "-run") || !strcmp(a, "-MD") || !strcmp(a, "-MMD")) continue;
                if (a[0] != '-') {
                    if (!src || (mode == 'c' && inputs++ != pass)) continue;
                    file = a;
                    r = RCC_add_file(S, a);
                    continue;
                }
                if (!strcmp(a, "-include") && i + 1 < last) {
                    i++;
                    if (!src) { RCC_puts(S, &S->defs, "#include \""); RCC_puts(S, &S->defs, argv[i]); RCC_puts(S, &S->defs, "\"\n"); }
                    continue;
                }
                if (!strcmp(a, "-isystem") && i + 1 < last) { if (!src) RCC_addpath(S, &S->sysinc, &S->nsysinc, &S->csysinc, argv[i + 1], strlen(argv[i + 1])); i++; continue; }
                for (k = 0; k < 7; k++)
                    if (!strcmp(a, joined[k]) && i + 1 < last) {
                        tmp = malloc(strlen(argv[++i]) + 20);
                        if (!tmp) return 1;
                        strcpy(tmp, k == 5 ? "-l" : k == 6 ? "-Wl,-install_name," : a);
                        a = strcat(tmp, argv[i]);
                    }
                if ((a[1] == 'l') == src && (a[1] != 'l' || mode != 'c') && RCC_option(S, a)) {
                    if (a[1] != 'l') fprintf(stderr, RCC_PROG ": unknown option '%s'\n", a);
                    r = 1;
                }
                free(tmp);
            }
        if (!r && mode == 'c') {
            if (!out) made = RCC_outname(file, S->os == RCC_WINDOWS ? ".obj" : ".o");
            r = RCC_write_object(S, out ? out : made);
        } else if (!r && mode == 'r') {
            r = RCC_relocate(S);
            if (!r) { ran = 1; RCC_running = S; atexit(RCC_atend); r = RCC_run(S, argc - last + 1, argv + last - 1); RCC_running = NULL; }
        }
        else if (!r && !mode) r = RCC_write_exe(S, out ? out : S->os == RCC_WINDOWS ? "a.exe" : "a.out");
        if (!r && md && file) {
            char *d = dep ? NULL : RCC_outname(out ? out : file, ".d"), *t = target || out ? NULL : RCC_outname(file, ".o");
            r = RCC_writedeps(S, dep ? dep : d, target ? target : out ? out : t, md == 2);
            free(d); free(t);
        }
        free(made);
        RCC_delete(S);
        if (ran) return r;
    }
    return r ? 1 : 0;
}
