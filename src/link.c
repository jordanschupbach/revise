/* The link model: sections, symbols and relocations, and the parts of linking
   that do not depend on the object format. */

static int RCC_newsec(RCC_State *S, const char *name, int flags, int align) {
    RCC_Sec *s;
    RCC_GROW(S, S->sec, S->nsec, S->csec);
    s = &S->sec[S->nsec];
    memset(s, 0, sizeof *s);
    s->name = name;
    s->flags = flags;
    s->align = align;
    return S->nsec++;
}

static int RCC_newsym(RCC_State *S, const char *name, int sec, uint64_t val, uint64_t size, int bind, int type) {
    RCC_LSym *y;
    RCC_GROW(S, S->lsym, S->nlsym, S->clsym);
    y = &S->lsym[S->nlsym];
    memset(y, 0, sizeof *y);
    y->name = name;
    y->sec = sec;
    y->val = val;
    y->size = size;
    y->bind = (uint8_t)bind;
    y->type = (uint8_t)type;
    return S->nlsym++;
}

/* The one symbol with this name that is visible to other files. */
static int RCC_global(RCC_State *S, const char *name) {
    RCC_Sym *y = RCC_intern(S, name);
    if (!y->link) y->link = RCC_newsym(S, y->name, RCC_SEC_UNDEF, 0, 0, RCC_GLOBAL, 0) + 1;
    return y->link - 1;
}

static void RCC_addrel(RCC_State *S, int sec, uint64_t off, int type, int sym, int64_t add) {
    RCC_Sec *s = &S->sec[sec];
    RCC_Rel *r;
    RCC_GROW(S, s->rel, s->nrel, s->crel);
    r = &s->rel[s->nrel++];
    r->off = (uint32_t)off;
    r->type = (uint8_t)type;
    r->sh = 0;
    r->sym = sym;
    r->add = add;
    S->lsym[sym].refd = 1;
}

/* Creates the sections every output has, at their fixed indexes. */
static void RCC_link_init(RCC_State *S) {
    static const struct { const char *name; int flags; } std[] = {
        {"", 0}, {".text", RCC_S_EXEC}, {".rodata", 0}, {".data", RCC_S_WRITE}, {".bss", RCC_S_WRITE | RCC_S_BSS},
        {".tdata", RCC_S_WRITE | RCC_S_TLS}, {".tbss", RCC_S_WRITE | RCC_S_TLS | RCC_S_BSS},
        {".init_array", RCC_S_WRITE | RCC_S_INIT}, {".fini_array", RCC_S_WRITE | RCC_S_FINI}};
    int i;
    for (i = 0; i < RCC_NSTDSEC; i++) RCC_newsec(S, std[i].name, std[i].flags, i >= RCC_INITARR ? 8 : i == RCC_TEXT ? 16 : 1);
    RCC_newsym(S, "", 0, 0, 0, RCC_LOCAL, 0);
}

static void RCC_writefile(RCC_State *S, const char *path, const RCC_Buf *b, int exec) {
    FILE *f;
    if (strncmp(path, "/dev/", 5)) remove(path); /* never write into a program that is running */
    f = fopen(path, "wb");
    if (!f || fwrite(b->p, 1, b->n, f) != b->n || fclose(f)) RCC_error(S, 0, "cannot write '%s'", path);
    if (exec) RCC_chmodx(path);
}

/* Finds the section that an input section of this name belongs to, so that
   ".text.foo" joins ".text". */
static int RCC_findsec(RCC_State *S, const char *name, int flags, int align) {
    int i;
    size_t n;
    for (i = 1; i < S->nsec; i++) {
        n = strlen(S->sec[i].name);
        if (!strncmp(name, S->sec[i].name, n) && (!name[n] || (i < RCC_NSTDSEC && (name[n] == '.' || name[n] == '$'))) &&
            (S->sec[i].flags & (RCC_S_BSS | RCC_S_EXEC)) == (flags & (RCC_S_BSS | RCC_S_EXEC))) break;
    }
    if (i == S->nsec) i = RCC_newsec(S, name, flags, 1);
    if (align > S->sec[i].align) S->sec[i].align = align;
    return i;
}

