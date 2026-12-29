/* Exceptions: what the unwinder needs to know about each function. The code
   itself (landing pads, handlers) is made in gen.c and stmt.c. */

/* The handlers around a landing pad, inner ones first, as numbers from
   RCC_xehtype; a 0 at the end stands for clean-ups that run in any case. */
typedef struct { int blk, n, *act; } RCC_Pad;
struct RCC_Eh { RCC_Pad *pad; int npad, exc, sel; uint8_t nothrow; };

/* Notes what the tables of d will need, while its front end data still exists. */
static void RCC_xsaveeh(RCC_State *S, RCC_Decl *d) {
    RCC_Fn *f = &S->x->fn;
    struct RCC_Eh *e;
    int i, j;
    if (!f->nlps && !f->nothrow) return;
    d->eh = e = RCC_alloc(S, &S->perm, sizeof *e);
    e->nothrow = f->nothrow;
    e->pad = RCC_alloc(S, &S->perm, (size_t)(f->nlps + 1) * sizeof *e->pad);
    for (i = 0; i < f->nlps; i++) {
        RCC_Clean *c = f->lps[i];
        int act[64], n = 0, all = 0;
        RCC_Pad *p;
        if (!c->lp) continue;
        for (; c && !all; c = c->up) {
            if (c->kind == RCC_CL_TERM) { act[n++] = RCC_xehtype(S, NULL); all = 1; }
            for (j = 0; c->kind == RCC_CL_TRY && j < c->tr->n && n < 63 && !all; j++) { act[n++] = RCC_xehtype(S, c->tr->ty[j]); all = !c->tr->ty[j]; }
        }
        if (!all) act[n++] = f->nothrow ? RCC_xehtype(S, NULL) : 0;
        for (p = e->pad; p < e->pad + e->npad && p->blk != f->lps[i]->lp; p++) {}
        if (p < e->pad + e->npad) continue; /* two clean-ups can share a pad */
        e->npad++;
        p->blk = f->lps[i]->lp;
        p->n = n;
        p->act = RCC_alloc(S, &S->perm, (size_t)n * sizeof *p->act);
        memcpy(p->act, act, (size_t)n * sizeof *act);
    }
    e->exc = f->excslot;
    e->sel = f->selslot;
}

/* Called for each instruction that has been emitted, at is where it starts:
   notes which calls lead to which landing pad. */
static void RCC_xemitted(RCC_State *S, int op, int pad, int at) {
    struct RCC_XState *x = S->x;
    if (!x) return;
    if (op == RCC_CALL) { x->callat = at - S->fnstart; x->callend = RCC_here(S) - S->fnstart; x->ncall++; return; }
    if (op != RCC_INVOKE) return;
    if (x->nsite && x->site[x->nsite - 1].blk == pad && x->site[x->nsite - 1].call == x->ncall - 1) { x->nsite--; x->callat = x->site[x->nsite].from; }
    RCC_GROW(S, x->site, x->nsite, x->csite);
    x->site[x->nsite].blk = pad;
    x->site[x->nsite].from = x->callat;
    x->site[x->nsite].to = x->callend;
    x->site[x->nsite++].call = x->ncall;
}

