/* Running a program from memory, without writing a file. */

/* Finds a function or variable of the host program or its libraries. */
static void *RCC_hostsym(RCC_State *S, const char *name) {
    int i;
    void *p;
    for (i = 0; i < S->nhost; i++) if (!strcmp(S->host[i].name, name)) return S->host[i].addr;
    for (i = 0; i < S->ndll; i++) if (S->dlls[i].handle && (p = RCC_dlsym(S->dlls[i].handle, name)) != NULL) return p;
    return RCC_dlsym(NULL, name);
}

static void RCC_callall(RCC_State *S, int sec) { /* constructors or destructors */
    union { void *p; void (*f)(void); } u;
    size_t i, n = S->sec[sec].d.n / 8;
    for (i = 0; i < n; i++) {
        memcpy(&u.p, S->image + S->sec[sec].foff + (sec == RCC_FINIARR ? n - 1 - i : i) * 8, 8);
        u.f();
    }
}

/* The program's own atexit: the host's list may outlive the code. The destructor
   runs first, before those of the program itself. */
static const char RCC_memexit[] =
    "typedef struct E { struct E *next; void (*f)(void); } E; static E *all; void *malloc(__SIZE_TYPE__); void free(void *);\n"
    "int atexit(void (*f)(void)) { E *e = malloc(sizeof *e); if (!e) return -1; e->f = f; e->next = all; all = e; return 0; }\n"
    "__attribute__((destructor)) static void end(void) { E *e; while ((e = all) != 0) { all = e->next; e->f(); free(e); } }\n";

static int RCC_missing(RCC_State *S, const char *name) {
    const RCC_Sym *y = RCC_intern(S, name);
    return y->link && S->lsym[y->link - 1].sec == RCC_SEC_UNDEF && S->lsym[y->link - 1].refd;
}

static void RCC_ownexit(RCC_State *S, int need) {
    if (need || RCC_missing(S, S->os == RCC_MACOS ? "_atexit" : "atexit")) RCC_dosource(S, "<atexit>", RCC_memexit);
}

static void RCC_opendlls(RCC_State *S) {
    int i;
    for (i = 0; i < S->ndll; i++) {
        RCC_Lib *l = &S->dlls[i];
        if (!l->handle && !(l->handle = RCC_dlopen(l->name)) && !(l->handle = RCC_dlopen(l->path))) RCC_error(S, 0, "cannot load '%s'", l->path);
    }
}

static void RCC_dorelocate(RCC_State *S, const char *unused, const char *unused2) {
    uint64_t at = 0;
    size_t text = 0, textend = 0;
    int i, r;
    (void)unused; (void)unused2;
    if (S->arch != RCC_HOST_ARCH || S->os != RCC_HOST_OS) RCC_error(S, 0, "cannot run code for another system");
    if (S->relocated) RCC_error(S, 0, "already relocated");
    RCC_EXT_RUNLIBS(S)
    RCC_ownexit(S, 0);
    RCC_opendlls(S);
    if (S->os == RCC_WINDOWS) { RCC_memlibs(S); RCC_opendlls(S); }
    RCC_commons(S);
    RCC_boundaries(S);
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        void *p;
        if (y->type == RCC_ST_TLS) RCC_error(S, 0, "'%s': thread-local variables cannot be used when running in memory", y->name);
        if ((y->sec != RCC_SEC_UNDEF && !(S->os == RCC_WINDOWS && y->sec == RCC_SEC_DYN)) || !y->refd || !(p = RCC_hostsym(S, y->name + (S->os == RCC_MACOS)))) continue;
        y->sec = RCC_SEC_ABS;
        if (S->os == RCC_WINDOWS && y->type != RCC_ST_OBJ) y->type = RCC_ST_FUNC; /* COFF objects may not say; data needs an import pointer */
        y->val = (uint64_t)(uintptr_t)p;
    }
    S->inmem = 1;
    RCC_EXT_REGISTER(S, -1)
    RCC_scanrels(S, 0);
    RCC_checkundef(S);
    for (r = 0; r <= 5; r++) {
        if (r < 3) at = RCC_ALIGN(at, (uint64_t)65536); /* covers every page size in use */
        if (r == 1) text = at;
        if (r == 2) textend = at;
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            if (RCC_secrank(s) != r) continue;
            s->foff = at = RCC_ALIGN(at, (uint64_t)s->align);
            at += s->d.n;
        }
    }
    S->imagesize = (size_t)RCC_ALIGN(at + 1, (uint64_t)65536);
    S->image = RCC_mapmem(S->imagesize);
    if (!S->image) RCC_error(S, 0, "out of memory");
    for (i = 1; i < S->nsec; i++) S->sec[i].addr = (uint64_t)(uintptr_t)S->image + S->sec[i].foff;
    RCC_applyrels(S, (uint64_t)(uintptr_t)S->image);
    for (i = 1; i < S->nsec; i++)
        if (!(S->sec[i].flags & (RCC_S_BSS | RCC_S_NOALLOC)) && S->sec[i].d.n) memcpy(S->image + S->sec[i].foff, S->sec[i].d.p, S->sec[i].d.n);
    if (RCC_makeexec(S->image + text, textend - text)) RCC_error(S, 0, "the system does not allow running generated code");
    S->relocated = 1;
    RCC_EXT_REGISTER(S, 1)
    RCC_callall(S, RCC_INITARR);
}

static void RCC_unload(RCC_State *S) {
    if (S->relocated) {
        RCC_callall(S, RCC_FINIARR);
        RCC_EXT_REGISTER(S, 0)
    }
    if (S->image) RCC_unmapmem(S->image, S->imagesize);
    S->relocated = 0;
    S->image = NULL;
}