/* Reserves aligned space in a section and returns its offset. */
static uint64_t RCC_secspace(RCC_State *S, int sec, uint64_t size, int align) {
    RCC_Sec *s = &S->sec[sec];
    uint64_t at = RCC_ALIGN(s->d.n, (size_t)align);
    if (align > s->align) s->align = align;
    if (s->flags & RCC_S_BSS) s->d.n = at + size;
    else RCC_padto(S, &s->d, at + size);
    return at;
}

/* Gives symbol sym (an index from RCC_global) a definition, following the
   usual rules for weak, common and repeated definitions. */
static void RCC_define_lsym(RCC_State *S, int sym, int sec, uint64_t val, uint64_t size, int bind, int type, const char *file) {
    RCC_LSym *y = &S->lsym[sym];
    int have = y->sec != RCC_SEC_UNDEF && y->sec != RCC_SEC_DYN;
    if (have && y->sec == RCC_SEC_COMMON) have = 0;
    if (have && (bind == RCC_WEAK || y->bind == RCC_WEAK)) {
        if (bind == RCC_WEAK) return;
        have = 0;
    }
    if (have) RCC_error(S, 0, "%s: '%s' is already defined", file, y->name);
    y->sec = sec;
    y->val = val;
    y->size = size;
    y->bind = (uint8_t)bind;
    y->type = (uint8_t)type;
}

/* In a shared library, the program may replace a visible symbol. Calls within
   the library still go straight to its own functions. */
static int RCC_canreplace(RCC_State *S, const RCC_LSym *y) { return S->os == RCC_LINUX && S->shared && y->bind != RCC_LOCAL && !y->hidden && y->sec > 0; }

static int RCC_isdyn(const RCC_LSym *y) { return y->sec == RCC_SEC_DYN; }

/* Outside this image, so possibly out of reach of a direct reference. */
static int RCC_isfar(RCC_State *S, const RCC_LSym *y) { return y->sec == RCC_SEC_DYN || (S->inmem && y->sec == RCC_SEC_ABS); }

/* A shared library this output will need, by the name the loader knows. */
static int RCC_addlib(RCC_State *S, const char *name) {
    int i;
    for (i = 0; i < S->ndll; i++) if (!strcmp(S->dlls[i].name, name)) return i;
    RCC_GROW(S, S->dlls, S->ndll, S->cdll);
    memset(&S->dlls[S->ndll], 0, sizeof *S->dlls);
    S->dlls[S->ndll].name = S->dlls[S->ndll].path = name;
    return S->ndll++;
}

typedef struct { const char *name; int sym; } RCC_Export;
static int RCC_expcmp(const void *a, const void *b) { return strcmp(((const RCC_Export *)a)->name, ((const RCC_Export *)b)->name); }

/* ---- global offset table and call stubs ---- */

static void RCC_dynrel(RCC_State *S, int kind, int sec, uint64_t off, int sym, int64_t add) {
    RCC_DynRel *d;
    RCC_GROW(S, S->dr, S->ndr, S->cdr);
    d = &S->dr[S->ndr++];
    d->kind = kind;
    d->sec = sec;
    d->off = off;
    d->sym = sym;
    d->add = add;
}

static void RCC_needgot(RCC_State *S, int sym) {
    RCC_LSym *y = &S->lsym[sym];
    if (y->got) return;
    y->got = (int)(RCC_secspace(S, S->gotsec, 8, 8) / 8) + 1;
    if (RCC_isdyn(y) || RCC_canreplace(S, y)) RCC_dynrel(S, RCC_DR_GOT, S->gotsec, (uint64_t)(y->got - 1) * 8, sym, 0);
    else if (y->type == RCC_ST_IFUNC) RCC_dynrel(S, RCC_DR_IREL, S->gotsec, (uint64_t)(y->got - 1) * 8, sym, 0);
    else {
        if (S->pie && y->sec > 0) RCC_dynrel(S, RCC_DR_RELATIVE, S->gotsec, (uint64_t)(y->got - 1) * 8, sym, 0);
        RCC_addrel(S, S->gotsec, (uint64_t)(y->got - 1) * 8, RCC_R_ABS64, sym, 0);
    }
}

static void RCC_needplt(RCC_State *S, int sym) {
    if (S->lsym[sym].plt) return;
    RCC_needgot(S, sym);
    S->lsym[sym].plt = (int)(RCC_secspace(S, S->pltsec, 16, 16) / 16) + 1;
}

/* Finds what each relocation needs: a GOT slot, a call stub, a copy of a
   variable, or a relocation at load time. copies: the format has copy
   relocations. */
