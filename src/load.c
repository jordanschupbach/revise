/* Finding and loading input files: sources, objects, archives, libraries. */


/* Object code is kept until the state is deleted, because names point into it. */
static char *RCC_keepfile(RCC_State *S, const char *path, size_t *n) {
    char *d = RCC_slurp(S, path, n);
    RCC_File *f;
    if (!d) return NULL;
    f = RCC_alloc(S, &S->perm, sizeof *f);
    f->path = path;
    f->buf = d;
    f->base = S->nextbase; /* owns no source locations */
    RCC_GROW(S, S->filetab, S->nfilev, S->cfilev);
    S->filetab[S->nfilev++] = f;
    return d;
}

/* Tries dir/name for every library directory. */
static const char *RCC_findlib(RCC_State *S, const char *name) {
    int i;
    FILE *f;
    const char *p;
    for (i = 0; i < S->nlibpath; i++) {
        p = RCC_fmt(S, "%s/%s", S->libpath[i], name);
        if ((f = fopen(p, "rb")) != NULL) { fclose(f); return p; }
    }
    return NULL;
}

/* -lname */
static void RCC_loadlib(RCC_State *S, const char *name) {
    static const char *const pats[3][5] = {{"lib%s.so", "lib%s.a", NULL, NULL, NULL},
                                           {"lib%s.tbd", "lib%s.dylib", "lib%s.a", "../../System/Library/Frameworks/%s.framework/%s.tbd", NULL},
                                           {"lib%s.dll.a", "lib%s.a", "%s.lib", "%s.dll", NULL}};
    static const char *const insystem[] = {"c", "m", "dl", "pthread", "System"}; /* macOS: parts of libSystem, which is always used */
    const char *p = NULL;
    int i;
    for (i = S->staticlink && S->os == RCC_LINUX; !p && i < 5 && pats[S->os][i]; i++) p = RCC_findlib(S, RCC_fmt(S, pats[S->os][i], name, name));
    for (i = 0; !p && S->os == RCC_MACOS && i < 5; i++) if (!strcmp(name, insystem[i])) return;
    if (!p) RCC_error(S, 0, "cannot find library '%s'", name);
    RCC_loadfile(S, p);
}

/* An archive member or a whole object file. */
static void RCC_loadobj(RCC_State *S, const char *path, char *d, size_t n) {
    if (S->os == RCC_WINDOWS) RCC_loadcoff(S, path, d, n);
    else if (S->os == RCC_MACOS) RCC_loadmacho(S, path, d, n);
    else RCC_loadelf(S, path, d, n);
}

/* Loads any kind of input except C source. */
static void RCC_loadfile(RCC_State *S, const char *path) {
    size_t n;
    char *d = RCC_keepfile(S, path, &n);
    if (!d) RCC_error(S, 0, "cannot read '%s'", path);
    if (S->os == RCC_MACOS) d = RCC_machslice(d, &n);
    if (n >= 8 && !memcmp(d, "!<arch>\n", 8)) {
        if (S->ndll && S->os == RCC_LINUX) RCC_bindso(S, 0); /* earlier shared libraries take precedence */
        RCC_loadar(S, path, d, n);
    } else if (n > 18 && !memcmp(d, "\177ELF", 4) && RCC_rd(d + 16, 2) == 3) RCC_loadso(S, path, d, n);
    else if (n > 64 && S->os == RCC_WINDOWS && d[0] == 'M' && d[1] == 'Z') RCC_loaddll(S, path, d);
    else if (n > 64 && S->os == RCC_MACOS && (!memcmp(d, "---", 3) || RCC_rd(d + 12, 4) == 6)) RCC_loaddylib(S, path, d);
    else if (n > 5 && ((d[0] == '/' && d[1] == '*') || !memcmp(d, "INPUT", 5) || !memcmp(d, "GROUP", 5))) RCC_loadscript(S, path, d);
    else RCC_loadobj(S, path, d, n);
}

/* Loads a library directory's file if it is there. */
static int RCC_loadopt(RCC_State *S, const char *name) {
    const char *p = RCC_findlib(S, name);
    if (p) RCC_loadfile(S, p);
    return p != NULL;
}

static void RCC_loadreq(RCC_State *S, const char *name) {
    if (!RCC_loadopt(S, name)) RCC_error(S, 0, "cannot find '%s'; set RCC_LIBRARY_PATH or use -L", name);
}