/* The table that the personality routine reads. Returns where it is. */
static size_t RCC_xlsda(RCC_State *S, const struct RCC_Eh *e, RCC_Func *f, int sec, int size) {
    struct RCC_XState *x = S->x;
    RCC_Buf cs = {0}, act = {0};
    RCC_Sec *s;
    int i, j, k, at = 0, *first = RCC_alloc(S, &S->tmp, (size_t)(e->npad + 1) * sizeof *first);
    size_t start;
#define RCC_SITE(from, to, pad, action) { RCC_uleb(S, &cs, (uint64_t)(from)); RCC_uleb(S, &cs, (uint64_t)((to) - (from))); RCC_uleb(S, &cs, (uint64_t)(pad)); RCC_uleb(S, &cs, (uint64_t)(action)); }
    for (i = 0; i <= x->nsite; i++) {
        int from = i < x->nsite ? x->site[i].from : size;
        const RCC_Pad *p = e->pad;
        /* a call that is in no range ends the program: right if nothing may be thrown */
        if (at < from && !e->nothrow) RCC_SITE(at, from, 0, 0)
        if (i == x->nsite) break;
        at = x->site[i].to;
        if (!x->site[i].blk) continue;
        for (k = 0; k < e->npad && p->blk != x->site[i].blk; k++) p++;
        if (k == e->npad) RCC_error(S, f->decl->loc, "internal error: no landing pad");
        if (!first[k] && p->n == 1 && !p->act[0]) first[k] = 1; /* only clean-ups */
        else if (!first[k]) {
            first[k] = (int)act.n + 2;
            for (j = 0; j < p->n; j++) {
                int t = p->act[j];
                if (t && !x->ety[t - 1].used) { x->ety[t - 1].used = 1; RCC_need(S, x->ety[t - 1].ti); }
                if (t > 63) RCC_putint(S, &act, 0x80 | (uint64_t)(t & 127), 1); /* signed */
                RCC_putint(S, &act, (uint64_t)(t > 63 ? t >> 7 : t), 1);
                RCC_putint(S, &act, j + 1 < p->n, 1);
            }
        }
        RCC_SITE(x->site[i].from, at, f->blk[p->blk].label - S->fnstart, first[k] - 1);
    }
#undef RCC_SITE
    s = &S->sec[sec];
    start = s->d.n;
    RCC_putint(S, &s->d, 0xff, 1); /* landing pads are relative to the function */
    if (act.n) { /* one table of types serves all functions; its place is not known yet */
        RCC_putint(S, &s->d, S->os == RCC_MACOS ? 0x9b : 0, 1); /* types are addresses */
        RCC_GROW(S, x->ttfix, x->nttfix, x->cttfix);
        x->ttfix[x->nttfix++] = s->d.n;
        RCC_put(S, &s->d, "\x80\x80\x80\x80", 5);
    } else RCC_putint(S, &s->d, 0xff, 1);
    RCC_putint(S, &s->d, 1, 1);
    RCC_uleb(S, &s->d, cs.n);
    RCC_put(S, &s->d, cs.p, cs.n);
    RCC_put(S, &s->d, act.p, act.n);
    free(cs.p); free(act.p);
    return start;
}

/* The types that the handlers of this file catch, last one first. macOS wants
   constant data here, so there each entry is the distance to a pointer. */
static void RCC_xtypetable(RCC_State *S) {
    struct RCC_XState *x = S->x;
    int i, j, mac = S->os == RCC_MACOS;
    if (x->nttfix) {
        RCC_Buf *b = &S->sec[x->lsdasec].d;
        RCC_padto(S, b, RCC_ALIGN(b->n, (size_t)8));
        for (i = x->nety; i--; ) {
            RCC_putint(S, b, 0, mac ? 4 : 8);
            if (x->ety[i].used && x->ety[i].ti) RCC_addrel(S, x->lsdasec, b->n - (mac ? 4 : 8), mac ? RCC_R_GOTPC : RCC_R_ABS64, RCC_link(S, x->ety[i].ti), 0);
        }
        b = &S->sec[x->lsdasec].d;
        for (i = 0; i < x->nttfix; i++) {
            size_t at = x->ttfix[i], n = b->n - at - 5;
            for (j = 0; j < 5; j++, n >>= 7) b->p[at + (size_t)j] = (char)((n & 127) | (j < 4 ? 128 : 0));
        }
    }
    x->nttfix = x->nety = 0;
}

/* The section with the frames. */
static int RCC_xehsec(RCC_State *S) { return RCC_findsec(S, S->os == RCC_MACOS ? "__TEXT,__eh_frame" : ".eh_frame", 0, 8); }

/* The unwind information shared by functions: how to find the caller's frame
   from the frame pointer. It holds at every call, which is all that exceptions
   need. pers: the personality routine, for macOS. Returns where it is. */