static void RCC_scanrels(RCC_State *S, int copies) {
    int i, j, n = S->nsec;
    if (!S->gotsec) {
        S->gotsec = RCC_newsec(S, ".got", RCC_S_WRITE, 8);
        S->pltsec = RCC_newsec(S, ".plt", RCC_S_EXEC, 16);
    }
    for (i = 1; i < n; i++) {
        if (S->sec[i].flags & RCC_S_NOALLOC) continue;
        for (j = 0; j < S->sec[i].nrel; j++) {
            RCC_Rel *r = &S->sec[i].rel[j];
            RCC_LSym *y = &S->lsym[r->sym];
            int dyn = RCC_isfar(S, y), ifn = y->type == RCC_ST_IFUNC, sym = r->sym;
            char *p;
            switch (r->type) {
            case RCC_R_GOTPCX:
                p = S->sec[i].d.p + r->off;
                if (!dyn && !ifn && y->sec > 0 && !RCC_canreplace(S, y) && r->off >= 3 && p[-2] == (char)0x8b) { /* mov from the GOT becomes lea */
                    p[-2] = (char)0x8d;
                    r->type = RCC_R_PC32;
                    break;
                }
                /* fall through */
            case RCC_R_GOTPC: case RCC_R_GOTPAGE21: case RCC_R_GOTLO12:
                RCC_needgot(S, sym);
                break;
            case RCC_R_TLVPAGE21: case RCC_R_TLVLO12:
                if (dyn) RCC_needgot(S, sym);
                break;
            case RCC_R_GOTTPOFF: case RCC_R_GOTTPPAGE21: case RCC_R_GOTTPLO12:
                if (!y->tpgot) {
                    y->tpgot = (int)(RCC_secspace(S, S->gotsec, 8, 8) / 8) + 1;
                    if (dyn || S->shared) RCC_dynrel(S, RCC_DR_TPOFF, S->gotsec, (uint64_t)(y->tpgot - 1) * 8, sym, 0);
                    else RCC_addrel(S, S->gotsec, (uint64_t)(y->tpgot - 1) * 8, RCC_R_TPOFF64, sym, 0);
                }
                break;
            case RCC_R_PLT32: case RCC_R_CALL26: case RCC_R_IMGREL:
                if (dyn || ifn) RCC_needplt(S, sym);
                break;
            case RCC_R_ABS64:
                if (dyn && S->os == RCC_WINDOWS) { /* the address of the call stub stands for the function */
                    RCC_needplt(S, sym);
                    RCC_dynrel(S, RCC_DR_RELATIVE, i, r->off, sym, r->add);
                    break;
                }
                if ((RCC_isdyn(y) || RCC_canreplace(S, y)) && S->sec[i].flags & RCC_S_WRITE) { RCC_dynrel(S, RCC_DR_SYM, i, r->off, sym, r->add); break; }
                if (S->pie && y->sec > 0) RCC_dynrel(S, RCC_DR_RELATIVE, i, r->off, sym, r->add);
                if (!RCC_isdyn(y) && !ifn) break;
                /* fall through */
            case RCC_R_PC32: case RCC_R_PC64: case RCC_R_ABS32: case RCC_R_ABS32S: case RCC_R_PAGE21: case RCC_R_LO12:
                if (ifn) { RCC_needplt(S, sym); break; }
                if (!dyn) break;
                if (y->type == RCC_ST_FUNC) { RCC_needplt(S, sym); break; }
                if (!copies) RCC_error(S, 0, S->os == RCC_WINDOWS ? "'%s' is in a DLL; declare it with __declspec(dllimport)" : "'%s' is in a shared library; compile the code that uses it with -fPIC", y->name);
                if (!y->copy) { /* reserve room for the library's variable in this program */
                    uint64_t at = RCC_secspace(S, RCC_BSS, y->size ? y->size : 8, y->size >= 16 ? 32 : 8);
                    y->copy = 1;
                    y->val = at;
                    RCC_dynrel(S, RCC_DR_COPY, RCC_BSS, at, sym, 0);
                    RCC_copyalias(S, sym, at);
                }
                break;
            }
        }
    }
}

/* ---- applying relocations ---- */

static uint64_t RCC_symaddr_final(RCC_State *S, const RCC_LSym *y) {
    if (y->plt && (RCC_isfar(S, y) || y->type == RCC_ST_IFUNC)) return S->sec[S->pltsec].addr + (uint64_t)(y->plt - 1) * 16;
    if (y->copy) return S->sec[RCC_BSS].addr + y->val;
    if (y->sec > 0) return S->sec[y->sec].addr + y->val;
    return y->sec == RCC_SEC_ABS ? y->val : 0;
}

static void RCC_or32(char *p, uint32_t v) { RCC_wr(p, RCC_rd(p, 4) | v, 4); }

/* An ADRP immediate for a distance between pages. */
static uint32_t RCC_adrimm(int64_t d) { return (uint32_t)((d >> 12 & 3) << 29 | (d >> 14 & 0x7ffff) << 5); }

/* Patches one place. base: preferred image base, for image-relative values. */
static void RCC_apply(RCC_State *S, const RCC_Sec *s, const RCC_Rel *r, uint64_t base) {
    RCC_LSym *y = &S->lsym[r->sym];
    char *p = s->d.p + r->off;
    uint64_t P = s->addr + r->off, A = (uint64_t)r->add, V = RCC_symaddr_final(S, y) + A;
    uint64_t got = S->gotsec ? S->sec[S->gotsec].addr : 0;
    int64_t d;
    switch (r->type) {
    case RCC_R_NONE: return;
    case RCC_R_ABS64: if (S->inmem && y->sec == RCC_SEC_ABS) V = y->val + A;
        if (!(RCC_isdyn(y) || RCC_canreplace(S, y)) || y->plt || y->copy) RCC_wr(p, V, 8);
        return;
    case RCC_R_ABS32: case RCC_R_ABS32S: RCC_wr(p, V, 4); if (V >> 32 && (r->type == RCC_R_ABS32 || (int64_t)V != (int32_t)V)) break; return;
    case RCC_R_PC64: RCC_wr(p, V - P, 8); return;
    case RCC_R_GOTPC: case RCC_R_GOTPCX: V = got + (uint64_t)(y->got - 1) * 8 + A; goto pc32;
    case RCC_R_GOTTPOFF: V = got + (uint64_t)(y->tpgot - 1) * 8 + A; goto pc32;
    case RCC_R_PC32: case RCC_R_PLT32:
    pc32:
        d = (int64_t)(V - P);
        if (y->sec == RCC_SEC_UNDEF && !y->got && y->bind == RCC_WEAK) d = 0; /* a call that never happens */
        if (d != (int32_t)d) break;
        RCC_wr(p, (uint64_t)d, 4);
        return;
    case RCC_R_TPOFF64: RCC_wr(p, V - S->tlsend, 8); return;
    case RCC_R_TPOFF32: RCC_wr(p, V - S->tlsend, 4); return;
    case RCC_R_IMGREL: RCC_wr(p, V - base, 4); return;
    case RCC_R_SECREL: RCC_wr(p, V - S->tlsend, 4); return;
    case RCC_R_SECIDX: return;
    case RCC_R_CALL26:
        d = (int64_t)(V - P);
        if (y->sec == RCC_SEC_UNDEF && y->bind == RCC_WEAK) d = 4;
        if (d >= 1 << 27 || d < -(1 << 27)) break;
        RCC_or32(p, (uint32_t)(d >> 2) & 0x3ffffff);
        return;
    case RCC_R_GOTPAGE21: V = got + (uint64_t)(y->got - 1) * 8; goto page;
    case RCC_R_GOTTPPAGE21: V = got + (uint64_t)(y->tpgot - 1) * 8; goto page;
    case RCC_R_PAGE21:
    page:
        d = (int64_t)((V & ~(uint64_t)4095) - (P & ~(uint64_t)4095));
        if (d >= (int64_t)1 << 32 || d < -((int64_t)1 << 32)) break;
        RCC_or32(p, RCC_adrimm(d));
        return;
    case RCC_R_LO12: RCC_or32(p, (uint32_t)((V & 4095) >> r->sh) << 10); return;
    case RCC_R_GOTLO12: RCC_or32(p, (uint32_t)(((got + (uint64_t)(y->got - 1) * 8) & 4095) >> 3) << 10); return;
    case RCC_R_GOTTPLO12: RCC_or32(p, (uint32_t)(((got + (uint64_t)(y->tpgot - 1) * 8) & 4095) >> 3) << 10); return;
    case RCC_R_TLVPAGE21:
        if (y->got) V = got + (uint64_t)(y->got - 1) * 8;
        goto page;
    case RCC_R_TLVLO12:
        if (y->got) V = got + (uint64_t)(y->got - 1) * 8;
        else RCC_wr(p, (RCC_rd(p, 4) & 1023) | 0x91000000u, 4); /* our own descriptor: a load becomes an add */
        RCC_or32(p, (uint32_t)((V & 4095) >> (y->got ? 3 : 0)) << 10);
        return;
    case RCC_R_TPHI12: RCC_or32(p, (uint32_t)((V - S->tlsend) >> 12 & 4095) << 10); return;
    case RCC_R_TPLO12: RCC_or32(p, (uint32_t)((V - S->tlsend) & 4095) << 10); return;
    }
    RCC_error(S, 0, "relocation of '%s' is out of range", y->name);
}