static int RCC_xcie(RCC_State *S, int sec, int pers) {
    RCC_Buf *b;
    int slot = pers, arm = S->arch == RCC_ARM64, mac = S->os == RCC_MACOS;
    size_t at;
    static const uint8_t x64[] = {0x0c, 6, 16, 0x86, 2, 0x90, 1}, a64[] = {0x0c, 29, 16, 0x9d, 2, 0x9e, 1};
    if (!mac) { /* by way of a pointer that the dynamic linker sets */
        slot = (int)RCC_secspace(S, RCC_DATA, 8, 8);
        RCC_addrel(S, RCC_DATA, (uint64_t)slot, RCC_R_ABS64, pers, 0);
        slot = RCC_newsym(S, "", RCC_DATA, (uint64_t)slot, 0, RCC_LOCAL, 0);
    }
    b = &S->sec[sec].d;
    at = b->n;
    RCC_putint(S, b, 28, 4);
    RCC_putint(S, b, 0, 4);
    RCC_putint(S, b, 1, 1);
    RCC_put(S, b, "zPLR", 5);
    RCC_putint(S, b, 1, 1);    /* code and data alignment factors */
    RCC_putint(S, b, 0x78, 1); /* -8 */
    RCC_putint(S, b, arm ? 30 : 16, 1);
    RCC_putint(S, b, 7, 1);
    RCC_putint(S, b, 0x9b, 1); /* indirect, relative, 4 bytes */
    RCC_addrel(S, sec, b->n, mac ? RCC_R_GOTPC : RCC_R_PC32, slot, 0);
    RCC_putint(S, b, 0, 4);
    RCC_putint(S, b, mac ? 0x1010 : 0x1b1b, 2); /* distances of 8 or 4 bytes */
    RCC_put(S, b, arm ? a64 : x64, 7);
    return (int)at;
}

/* A distance from here to sym + add. */
static void RCC_xdist(RCC_State *S, int sec, int sym, int64_t add) {
    int mac = S->os == RCC_MACOS;
    if (sym) RCC_addrel(S, sec, S->sec[sec].d.n, mac ? RCC_R_PC64 : RCC_R_PC32, sym, add);
    RCC_putint(S, &S->sec[sec].d, 0, mac ? 8 : 4);
}

/* Starts the entry of the function at sym + add; lsda + ladd is its table. */
static size_t RCC_xfde(RCC_State *S, int sec, int cie, int sym, int64_t add, int size, int lsda, int64_t ladd) {
    RCC_Buf *b = &S->sec[sec].d;
    size_t at = b->n;
    int w = S->os == RCC_MACOS ? 8 : 4;
    RCC_putint(S, b, 0, 4);
    RCC_putint(S, b, at + 4 - (size_t)cie, 4);
    RCC_xdist(S, sec, sym, add);
    RCC_putint(S, b, (uint64_t)size, w);
    RCC_putint(S, b, (uint64_t)w, 1);
    RCC_xdist(S, sec, lsda, ladd);
    return at;
}

static void RCC_xfdeend(RCC_State *S, int sec, size_t at) {
    RCC_Buf *b = &S->sec[sec].d;
    RCC_padto(S, b, at + RCC_ALIGN(b->n - at, S->os == RCC_MACOS ? (size_t)8 : (size_t)4));
    RCC_wr(b->p + at, b->n - at - 4, 4);
}

static void RCC_xframes(RCC_State *S) {
    struct RCC_XState *x = S->x;
    int mac = S->os == RCC_MACOS;
    x->ehsec = RCC_xehsec(S);
    x->lsdasec = RCC_findsec(S, mac ? "__TEXT,__gcc_except_tab" : ".gcc_except_table", mac ? 0 : RCC_S_WRITE, 8);
    x->textsym = RCC_newsym(S, "", RCC_TEXT, 0, 0, RCC_LOCAL, 0);
    x->cie = RCC_xcie(S, x->ehsec, RCC_global(S, mac ? "___gxx_personality_v0" : "__gxx_personality_v0"));
}