/* Fills in the call stubs and applies every relocation, once all sections have
   addresses. */
static void RCC_applyrels(RCC_State *S, uint64_t base) {
    int i, j;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        uint64_t at, slot;
        char *p;
        if (!y->plt) continue;
        p = S->sec[S->pltsec].d.p + (y->plt - 1) * 16;
        at = S->sec[S->pltsec].addr + (uint64_t)(y->plt - 1) * 16;
        slot = S->sec[S->gotsec].addr + (uint64_t)(y->got - 1) * 8;
        if (S->arch == RCC_X64) { /* jmp [rip + slot] */
            p[0] = (char)0xff;
            p[1] = 0x25;
            RCC_wr(p + 2, slot - at - 6, 4);
        } else { /* adrp x16, slot; ldr x17, [x16, slot]; br x17 */
            RCC_wr(p, 0x90000010u | RCC_adrimm((int64_t)((slot & ~(uint64_t)4095) - (at & ~(uint64_t)4095))), 4);
            RCC_wr(p + 4, 0xf9400211u | (uint32_t)((slot & 4095) >> 3) << 10, 4);
            RCC_wr(p + 8, 0xd61f0220u, 4);
        }
    }
    for (i = 1; i < S->nsec; i++)
        for (j = 0; j < S->sec[i].nrel; j++) RCC_apply(S, &S->sec[i], &S->sec[i].rel[j], base);
}

/* Reports every symbol that is used but defined nowhere. */
static void RCC_checkundef(RCC_State *S) {
    int i, n = 0;
    char msg[600];
    size_t len = 0;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->sec != RCC_SEC_UNDEF || y->bind == RCC_WEAK || !y->refd) continue;
        if (n++ < 8 && len < 400) len += (size_t)snprintf(msg + len, sizeof msg - len, "%s'%.60s'", n > 1 ? ", " : "", y->name);
    }
    if (n) RCC_error(S, 0, "undefined symbol%s: %s%s", n > 1 ? "s" : "", msg, n > 8 ? ", ..." : "");
}

/* Turns tentative definitions from object files into zeroed storage. */
static void RCC_commons(RCC_State *S) {
    int i;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->sec != RCC_SEC_COMMON) continue;
        y->val = RCC_secspace(S, RCC_BSS, y->size, (int)y->val); /* val holds the alignment until now */
        y->sec = RCC_BSS;
    }
}

/* Defines a symbol for the linker itself, if something refers to it. */
static void RCC_special(RCC_State *S, const char *name, int sec, uint64_t val) {
    RCC_Sym *y = RCC_intern(S, name);
    RCC_LSym *l;
    if (!y->link) return;
    l = &S->lsym[y->link - 1];
    if (l->sec != RCC_SEC_UNDEF && l->sec != RCC_SEC_DYN) return;
    l->sec = sec;
    l->val = val;
    l->hidden = 1;
}

/* Symbols that mark the ends of arrays of pointers, and of user sections. */
static void RCC_boundaries(RCC_State *S) {
    int i, n = S->nsec;
    RCC_special(S, "__init_array_start", RCC_INITARR, 0);
    RCC_special(S, "__init_array_end", RCC_INITARR, S->sec[RCC_INITARR].d.n);
    RCC_special(S, "__fini_array_start", RCC_FINIARR, 0);
    RCC_special(S, "__fini_array_end", RCC_FINIARR, S->sec[RCC_FINIARR].d.n);
    RCC_special(S, "__preinit_array_start", RCC_INITARR, 0);
    RCC_special(S, "__preinit_array_end", RCC_INITARR, 0);
    for (i = RCC_NSTDSEC; i < n; i++) {
        const char *c = S->sec[i].name;
        while (S->cls[(uint8_t)*c] & (RCC_C_ID | RCC_C_DIG)) c++;
        if (*c) continue;
        RCC_special(S, RCC_fmt(S, "__start_%s", S->sec[i].name), i, 0);
        RCC_special(S, RCC_fmt(S, "__stop_%s", S->sec[i].name), i, S->sec[i].d.n);
    }
}