static void RCC_xemiteh(RCC_State *S, const struct RCC_Eh *e, RCC_Func *f) {
    static const uint8_t dw[] = {0, 2, 1, 3, 7, 6, 4, 5};
    struct RCC_XState *x = S->x;
    size_t at, lsda = 0;
    int r, mac = S->os == RCC_MACOS, size = (int)S->sec[RCC_TEXT].d.n - S->fnstart, calls = x->ncall;
    RCC_Buf *b;
    x->ncall = 0;
    if (x->noeh || !calls) { x->nsite = 0; return; } /* nothing can be thrown through it */
    if (S->os == RCC_WINDOWS) {
        RCC_putint(S, &S->sec[RCC_TEXT].d, 0x90, 1); /* Windows finds a call by its return address: that must not be the next function */
        S->lsym[RCC_link(S, f->decl)].size++;
        RCC_xwinframe(S, e, f, size + 1);
        x->nsite = 0;
        return;
    }
    if (!x->ehsec) RCC_xframes(S);
    if (e) lsda = RCC_xlsda(S, e, f, x->lsdasec, size) + 1;
    x->nsite = 0;
    if (lsda && (mac || !x->lsdasym)) x->lsdasym = RCC_newsym(S, "", x->lsdasec, mac ? lsda - 1 : 0, 0, RCC_LOCAL, 0); /* Apple's linker wants a symbol at each table and function */
    at = mac ? RCC_xfde(S, x->ehsec, x->cie, RCC_link(S, f->decl), 0, size, lsda ? x->lsdasym : 0, 0)
             : RCC_xfde(S, x->ehsec, x->cie, x->textsym, S->fnstart, size, lsda ? x->lsdasym : 0, (int64_t)lsda - 1);
    b = &S->sec[x->ehsec].d;
    for (r = 0; r < 64; r++)
        if (S->usedcallee >> r & 1) {
            int reg = r >= 32 ? r - 32 + (S->arch == RCC_X64 ? 17 : 64) : S->arch == RCC_X64 && r < 8 ? dw[r] : r;
            if (reg > 63) { RCC_putint(S, b, 5, 1); RCC_putint(S, b, (uint64_t)reg, 1); }
            else RCC_putint(S, b, 0x80 | (uint64_t)reg, 1);
            RCC_uleb(S, b, (uint64_t)(16 - S->calleeoff[r]) / 8);
        }
    RCC_xfdeend(S, x->ehsec, at);
}

/* The libraries that C++ programs need besides those of C. */
static void RCC_xlibs(RCC_State *S) {
    const char *name = S->cxxlib ? S->cxxlib + 3 : S->os == RCC_MACOS ? "c++" : "stdc++";
    static const char *const win[] = {"libgcc_eh.a", "libmcfgthread.a", "libmcfgthread.dll.a", "libpthread.a", "libntdll.a"}; /* whichever threads GCC was built with */
    int i;
    if (S->os == RCC_WINDOWS) { /* no DLL that would have to come with the program */
        if (!RCC_loadopt(S, RCC_fmt(S, "lib%s.a", name))) RCC_loadlib(S, name);
        for (i = 0; i < 5; i++) if (RCC_loadopt(S, win[i]) && i == 1) i++; /* one of the two mcfgthreads */
        return;
    }
    if (S->os == RCC_MACOS) { RCC_loadlib(S, name); return; }
    /* libstdc++.so may be in a directory of gcc's, but the real library is with the others */
    if (S->staticlink || !(RCC_loadopt(S, RCC_fmt(S, "lib%s.so", name)) || RCC_loadopt(S, RCC_fmt(S, "lib%s.so.%d", name, S->cxxlib ? 1 : 6)))) RCC_loadlib(S, name);
    RCC_loadlib(S, "m");
    if (RCC_loadopt(S, "libgcc_s.so.1") && S->ndll) S->dlls[S->ndll - 1].used = 1; /* listed even if only libstdc++ uses it: arm64 programs can't unwind otherwise */
}

/* ---- Windows ---- */

/* Destructors of static and thread-local objects. MinGW has these functions as
   well, but they count on more of its own startup code. */
static void RCC_xwinboot(RCC_State *S) {
    static const char src[] =
        "typedef struct D { struct D *next; void (*f)(void *); void *p; } D;\n"
        "void *__dso_handle; static struct { _Alignas(16) void *p[2]; } list;\n"
        "void *malloc(unsigned long long); void free(void *); int atexit(void (*)(void));\n"
        "D *InterlockedPushEntrySList(void *, D *), *InterlockedPopEntrySList(void *);\n"
        "unsigned long FlsAlloc(void (*)(void *)); int FlsSetValue(unsigned long, void *);\n"
        "static D *make(void (*f)(void *), void *p) { D *d = malloc(sizeof *d); if (d) { d->f = f; d->p = p; } return d; }\n"
        "static void pop(void) { D *d = InterlockedPopEntrySList(&list); if (d) { d->f(d->p); free(d); } }\n"
        "#if defined DLL || defined MEM\nstatic void all(void) { D *d; while ((d = InterlockedPopEntrySList(&list)) != 0) { d->f(d->p); free(d); } }\n#endif\n"
        "__attribute__((weak)) int __cxa_atexit(void (*f)(void *), void *p, void *dso) {\n"
        "    D *d = make(f, p); if (!d) return -1;\n"
        "    d = InterlockedPushEntrySList(&list, d);\n"
        "#ifdef MEM\n    return 0;\n#elif defined DLL\n    return d ? 0 : atexit(all);\n#else\n    return atexit(pop);\n#endif\n}\n"
        "#ifdef MEM\nvoid __cxa_finalize(void *p) { all(); }\nint atexit(void (*f)(void)) { return __cxa_atexit((void (*)(void *))f, 0, 0); }\n#else\n"
        "static _Thread_local D *mine; static unsigned long key;\n"
        "void RCC_threadend(void) { D *d; while ((d = mine) != 0) { mine = d->next; d->f(d->p); free(d); } }\n"
        "static void ended(void *p) { RCC_threadend(); }\n"
        "__attribute__((weak)) int __cxa_thread_atexit(void (*f)(void *), void *p, void *dso) {\n"
        "    D *d = make(f, p); if (!d) return -1;\n"
        "    if (!key) key = FlsAlloc(ended) + 1;\n"
        "    FlsSetValue(key - 1, d); d->next = mine; mine = d; return 0;\n}\n#endif\n";
    RCC_dosource(S, "<startup>", src);
}

/* Running from memory: the library itself, as a shared one, if something needs it. */
static void RCC_xrunlibs(RCC_State *S) {
    static const char *const more[] = {"libgcc_s_seh-1.dll", "libmcfgthread-2.dll", "libwinpthread-1.dll"};
    RCC_Buf defs = S->defs;
    int i;
    for (i = 1; i < S->nlsym && (S->lsym[i].sec != RCC_SEC_UNDEF || (strncmp(S->lsym[i].name + (S->os == RCC_MACOS), "_Z", 2) && strncmp(S->lsym[i].name + (S->os == RCC_MACOS), "__cxa_", 6) && strncmp(S->lsym[i].name + (S->os == RCC_MACOS), "__gxx_", 6))); i++) {}
    if (i == S->nlsym) return; /* only C */
    if (S->os != RCC_WINDOWS) {
        if (RCC_missing(S, S->os == RCC_MACOS ? "_atexit" : "atexit")) /* in one list with the destructors of static objects */
            RCC_dosource(S, "<atexit>", "int __cxa_atexit(void (*)(void *), void *, void *); extern char __dso_handle; int atexit(void (*f)(void)) { return __cxa_atexit((void (*)(void *))f, 0, &__dso_handle); }\n");
        RCC_xlibs(S);
        RCC_special(S, "__dso_handle", RCC_DATA, 0);
        return;
    }
    memset(&S->defs, 0, sizeof S->defs);
    RCC_puts(S, &S->defs, "#define MEM 1\n");
    RCC_xwinboot(S);
    free(S->defs.p);
    S->defs = defs;
    RCC_addlib(S, S->cxxlib ? "libc++.dll" : "libstdc++-6.dll");
    for (i = 0; i < 3; i++) if (RCC_dlopen(more[i])) RCC_addlib(S, more[i]);
}

/* Describes the frame of the last function for Windows, in .xdata; e is then
   followed by the table for the personality routine. No instruction in the
   prologue can throw, so all of it counts as done after its first four bytes. */