/* ---- static libraries ---- */

static void RCC_loadobj(RCC_State *S, const char *path, char *d, size_t n);
static void RCC_loadfile(RCC_State *S, const char *path);
static void RCC_loadlib(RCC_State *S, const char *name);
static int RCC_loadopt(RCC_State *S, const char *name);
static void RCC_loadreq(RCC_State *S, const char *name);

/* Loads the archive members that define symbols still missing. */
static void RCC_loadar(RCC_State *S, const char *path, char *d, size_t n) {
    const uint8_t *idx = NULL;
    uint32_t cnt = 0, i, w = 4;
    const char *bsd = NULL; /* entries of the index that macOS uses */
    int was = S->inlib;
    int again = 1;
    uint64_t sz;
    const char *names;
    uint8_t *done;
    if (n > 68 && !memcmp(d + 8, "/               ", 16)) idx = (const uint8_t *)d + 68;
    else if (n > 68 && !memcmp(d + 8, "/SYM64/ ", 8)) { idx = (const uint8_t *)d + 68; w = 8; }
    else if (n > 100 && !memcmp(d + 8, "#1/", 3) && !memcmp(d + 68, "__.SYMDEF", 9)) { idx = (const uint8_t *)d; bsd = d + 68 + strtoul(d + 11, NULL, 10); }
    if (!idx) { if (n > 8) RCC_error(S, 0, "%s: archive has no symbol index", path); return; }
#define RCC_BE(p) ((uint32_t)(p)[0] << 24 | (uint32_t)(p)[1] << 16 | (uint32_t)(p)[2] << 8 | (p)[3])
    cnt = bsd ? (uint32_t)RCC_rd(bsd, 4) / 8 : RCC_BE(idx + w - 4);
    done = RCC_alloc(S, &S->perm, cnt + 1);
    S->ar = d;
    S->arsize = n;
    S->inlib = 1;
    while (again) {
        again = 0;
        names = (const char *)idx + w * (cnt + 1);
        for (i = 0; i < cnt; i++, names += bsd ? 0 : strlen(names) + 1) {
            uint32_t at, skip = 0;
            RCC_Sym *y;
            if (done[i]) continue;
            if (bsd) names = bsd + 8 + 8 * (size_t)cnt + RCC_rd(bsd + 4 + 8 * i, 4);
            y = RCC_intern(S, names);
            if (!y->link || S->lsym[y->link - 1].sec != RCC_SEC_UNDEF || S->lsym[y->link - 1].bind == RCC_WEAK) continue;
            at = bsd ? (uint32_t)RCC_rd(bsd + 8 + 8 * i, 4) : RCC_BE(idx + w * (i + 2) - 4);
            if (at + 60 > n) break;
            sz = strtoul(d + at + 48, NULL, 10);
            if (sz > n - at - 60) RCC_error(S, 0, "%s: damaged archive", path);
            if (!memcmp(d + at, "#1/", 3)) skip = (uint32_t)strtoul(d + at + 3, NULL, 10); /* a long name comes first */
            RCC_loadobj(S, path, d + at + 60 + skip, sz - skip);
            done[i] = 1;
            again = 1;
        }
    }
    S->inlib = was;
#undef RCC_BE
}

/* The contents of the member of the current archive that defines a symbol. */
static const char *RCC_armember(RCC_State *S, const char *name) {
    const uint8_t *idx = (const uint8_t *)S->ar + 68;
    uint32_t cnt = (uint32_t)idx[0] << 24 | (uint32_t)idx[1] << 16 | (uint32_t)idx[2] << 8 | idx[3], i;
    const char *s = (const char *)idx + 4 * (cnt + 1);
    for (i = 0; i < cnt; i++, s += strlen(s) + 1)
        if (!strcmp(s, name)) {
            const uint8_t *p = idx + 4 * (i + 1);
            uint32_t at = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
            return at + 60 < S->arsize ? S->ar + at + 60 : NULL;
        }
    return NULL;
}