static void RCC_xwinframe(RCC_State *S, const struct RCC_Eh *e, RCC_Func *f, int size) {
    struct RCC_XState *x = S->x;
    RCC_Buf code = {0}, *b;
    int r, i, frame = RCC_ALIGN(S->frame + (int)f->outsize, 16), fp = f->hasalloca, base = fp ? 240 : frame, flags = e ? 3 : 0;
    size_t at;
#define RCC_CODE(op, info) RCC_putint(S, &code, 4 | (uint64_t)(op) << 8 | (uint64_t)(info) << 12, 2)
    if (!x->ehsec) {
        x->ehsec = RCC_findsec(S, ".pdata", 0, 4);
        x->lsdasec = RCC_findsec(S, ".xdata", 0, 8);
        x->textsym = RCC_newsym(S, "", RCC_TEXT, 0, 0, RCC_LOCAL, 0);
        x->lsdasym = RCC_newsym(S, "", x->lsdasec, 0, 0, RCC_LOCAL, 0);
    }
    for (r = 0; r < 64; r++)
        if (S->usedcallee >> r & 1) {
            int off = base + S->calleeoff[r], wide = r < 32 ? 8 : 16;
            if (off < 0) RCC_error(S, f->decl->loc, "cannot describe the stack frame for exceptions"); /* only with alloca */
            RCC_CODE((r < 32 ? 4 : 8) + (off / wide > 0xffff), r & 15);
            RCC_putint(S, &code, (uint64_t)(off / wide > 0xffff ? off : off / wide), off / wide > 0xffff ? 4 : 2);
        }
    if (fp) RCC_CODE(3, 0); /* everything is relative to rbp - 240 */
    i = fp ? 240 : frame;
    if (i) {
        RCC_CODE(1, i / 8 > 0xffff);
        RCC_putint(S, &code, (uint64_t)(i / 8 > 0xffff ? i : i / 8), i / 8 > 0xffff ? 4 : 2);
    }
    RCC_CODE(0, 5); /* push rbp */
#undef RCC_CODE
    b = &S->sec[x->lsdasec].d;
    RCC_padto(S, b, RCC_ALIGN(b->n, (size_t)4));
    at = b->n;
    RCC_putint(S, b, 1 | (uint64_t)flags << 3, 1);
    RCC_putint(S, b, 4, 1);
    RCC_putint(S, b, code.n / 2, 1);
    RCC_putint(S, b, fp ? 0xf5 : 0, 1);
    if (code.n & 2) RCC_putint(S, &code, 0, 2);
    RCC_put(S, b, code.p, code.n);
    free(code.p);
    if (e) {
        RCC_addrel(S, x->lsdasec, b->n, RCC_R_IMGREL, RCC_global(S, "__gxx_personality_seh0"), 0);
        S->lsym[RCC_global(S, "__gxx_personality_seh0")].type = RCC_ST_FUNC;
        RCC_putint(S, &S->sec[x->lsdasec].d, 0, 4);
        RCC_xlsda(S, e, f, x->lsdasec, size);
    }
    b = &S->sec[x->ehsec].d;
    RCC_addrel(S, x->ehsec, b->n, RCC_R_IMGREL, x->textsym, S->fnstart);
    RCC_addrel(S, x->ehsec, b->n + 4, RCC_R_IMGREL, x->textsym, S->fnstart + size);
    RCC_addrel(S, x->ehsec, b->n + 8, RCC_R_IMGREL, x->lsdasym, (int64_t)at);
    RCC_put(S, &S->sec[x->ehsec].d, NULL, 12);
}

/* Sorts the functions of a program, and says in the header where the list is. */
static int RCC_xpcmp(const void *a, const void *b) { return *(const uint32_t *)a < *(const uint32_t *)b ? -1 : *(const uint32_t *)a > *(const uint32_t *)b; }
static void RCC_xpdata(RCC_State *S, char *h, uint64_t base) {
    int i;
    for (i = RCC_NSTDSEC; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        if (strcmp(s->name, ".pdata") || !s->d.n) continue;
        qsort(s->d.p, s->d.n / 12, 12, RCC_xpcmp);
        RCC_wr(h, s->addr - base, 4);
        RCC_wr(h + 4, s->d.n, 4);
    }
}

/* ---- macOS ---- */


/* Objects of clang for macOS describe most functions in a short form that only
   its linkers understand: turns those with an ordinary frame into the general
   one. h: the header of that section, p: the symbols, seg: the segment. */
static void RCC_xcompact(RCC_State *S, const char *d, const char *h, const char *p, const char *seg, const int *sym, const int *ssym) {
    static const uint8_t regs[] = {19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 0, 0, 0, 0, 0, 0, 72, 73, 74, 75, 76, 77, 78, 79};
    typedef struct { int sym[4]; int64_t add[4]; } Entry;
    const char *q = d + RCC_rd(h + 48, 4), *r = d + RCC_rd(h + 56, 4), *e = r + 8 * RCC_rd(h + 60, 4);
    int i, j, k, n = (int)(RCC_rd(h + 40, 8) / 32), sec = 0, cie = 0, pers = 0;
    Entry *v = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *v);
    for (; r < e; r += 8) { /* what the four pointers of each entry refer to */
        uint32_t at = (uint32_t)RCC_rd(r, 4), w = (uint32_t)RCC_rd(r + 4, 4), num = w & 0xffffff, s = num;
        uint64_t val = RCC_rd(q + at, 8);
        int slot = (int)(at >> 3 & 3);
        if (at / 32 >= (uint32_t)n) continue;
        v[at / 32].sym[slot] = w >> 27 & 1 ? sym[num] : ssym[num];
        if (w >> 27 & 1) {
            const char *y = p + 16 * num;
            if ((y[4] & 14) == 14) { s = (uint8_t)y[5]; val += RCC_rd(y + 8, 8); v[at / 32].sym[slot] = ssym[s]; } /* its place in this file */
            else s = 0;
        }
        v[at / 32].add[slot] = (int64_t)(s ? val - RCC_rd(seg + 72 + 80 * (s - 1) + 32, 8) : val);
    }
    for (i = 0; i < n; i++, q += 32) {
        uint32_t enc = (uint32_t)RCC_rd(q + 12, 4);
        size_t at;
        if ((enc >> 24 & 15) != 4 || !v[i].sym[0]) continue; /* without a frame, or described elsewhere */
        if (!sec || v[i].sym[2] != pers) {
            sec = RCC_xehsec(S);
            pers = v[i].sym[2];
            cie = RCC_xcie(S, sec, pers ? pers : RCC_global(S, "___gxx_personality_v0"));
        }
        at = RCC_xfde(S, sec, cie, v[i].sym[0], v[i].add[0], (int)RCC_rd(q + 8, 4), v[i].sym[3], v[i].add[3]);
        for (j = 0, k = 3; j < 12; j++)
            if (enc >> j & 1) {
                int a;
                for (a = 0; a < 2; a++, k++) {
                    if (regs[2 * j + a] > 63) RCC_putint(S, &S->sec[sec].d, 5, 1);
                    RCC_putint(S, &S->sec[sec].d, regs[2 * j + a] | (regs[2 * j + a] > 63 ? 0u : 0x80u), 1);
                    RCC_uleb(S, &S->sec[sec].d, (uint64_t)k);
                }
            }
        RCC_xfdeend(S, sec, at);
    }
}

/* Variables that a landing pad reads must be in memory: there is no place for
   the moves that would bring them together. */
static void RCC_xpinpads(RCC_State *S, RCC_Func *f) {
    int o, b, v, k, i, j, w = (S->nvar + 63) / 64, any = 0, changed, *p;
    uint64_t *in, *def, *out;
    for (o = 0; o < S->nord; o++) any |= f->blk[S->ord[o]].lpad;
    if (!any || S->nvar < 2) return;
    in = RCC_alloc(S, &S->tmp, (size_t)f->nblk * (size_t)w * 2 * sizeof *in);
    def = in + f->nblk * w;
    out = RCC_alloc(S, &S->tmp, (size_t)w * sizeof *out);
    for (o = 0; o < S->nord; o++) {
        b = S->ord[o];
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            const RCC_Ins *q = RCC_I(v);
            int block = q->op == RCC_MCOPY || q->op == RCC_MZERO;
            if (q->op != RCC_LOAD && q->op != RCC_STORE && !block) continue;
            for (j = q->op != RCC_MCOPY; j < 2; j++) { /* reads first */
                const RCC_Ins *a = RCC_I(j ? q->a : q->b);
                int64_t at = a->imm + (block ? 0 : q->imm), end = at + (block ? q->imm : RCC_mtsize(q->mt));
                if (a->op != RCC_SLOT) continue;
                for (k = f->slot[a->a].var; k > 0; k = S->var[k].next) {
                    const RCC_Var *x = &S->var[k];
                    uint64_t bit = (uint64_t)1 << (k & 63);
                    if (x->off >= end || x->off + x->size <= at) continue;
                    if (j && q->op != RCC_LOAD && at <= x->off && x->off + x->size <= end) def[b * w + k / 64] |= bit;
                    else if (!(def[b * w + k / 64] & bit)) in[b * w + k / 64] |= bit;
                }
            }
        }
    }
    do {
        changed = 0;
        for (o = S->nord - 1; o >= 0; o--) {
            b = S->ord[o];
            for (i = 0; i < w; i++) out[i] = 0;
            for (j = 0; (p = RCC_succ(f, b, j)) != NULL; j++) if (*p) for (i = 0; i < w; i++) out[i] |= in[*p * w + i];
            for (i = 0; i < w; i++)
                if (out[i] & ~def[b * w + i] & ~in[b * w + i]) { in[b * w + i] |= out[i] & ~def[b * w + i]; changed = 1; }
        }
    } while (changed);
    for (i = 0; i < w; i++) out[i] = 0;
    for (o = 0; o < S->nord; o++) if (f->blk[b = S->ord[o]].lpad) for (i = 0; i < w; i++) out[i] |= in[b * w + i];
    for (k = 1; k < f->nslot; k++)
        for (i = f->slot[k].var; i > 0; i = S->var[i].next) if (out[i / 64] >> (i & 63) & 1) S->var[i].pin = 1;
}

/* Running from memory: tells the unwinder about the functions, or forgets them. */
static void RCC_xregister(RCC_State *S, int on) {
    union { void *p; void (*f)(void *); unsigned char (*w)(void *, uint32_t, uint64_t); } u;
    int i;
    if (S->os == RCC_WINDOWS) {
        const RCC_Sym *y = RCC_intern(S, "__cxa_finalize");
        if (on < 0) return;
        if (!on && y->link && S->lsym[y->link - 1].sec > 0) { u.p = (char *)S->image + (S->lsym[y->link - 1].val + S->sec[S->lsym[y->link - 1].sec].foff); u.f(NULL); }
        for (i = RCC_NSTDSEC; i < S->nsec; i++) {
            const RCC_Sec *s = &S->sec[i];
            if (strcmp(s->name, ".pdata") || !s->d.n) continue;
            if (on) qsort(S->image + s->foff, s->d.n / 12, 12, RCC_xpcmp);
            u.p = RCC_hostsym(S, on ? "RtlAddFunctionTable" : "RtlDeleteFunctionTable");
            if (u.p) u.w(S->image + s->foff, (uint32_t)(s->d.n / 12), (uint64_t)(uintptr_t)S->image);
        }
        return;
    }
    if (!on && (u.p = RCC_hostsym(S, "__cxa_finalize")) != NULL) u.f(S->image + S->sec[RCC_DATA].foff); /* destroys static objects */
    for (i = RCC_NSTDSEC; i < S->nsec; i++)
        if (!strcmp(S->sec[i].name, S->os == RCC_MACOS ? "__TEXT,__eh_frame" : ".eh_frame")) {
            char *p = S->image + S->sec[i].foff;
            if (on < 0) { RCC_putint(S, &S->sec[i].d, 0, 4); return; } /* marks the end */
            u.p = RCC_hostsym(S, on ? "__register_frame" : "__deregister_frame");
            if (!u.p) return;
            if (S->os != RCC_MACOS) u.f(p);
            else for (; RCC_rd(p, 4); p += 4 + RCC_rd(p, 4)) if (RCC_rd(p + 4, 4)) u.f(p); /* one function at a time */
            return;
        }
}
