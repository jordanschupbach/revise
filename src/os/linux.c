/* Linux: ELF objects, executables and shared libraries. */

enum { RCC_SHT_PROGBITS = 1, RCC_SHT_SYMTAB, RCC_SHT_STRTAB, RCC_SHT_RELA, RCC_SHT_HASH, RCC_SHT_DYNAMIC, RCC_SHT_NOTE,
       RCC_SHT_NOBITS, RCC_SHT_DYNSYM = 11, RCC_SHT_INIT = 14, RCC_SHT_FINI };

/* Our relocation types and the ELF ones for each CPU. */
static const struct { uint8_t type, arch, sh; uint16_t elf; } RCC_elfrel[] = {
    {RCC_R_ABS64, RCC_X64, 0, 1}, {RCC_R_PC32, RCC_X64, 0, 2}, {RCC_R_PLT32, RCC_X64, 0, 4}, {RCC_R_GOTPC, RCC_X64, 0, 9},
    {RCC_R_ABS32, RCC_X64, 0, 10}, {RCC_R_ABS32S, RCC_X64, 0, 11}, {RCC_R_GOTTPOFF, RCC_X64, 0, 22},
    {RCC_R_TPOFF32, RCC_X64, 0, 23}, {RCC_R_PC64, RCC_X64, 0, 24}, {RCC_R_GOTPCX, RCC_X64, 0, 42}, {RCC_R_GOTPCX, RCC_X64, 0, 41},
    {RCC_R_ABS64, RCC_ARM64, 0, 257}, {RCC_R_ABS32, RCC_ARM64, 0, 258}, {RCC_R_PC64, RCC_ARM64, 0, 260}, {RCC_R_PC32, RCC_ARM64, 0, 261},
    {RCC_R_CALL26, RCC_ARM64, 0, 283}, {RCC_R_CALL26, RCC_ARM64, 0, 282}, {RCC_R_PAGE21, RCC_ARM64, 0, 275}, {RCC_R_PAGE21, RCC_ARM64, 0, 276},
    {RCC_R_LO12, RCC_ARM64, 0, 277}, {RCC_R_LO12, RCC_ARM64, 0, 278}, {RCC_R_LO12, RCC_ARM64, 1, 284},
    {RCC_R_LO12, RCC_ARM64, 2, 285}, {RCC_R_LO12, RCC_ARM64, 3, 286}, {RCC_R_LO12, RCC_ARM64, 4, 299},
    {RCC_R_GOTPAGE21, RCC_ARM64, 0, 311}, {RCC_R_GOTLO12, RCC_ARM64, 0, 312}, {RCC_R_TPHI12, RCC_ARM64, 0, 549},
    {RCC_R_TPLO12, RCC_ARM64, 0, 551}, {RCC_R_TPLO12, RCC_ARM64, 0, 550},
    {RCC_R_GOTTPPAGE21, RCC_ARM64, 0, 541}, {RCC_R_GOTTPLO12, RCC_ARM64, 0, 542}};

static int RCC_toelf(RCC_State *S, const RCC_Rel *r) {
    size_t i;
    for (i = 0; i < sizeof RCC_elfrel / sizeof *RCC_elfrel; i++)
        if (RCC_elfrel[i].type == r->type && RCC_elfrel[i].arch == S->arch && RCC_elfrel[i].sh == r->sh) return RCC_elfrel[i].elf;
    RCC_error(S, 0, "relocation cannot be written to an ELF file");
    return 0;
}

static void RCC_elfhdr(RCC_State *S, RCC_Buf *b, int type, uint64_t entry, uint64_t phoff, int phnum) {
    static const char id[16] = {0x7f, 'E', 'L', 'F', 2, 1, 1};
    RCC_put(S, b, id, 16);
    RCC_putint(S, b, (uint64_t)type, 2);
    RCC_putint(S, b, S->arch == RCC_X64 ? 62 : 183, 2);
    RCC_putint(S, b, 1, 4);
    RCC_putint(S, b, entry, 8);
    RCC_putint(S, b, phoff, 8);
    RCC_putint(S, b, 0, 8); /* section headers: patched later */
    RCC_putint(S, b, 0, 4);
    RCC_putint(S, b, 64, 2);
    RCC_putint(S, b, 56, 2);
    RCC_putint(S, b, (uint64_t)phnum, 2);
    RCC_putint(S, b, 64, 2);
    RCC_putint(S, b, 0, 2);
    RCC_putint(S, b, 0, 2);
}

static void RCC_elfshdr(RCC_State *S, RCC_Buf *h, RCC_Buf *names, const char *name, int type, int flags, uint64_t addr, uint64_t off,
                        uint64_t size, int link, int info, int align, int ent) {
    RCC_putint(S, h, RCC_putz(S, names, name), 4);
    RCC_putint(S, h, (uint64_t)type, 4);
    RCC_putint(S, h, (uint64_t)flags, 8);
    RCC_putint(S, h, addr, 8);
    RCC_putint(S, h, off, 8);
    RCC_putint(S, h, size, 8);
    RCC_putint(S, h, (uint64_t)link, 4);
    RCC_putint(S, h, (uint64_t)info, 4);
    RCC_putint(S, h, (uint64_t)align, 8);
    RCC_putint(S, h, (uint64_t)ent, 8);
}

static void RCC_elfsym(RCC_State *S, RCC_Buf *b, uint32_t name, int bind, int type, int hidden, int shndx, uint64_t val, uint64_t size) {
    static const uint8_t types[] = {0, 2, 1, 6, 10}; /* none, func, object, tls, ifunc */
    RCC_putint(S, b, name, 4);
    RCC_putint(S, b, (uint64_t)(bind << 4 | types[type]), 1);
    RCC_putint(S, b, hidden ? 2 : 0, 1);
    RCC_putint(S, b, (uint64_t)shndx, 2);
    RCC_putint(S, b, val, 8);
    RCC_putint(S, b, size, 8);
}

static int RCC_shflags(const RCC_Sec *s) {
    return (s->flags & RCC_S_NOALLOC ? 0 : 2) | (s->flags & RCC_S_WRITE ? 1 : 0) | (s->flags & RCC_S_EXEC ? 4 : 0) | (s->flags & RCC_S_TLS ? 0x400 : 0);
}

static int RCC_shtype(const RCC_Sec *s) {
    return s->flags & RCC_S_BSS ? RCC_SHT_NOBITS : s->flags & RCC_S_INIT ? RCC_SHT_INIT : s->flags & RCC_S_FINI ? RCC_SHT_FINI : RCC_SHT_PROGBITS;
}

static void RCC_elf_object(RCC_State *S, const char *path) {
    RCC_Buf o = {0}, h = {0}, names = {0}, sym = {0}, str = {0};
    int i, j, n = 1, nsh = 1, nlocal = 0, k;
    uint64_t at;
    RCC_elfhdr(S, &o, 1, 0, 0, 0);
    RCC_putz(S, &str, "");
    RCC_elfshdr(S, &h, &names, "", 0, 0, 0, 0, 0, 0, 0, 0, 0);
    RCC_elfsym(S, &sym, 0, 0, 0, 0, 0, 0, 0);
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        if (!s->d.n && !s->nrel) continue;
        s->osec = nsh++;
        s->symidx = n++;
        RCC_elfsym(S, &sym, 0, 0, 0, 0, s->osec, 0, 0);
        sym.p[sym.n - 20] = 3; /* section symbol */
        RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)16));
        RCC_elfshdr(S, &h, &names, s->name, RCC_shtype(s), RCC_shflags(s), 0, o.n, s->d.n, 0, 0, s->align, s->flags & (RCC_S_INIT | RCC_S_FINI) ? 8 : 0);
        if (!(s->flags & RCC_S_BSS)) RCC_put(S, &o, s->d.p, s->d.n);
    }
    for (k = 0; k < 2; k++) { /* local symbols come first */
        if (k) nlocal = n;
        for (i = 1; i < S->nlsym; i++) {
            RCC_LSym *y = &S->lsym[i];
            if ((y->bind == RCC_LOCAL) == k || (y->sec == RCC_SEC_UNDEF && !y->refd)) continue;
            if (!k && !strcmp(y->name, ".L")) continue;
            y->out = n++;
            RCC_elfsym(S, &sym, (uint32_t)RCC_putz(S, &str, y->name), y->bind, y->type, y->hidden, y->sec > 0 ? S->sec[y->sec].osec : 0, y->val, y->size);
        }
    }
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        if (!s->nrel) continue;
        RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)8));
        at = o.n;
        for (j = 0; j < s->nrel; j++) {
            RCC_Rel *r = &s->rel[j];
            RCC_LSym *y = &S->lsym[r->sym];
            int local = y->bind == RCC_LOCAL && y->sec > 0 && y->type != RCC_ST_TLS;
            RCC_putint(S, &o, r->off, 8);
            RCC_putint(S, &o, (uint64_t)RCC_toelf(S, r) | (uint64_t)(local ? S->sec[y->sec].symidx : y->out) << 32, 8);
            RCC_putint(S, &o, (uint64_t)(r->add + (local ? (int64_t)y->val : 0)), 8);
        }
        /* the symbol table will be the first section after these */
        RCC_elfshdr(S, &h, &names, RCC_fmt(S, ".rela%s", s->name), RCC_SHT_RELA, 0x40, 0, at, o.n - at, -1, s->osec, 8, 24);
        nsh++;
    }
    for (i = 0; i < nsh; i++) if (RCC_rd(h.p + i * 64 + 40, 4) == 0xffffffff) RCC_wr(h.p + i * 64 + 40, (uint64_t)nsh, 4);
    at = RCC_put(S, &o, sym.p, sym.n);
    RCC_elfshdr(S, &h, &names, ".symtab", RCC_SHT_SYMTAB, 0, 0, at, sym.n, nsh + 1, nlocal, 8, 24);
    at = RCC_put(S, &o, str.p, str.n);
    RCC_elfshdr(S, &h, &names, ".strtab", RCC_SHT_STRTAB, 0, 0, at, str.n, 0, 0, 1, 0);
    RCC_elfshdr(S, &h, &names, ".note.GNU-stack", RCC_SHT_PROGBITS, 0, 0, o.n, 0, 0, 0, 1, 0);
    RCC_puts(S, &names, ".shstrtab");
    names.n -= 9;
    RCC_elfshdr(S, &h, &names, ".shstrtab", RCC_SHT_STRTAB, 0, 0, o.n, names.n + 10, 0, 0, 1, 0);
    nsh += 4;
    RCC_put(S, &o, names.p, names.n);
    RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)8));
    RCC_wr(o.p + 40, o.n, 8);
    RCC_wr(o.p + 60, (uint64_t)nsh, 2);
    RCC_wr(o.p + 62, (uint64_t)nsh - 1, 2);
    RCC_put(S, &o, h.p, h.n);
    RCC_writefile(S, path, &o, 0);
    free(o.p); free(h.p); free(names.p); free(sym.p); free(str.p);
}

/* ---- reading ---- */

typedef struct { char *d; size_t n; char *sh; int nsh, shent; } RCC_Elf;

/* Fields of section header i. */
#define RCC_SHF(e, i, off, sz) RCC_rd((e)->sh + (size_t)(i) * (size_t)(e)->shent + (off), sz)
enum { RCC_O_NAME = 0, RCC_O_TYPE = 4, RCC_O_FLAGS = 8, RCC_O_ADDR = 16, RCC_O_OFF = 24, RCC_O_SIZE = 32, RCC_O_LINK = 40, RCC_O_INFO = 44, RCC_O_ALIGN = 48 };

static int RCC_elfopen(RCC_State *S, RCC_Elf *e, const char *path, char *d, size_t n) {
    uint64_t sh;
    if (n < 64 || memcmp(d, "\177ELF\2\1", 6)) return 0;
    if (RCC_rd(d + 18, 2) != (S->arch == RCC_X64 ? 62 : 183)) RCC_error(S, 0, "%s: wrong CPU type", path);
    e->d = d;
    e->n = n;
    sh = RCC_rd(d + 40, 8);
    e->nsh = (int)RCC_rd(d + 60, 2);
    e->shent = (int)RCC_rd(d + 58, 2);
    if (sh > n || (uint64_t)e->nsh * (uint64_t)e->shent > n - sh) RCC_error(S, 0, "%s: damaged file", path);
    e->sh = d + sh;
    return 1;
}

static void RCC_loadelf(RCC_State *S, const char *path, char *d, size_t n) {
    RCC_Elf e;
    int i, k, *map, *sym = NULL, nsym = 0;
    uint64_t *base;
    const char *names, *str;
    if (!RCC_elfopen(S, &e, path, d, n)) RCC_error(S, 0, "%s: unknown file format", path);
    map = RCC_alloc(S, &S->perm, (size_t)(e.nsh + 1) * sizeof *map);
    base = RCC_alloc(S, &S->perm, (size_t)(e.nsh + 1) * sizeof *base);
    names = d + RCC_SHF(&e, RCC_rd(d + 62, 2), RCC_O_OFF, 8);
    for (i = 1; i < e.nsh; i++) /* drop all but the first copy of each COMDAT group */
        if (RCC_SHF(&e, i, RCC_O_TYPE, 4) == 17) {
            uint64_t st = RCC_SHF(&e, i, RCC_O_LINK, 4), sy = RCC_SHF(&e, i, RCC_O_INFO, 4), sz = RCC_SHF(&e, i, RCC_O_SIZE, 8) / 4, j;
            const char *g = d + RCC_SHF(&e, i, RCC_O_OFF, 8);
            RCC_Sym *y = RCC_intern(S, d + RCC_SHF(&e, RCC_SHF(&e, st, RCC_O_LINK, 4), RCC_O_OFF, 8) + RCC_rd(d + RCC_SHF(&e, st, RCC_O_OFF, 8) + sy * 24, 4));
            if (!(RCC_rd(g, 4) & 1)) continue;
            for (k = 0; k < S->ngroups && S->groups[k] != y; k++) {}
            if (k < S->ngroups) { for (j = 1; j < sz; j++) map[RCC_rd(g + j * 4, 4)] = -1; continue; }
            RCC_GROW(S, S->groups, S->ngroups, S->cgroups);
            S->groups[S->ngroups++] = y;
        }
    for (i = 1; i < e.nsh; i++) {
        uint64_t fl = RCC_SHF(&e, i, RCC_O_FLAGS, 8), size = RCC_SHF(&e, i, RCC_O_SIZE, 8), off = RCC_SHF(&e, i, RCC_O_OFF, 8);
        int type = (int)RCC_SHF(&e, i, RCC_O_TYPE, 4), al = (int)RCC_SHF(&e, i, RCC_O_ALIGN, 8), f;
        const char *nm = names + RCC_SHF(&e, i, RCC_O_NAME, 4);
        if (!(fl & 2) || map[i] < 0 || !strcmp(nm, ".note.gnu.property") || (!strcmp(nm, ".eh_frame") && !size)) { map[i] = map[i] < 0 ? -1 : 0; continue; }
        f = (fl & 1 ? RCC_S_WRITE : 0) | (fl & 4 ? RCC_S_EXEC : 0) | (fl & 0x400 ? RCC_S_TLS : 0) | (type == RCC_SHT_NOBITS ? RCC_S_BSS : 0);
        map[i] = RCC_findsec(S, nm, f, al ? al : 1);
        base[i] = RCC_secspace(S, map[i], size, al ? al : 1);
        if (type != RCC_SHT_NOBITS) {
            if (off + size > n) RCC_error(S, 0, "%s: damaged file", path);
            memcpy(S->sec[map[i]].d.p + base[i], d + off, size);
        }
    }
    for (i = 1; i < e.nsh; i++) {
        const char *s;
        if (RCC_SHF(&e, i, RCC_O_TYPE, 4) != RCC_SHT_SYMTAB) continue;
        s = d + RCC_SHF(&e, i, RCC_O_OFF, 8);
        str = d + RCC_SHF(&e, RCC_SHF(&e, i, RCC_O_LINK, 4), RCC_O_OFF, 8);
        nsym = (int)(RCC_SHF(&e, i, RCC_O_SIZE, 8) / 24);
        sym = RCC_alloc(S, &S->perm, (size_t)(nsym + 1) * sizeof *sym);
        for (k = 1; k < nsym; k++) {
            const char *p = s + k * 24, *nm = str + RCC_rd(p, 4);
            int info = (uint8_t)p[4], bind = info >> 4, t = info & 15, sh = (int)RCC_rd(p + 6, 2), sec, type;
            uint64_t val = RCC_rd(p + 8, 8), size = RCC_rd(p + 16, 8);
            type = t == 2 ? RCC_ST_FUNC : t == 1 ? RCC_ST_OBJ : t == 6 ? RCC_ST_TLS : t == 10 ? RCC_ST_IFUNC : RCC_ST_NONE;
            if (bind == 10) bind = RCC_GLOBAL; /* STB_GNU_UNIQUE */
            sec = sh == 0 ? RCC_SEC_UNDEF : sh == 0xfff1 ? RCC_SEC_ABS : sh == 0xfff2 ? RCC_SEC_COMMON : sh < e.nsh && map[sh] > 0 ? map[sh] : RCC_SEC_UNDEF; /* also in a dropped group */
            if (sh && sh < e.nsh) val += base[sh];
            if (bind == RCC_LOCAL) { if (t != 4) sym[k] = RCC_newsym(S, nm, sec > 0 || sec == RCC_SEC_ABS ? sec : 0, val, size, RCC_LOCAL, type); continue; }
            sym[k] = RCC_global(S, nm);
            if (p[5] & 3 && sec) S->lsym[sym[k]].hidden = 1;
            if (sec == RCC_SEC_COMMON) {
                RCC_LSym *y = &S->lsym[sym[k]];
                if (y->sec == RCC_SEC_UNDEF || y->sec == RCC_SEC_DYN) { y->sec = sec; y->val = val; y->size = size; y->type = RCC_ST_OBJ; }
                else if (y->sec == RCC_SEC_COMMON) { if (size > y->size) y->size = size; if (val > y->val) y->val = val; }
            } else if (sec > 0 || sec == RCC_SEC_ABS) {
                RCC_define_lsym(S, sym[k], sec, val, size, bind, type, path);
            } else {
                RCC_LSym *y = &S->lsym[sym[k]];
                /* an undefined weak symbol stays weak only if all references are */
                if (y->sec == RCC_SEC_UNDEF) y->bind = (uint8_t)(!y->refd ? bind : bind == RCC_GLOBAL ? RCC_GLOBAL : y->bind);
                if (y->sec == RCC_SEC_UNDEF) y->refd = 1;
                if (!y->type) y->type = (uint8_t)type;
            }
        }
    }
    for (i = 1; i < e.nsh; i++) {
        int to = (int)RCC_SHF(&e, i, RCC_O_INFO, 4);
        const char *p, *end;
        int eh = to < e.nsh && !strcmp(names + RCC_SHF(&e, to, RCC_O_NAME, 4), ".eh_frame");
        if (RCC_SHF(&e, i, RCC_O_TYPE, 4) != RCC_SHT_RELA || to >= e.nsh || map[to] <= 0) continue;
        p = d + RCC_SHF(&e, i, RCC_O_OFF, 8);
        for (end = p + RCC_SHF(&e, i, RCC_O_SIZE, 8); p < end; p += 24) {
            uint64_t info = RCC_rd(p + 8, 8);
            int et = (int)(info & 0xffffffff), sy = (int)(info >> 32);
            size_t j;
            if (!et || sy >= nsym || !sym) continue;
            if (eh && S->lsym[sym[sy]].bind == RCC_LOCAL && !S->lsym[sym[sy]].sec) continue; /* about a function that was dropped */
            for (j = 0; j < sizeof RCC_elfrel / sizeof *RCC_elfrel; j++) if (RCC_elfrel[j].elf == et && RCC_elfrel[j].arch == S->arch) break;
            if (j == sizeof RCC_elfrel / sizeof *RCC_elfrel) RCC_error(S, 0, "%s: unsupported relocation type %d", path, et);
            RCC_addrel(S, map[to], base[to] + RCC_rd(p, 8), RCC_elfrel[j].type, sym[sy], (int64_t)RCC_rd(p + 16, 8));
            S->sec[map[to]].rel[S->sec[map[to]].nrel - 1].sh = RCC_elfrel[j].sh;
        }
    }
}

/* ---- shared libraries ---- */

static int RCC_findshdr(RCC_Elf *e, int type) {
    int i;
    for (i = 1; i < e->nsh; i++) if ((int)RCC_SHF(e, i, RCC_O_TYPE, 4) == type) return i;
    return 0;
}

static void RCC_loadso(RCC_State *S, const char *path, char *d, size_t n) {
    RCC_Elf e;
    RCC_Lib *l;
    int i, dy;
    const char *p, *str, *name = path;
    if (!RCC_elfopen(S, &e, path, d, n)) RCC_error(S, 0, "%s: unknown file format", path);
    for (p = path; *p; p++) if (*p == '/') name = p + 1;
    if ((dy = RCC_findshdr(&e, RCC_SHT_DYNAMIC)) != 0) {
        str = d + RCC_SHF(&e, RCC_SHF(&e, dy, RCC_O_LINK, 4), RCC_O_OFF, 8);
        for (p = d + RCC_SHF(&e, dy, RCC_O_OFF, 8); RCC_rd(p, 8); p += 16)
            if (RCC_rd(p, 8) == 14) name = str + RCC_rd(p + 8, 8); /* DT_SONAME */
    }
    for (i = 0; i < S->ndll; i++) if (!strcmp(S->dlls[i].name, name)) return;
    RCC_GROW(S, S->dlls, S->ndll, S->cdll);
    l = &S->dlls[S->ndll++];
    memset(l, 0, sizeof *l);
    l->name = RCC_strn(S, name, strlen(name));
    l->path = path;
    l->data = d;
    l->size = n;
}

static uint32_t RCC_elfhash(const char *s) {
    uint32_t h = 0, g;
    for (; *s; s++) { h = (h << 4) + (uint8_t)*s; g = h & 0xf0000000; h ^= g >> 24; h &= ~g; }
    return h;
}

/* Looks a name up in a library's hash table, GNU's or the older one, which is all
   that our own libraries have. Returns its dynamic symbol entry, or NULL. */
static const char *RCC_solookup(RCC_State *S, RCC_Lib *l, const char *name, int *ver) {
    RCC_Elf e;
    int gh, ds;
    const char *t, *bucket, *chain, *syms, *str, *bloom, *link = NULL;
    uint32_t h = 5381, nb, first, nbl, sh, i, x;
    const uint8_t *c;
    RCC_elfopen(S, &e, l->path, l->data, l->size);
    gh = RCC_findshdr(&e, 0x6ffffff6);
    ds = RCC_findshdr(&e, RCC_SHT_DYNSYM);
    if (!ds) return NULL;
    syms = l->data + RCC_SHF(&e, ds, RCC_O_OFF, 8);
    str = l->data + RCC_SHF(&e, RCC_SHF(&e, ds, RCC_O_LINK, 4), RCC_O_OFF, 8);
    if (gh) {
        for (c = (const uint8_t *)name; *c; c++) h = h * 33 + *c;
        t = l->data + RCC_SHF(&e, gh, RCC_O_OFF, 8);
        nb = (uint32_t)RCC_rd(t, 4);
        first = (uint32_t)RCC_rd(t + 4, 4);
        nbl = (uint32_t)RCC_rd(t + 8, 4);
        sh = (uint32_t)RCC_rd(t + 12, 4);
        bloom = t + 16;
        bucket = bloom + nbl * 8;
        chain = bucket + nb * 4;
        {
            uint64_t w = RCC_rd(bloom + h / 64 % nbl * 8, 8);
            if (!(w >> (h & 63) & 1) || !(w >> (h >> sh & 63) & 1)) return NULL;
        }
        i = (uint32_t)RCC_rd(bucket + h % nb * 4, 4);
        if (!i) return NULL;
    } else {
        first = 1;
        i = 1;
        chain = NULL;
        if ((gh = RCC_findshdr(&e, 5)) != 0) { /* SHT_HASH */
            t = l->data + RCC_SHF(&e, gh, RCC_O_OFF, 8);
            nb = (uint32_t)RCC_rd(t, 4);
            if (!nb) return NULL;
            link = t + 8 + nb * 4;
            i = (uint32_t)RCC_rd(t + 8 + RCC_elfhash(name) % nb * 4, 4);
        }
    }
    for (;; i = link ? (uint32_t)RCC_rd(link + i * 4, 4) : i + 1) {
        if (link && !i) return NULL;
        if (!chain && i >= RCC_SHF(&e, ds, RCC_O_SIZE, 8) / 24) return NULL;
        x = chain ? (uint32_t)RCC_rd(chain + (i - first) * 4, 4) : h;
        if ((x | 1) == (h | 1) && !strcmp(str + RCC_rd(syms + i * 24, 4), name) && RCC_rd(syms + i * 24 + 6, 2)) {
            int vs = RCC_findshdr(&e, 0x6fffffff), v = 0;
            if (vs) v = (int)RCC_rd(l->data + RCC_SHF(&e, vs, RCC_O_OFF, 8) + i * 2, 2);
            if (!(v & 0x8000)) { *ver = v; return syms + i * 24; } /* not a hidden old version */
        }
        if (chain && x & 1) return NULL;
    }
}

/* Binds symbols that are still missing to the libraries loaded so far. */
static void RCC_bindso(RCC_State *S, int final) {
    int i, k, ver;
    const char *p;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->sec != RCC_SEC_UNDEF || y->bind == RCC_LOCAL) continue;
        for (k = 0; k < S->ndll; k++)
            if ((p = RCC_solookup(S, &S->dlls[k], y->name, &ver)) != NULL) {
                int t = p[4] & 15;
                y->sec = RCC_SEC_DYN;
                y->type = t == 2 || t == 10 ? RCC_ST_FUNC : t == 6 ? RCC_ST_TLS : RCC_ST_OBJ;
                y->size = RCC_rd(p + 16, 8);
                y->lib = k;
                y->ver = (uint16_t)ver;
                S->dlls[k].used = 1;
                break;
            }
        if (S->shared && final && y->sec == RCC_SEC_UNDEF && y->refd) { /* the program will provide it */
            y->sec = RCC_SEC_DYN;
            y->lib = -1;
        }
    }
}

/* A variable copied into the program may have other names in its library, as
   environ and __environ do; they must all refer to the copy. */
static void RCC_copyalias(RCC_State *S, int sym, uint64_t at) {
    RCC_Lib *l = &S->dlls[S->lsym[sym].lib];
    RCC_Elf e;
    int ds, ver, k;
    uint64_t i, n, val;
    const char *syms, *str, *p = RCC_solookup(S, l, S->lsym[sym].name, &ver);
    if (!p) return;
    val = RCC_rd(p + 8, 8);
    RCC_elfopen(S, &e, l->path, l->data, l->size);
    ds = RCC_findshdr(&e, RCC_SHT_DYNSYM);
    n = RCC_SHF(&e, ds, RCC_O_SIZE, 8) / 24;
    syms = l->data + RCC_SHF(&e, ds, RCC_O_OFF, 8);
    str = l->data + RCC_SHF(&e, RCC_SHF(&e, ds, RCC_O_LINK, 4), RCC_O_OFF, 8);
    for (i = 1; i < n; i++) {
        p = syms + i * 24;
        if (RCC_rd(p + 8, 8) != val || (p[4] & 15) != 1 || !RCC_rd(p + 6, 2)) continue;
        k = RCC_global(S, str + RCC_rd(p, 4));
        if (k == sym || (S->lsym[k].sec != RCC_SEC_UNDEF && !RCC_isdyn(&S->lsym[k]))) continue;
        S->lsym[k].sec = RCC_BSS;
        S->lsym[k].val = at;
        S->lsym[k].size = S->lsym[sym].size;
        S->lsym[k].type = RCC_ST_OBJ;
    }
}

/* Reads a linker script such as glibc's libc.so: GROUP ( files... ), or INPUT. */
static void RCC_loadscript(RCC_State *S, const char *path, const char *p) {
    char w[1024];
    size_t n;
    (void)path;
    while (*p) {
        if (*p == '/' && p[1] == '*') { p = strstr(p, "*/"); if (!p) return; p += 2; continue; }
        n = strcspn(p, " \t\r\n(),");
        if (!n) { p++; continue; }
        if (n < sizeof w && (*p == '/' || *p == '-' || !strncmp(p, "lib", 3))) {
            memcpy(w, p, n);
            w[n] = 0;
            if (*p == '/') RCC_loadfile(S, RCC_strn(S, w, n));
            else if (*p == 'l') RCC_loadopt(S, RCC_strn(S, w, n));
            else if (p[1] == 'l') RCC_loadlib(S, RCC_strn(S, w + 2, n - 2));
        }
        if (!strncmp(p, "OUTPUT_FORMAT", 13)) while (*p && *p != ')') p++;
        else p += n;
    }
}

/* ---- executables and shared libraries ---- */

typedef struct { RCC_Buf dynsym, dynstr, hash, ver, need; int n, nneed; } RCC_DynTab;

/* Collects the version requirements for one library. */
static void RCC_verneed(RCC_State *S, RCC_DynTab *t, int lib, int *next) {
    RCC_Lib *l = &S->dlls[lib];
    RCC_Elf e;
    int vd, i, cnt = 0;
    const char *p, *str;
    size_t head = 0;
    uint8_t want[256] = {0};
    for (i = 1; i < S->nlsym; i++) if (RCC_isdyn(&S->lsym[i]) && S->lsym[i].lib == lib && S->lsym[i].ver > 1 && S->lsym[i].ver < 256) want[S->lsym[i].ver] = 1;
    RCC_elfopen(S, &e, l->path, l->data, l->size);
    vd = RCC_findshdr(&e, 0x6ffffffd);
    if (!vd) return;
    p = l->data + RCC_SHF(&e, vd, RCC_O_OFF, 8);
    str = l->data + RCC_SHF(&e, RCC_SHF(&e, vd, RCC_O_LINK, 4), RCC_O_OFF, 8);
    for (;;) {
        int ndx = (int)RCC_rd(p + 4, 2);
        const char *nm = str + RCC_rd(p + RCC_rd(p + 12, 4), 4);
        if (ndx < 256 && want[ndx]) {
            if (!cnt++) {
                head = t->need.n;
                RCC_putint(S, &t->need, 1, 2);
                RCC_putint(S, &t->need, 0, 2); /* count, patched */
                RCC_putint(S, &t->need, RCC_putz(S, &t->dynstr, l->name), 4);
                RCC_putint(S, &t->need, 16, 4);
                RCC_putint(S, &t->need, 0, 4);
                t->nneed++;
            }
            l->vers[ndx] = ++*next;
            RCC_putint(S, &t->need, RCC_elfhash(nm), 4);
            RCC_putint(S, &t->need, 0, 2);
            RCC_putint(S, &t->need, (uint64_t)*next, 2);
            RCC_putint(S, &t->need, RCC_putz(S, &t->dynstr, nm), 4);
            RCC_putint(S, &t->need, 16, 4);
        }
        if (!RCC_rd(p + 16, 4)) break;
        p += RCC_rd(p + 16, 4);
    }
    if (!cnt) return;
    RCC_wr(t->need.p + head + 2, (uint64_t)cnt, 2);
    RCC_wr(t->need.p + t->need.n - 4, 0, 4);         /* end of this list */
    RCC_wr(t->need.p + head + 12, t->need.n - head, 4); /* next library; the last one is fixed up later */
}

static void RCC_dynsyms(RCC_State *S, RCC_DynTab *t) {
    int i, ver, next = 1;
    size_t j, last = 0;
    RCC_putz(S, &t->dynstr, "");
    RCC_elfsym(S, &t->dynsym, 0, 0, 0, 0, 0, 0, 0);
    RCC_putint(S, &t->ver, 0, 2);
    t->n = 1;
    for (i = 0; i < S->ndll; i++) if (S->dlls[i].used) RCC_verneed(S, t, i, &next);
    for (j = 0; t->nneed && j < t->need.n; j += RCC_rd(t->need.p + j + 12, 4)) last = j;
    if (t->nneed) RCC_wr(t->need.p + last + 12, 0, 4);
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        int dyn = RCC_isdyn(y);
        if (y->bind == RCC_LOCAL || y->hidden || (!dyn && y->sec <= 0)) continue;
        if (!dyn && !S->shared && !S->rdynamic) { /* export what overrides a library's own symbol */
            int k;
            for (k = 0; k < S->ndll && !RCC_solookup(S, &S->dlls[k], y->name, &ver); k++) {}
            if (k == S->ndll) continue;
        }
        y->dyn = t->n++;
        RCC_elfsym(S, &t->dynsym, (uint32_t)RCC_putz(S, &t->dynstr, y->name), y->bind, y->type == RCC_ST_IFUNC ? RCC_ST_FUNC : y->type, 0, 0, 0, y->size);
        RCC_putint(S, &t->ver, dyn && y->ver > 1 && y->ver < 256 ? (uint64_t)S->dlls[y->lib].vers[y->ver] : 1, 2);
    }
    /* System V hash table */
    {
        uint32_t nb = (uint32_t)t->n / 2 + 1, h;
        RCC_padto(S, &t->hash, 8 + 4 * (size_t)nb + 4 * (size_t)t->n);
        RCC_wr(t->hash.p, nb, 4);
        RCC_wr(t->hash.p + 4, (uint64_t)t->n, 4);
        for (i = 1; i < t->n; i++) {
            char *b;
            h = RCC_elfhash(t->dynstr.p + RCC_rd(t->dynsym.p + i * 24, 4)) % nb;
            b = t->hash.p + 8 + 4 * h;
            RCC_wr(t->hash.p + 8 + 4 * nb + 4 * i, RCC_rd(b, 4), 4);
            RCC_wr(b, (uint64_t)i, 4);
        }
    }
}

static int RCC_addsec(RCC_State *S, const char *name, int flags, int align, RCC_Buf *b) {
    int i = RCC_newsec(S, name, flags, align);
    S->sec[i].d = *b;
    memset(b, 0, sizeof *b);
    return i;
}

/* Output order: headers and read-only data, code, then writable data with the
   zero-initialized part last. */
static int RCC_secrank(const RCC_Sec *s) {
    if (s->flags & RCC_S_NOALLOC) return 9;
    if (s->flags & RCC_S_EXEC) return 1;
    if (!(s->flags & RCC_S_WRITE)) return 0;
    if (s->flags & RCC_S_TLS) return s->flags & RCC_S_BSS ? 3 : 2;
    return s->flags & RCC_S_BSS ? 5 : 4;
}

/* An index for the unwinder: the address of every function that .eh_frame
   (section sec) describes, sorted. Returns its size, and writes it to section
   hdr if that is not 0. */
static int RCC_cmpaddr(const void *a, const void *b) { return *(const int32_t *)a < *(const int32_t *)b ? -1 : *(const int32_t *)a > *(const int32_t *)b; }
static size_t RCC_ehindex(RCC_State *S, int sec, int hdr) {
    const RCC_Buf *e = &S->sec[sec].d;
    const RCC_Sec *t = &S->sec[RCC_TEXT];
    uint64_t base = S->sec[sec].addr, to = hdr ? S->sec[hdr].addr : 0;
    int32_t *v = hdr ? RCC_alloc(S, &S->perm, S->sec[hdr].d.n) : NULL;
    size_t at, len, n = 0;
    for (at = 0; at + 12 <= e->n; at += 4 + len) {
        uint64_t pc;
        len = RCC_rd(e->p + at, 4);
        if (len < 8 || !RCC_rd(e->p + at + 4, 4)) continue; /* data shared by functions */
        if (hdr) {
            pc = base + at + 8 + (uint64_t)(int64_t)(int32_t)RCC_rd(e->p + at + 8, 4);
            if (pc < t->addr || (pc >= base && pc < base + e->n)) continue;
            v[2 * n] = (int32_t)(pc - to);
            v[2 * n + 1] = (int32_t)(base + at - to);
        }
        n++;
    }
    if (hdr) {
        char *p = S->sec[hdr].d.p;
        qsort(v, n, 8, RCC_cmpaddr);
        RCC_wr(p, 0x3b031b01, 4); /* version 1, and how the numbers are stored */
        RCC_wr(p + 4, base - to - 4, 4);
        RCC_wr(p + 8, n, 4);
        for (at = 0; at < 2 * n; at++) RCC_wr(p + 12 + 4 * at, (uint32_t)v[at], 4);
    }
    return 12 + 8 * n;
}

static void RCC_libinit(RCC_State *S, int exe);

static void RCC_elf_exe(RCC_State *S, const char *path) {
    RCC_Buf o = {0}, dyn = {0}, h = {0}, names = {0}, sym = {0}, str = {0}, b = {0};
    RCC_DynTab t;
    int i, r, nph, dynamic, sdynsym = 0, sdynstr = 0, shash = 0, sver = 0, sneed = 0, srela = 0, sdyn = 0, sinterp = 0, seh, shdr = 0, nsh = 1, nrela = 0;
    uint64_t base, addr, page = S->arch == RCC_X64 ? 4096 : 65536, off, segoff[3] = {0}, segaddr[3] = {0}, segfile[3] = {0}, segmem[3] = {0};
    uint64_t tlsaddr = 0, tlsoff = 0, tlsfile = 0, tlsmem = 0, tlsal = 1;
    RCC_LSym *en;
    const char *entry = S->entry ? S->entry : "_start";
    static const struct { int ty; const char *sym; } inits[] = {{12, "_init"}, {13, "_fini"}};
    memset(&t, 0, sizeof t);
    S->pie |= S->shared;
    i = RCC_global(S, entry); /* may move S->lsym */
    if (!S->shared) S->lsym[i].refd = 1;
    RCC_libinit(S, 1);
    RCC_bindso(S, 1);
    RCC_commons(S);
    dynamic = S->ndll || S->shared || S->pie;
    if (S->dynlinker == NULL) S->dynlinker = S->arch == RCC_X64 ? "/lib64/ld-linux-x86-64.so.2" : "/lib/ld-linux-aarch64.so.1";
    RCC_special(S, "__dso_handle", RCC_DATA, 0);
    RCC_boundaries(S);
    RCC_scanrels(S, !S->shared);
    /* symbols whose addresses are filled in after layout */
    RCC_special(S, "_GLOBAL_OFFSET_TABLE_", S->gotsec, 0);
    RCC_special(S, "__ehdr_start", RCC_SEC_ABS, 0);
    RCC_special(S, "__executable_start", RCC_SEC_ABS, 0);
    { static const char *const ends[] = {"_end", "end", "_edata", "edata", "__bss_start", "_etext", "etext", "__rela_iplt_start", "__rela_iplt_end"};
      for (i = 0; i < 9; i++) RCC_special(S, ends[i], RCC_SEC_ABS, 0); }
    if (!S->shared) RCC_checkundef(S);
    if (dynamic) {
        RCC_dynsyms(S, &t);
        RCC_putz(S, &b, S->dynlinker);
        if (!S->shared) sinterp = RCC_addsec(S, ".interp", 0, 1, &b);
        for (i = 0; i < S->ndll; i++)
            if (S->dlls[i].used) { RCC_putint(S, &dyn, 1, 8); RCC_putint(S, &dyn, RCC_putz(S, &t.dynstr, S->dlls[i].name), 8); }
        if (S->soname) { RCC_putint(S, &dyn, 14, 8); RCC_putint(S, &dyn, RCC_putz(S, &t.dynstr, S->soname), 8); }
        if (S->rpath) { RCC_putint(S, &dyn, 29, 8); RCC_putint(S, &dyn, RCC_putz(S, &t.dynstr, S->rpath), 8); }
        shash = RCC_addsec(S, ".hash", 0, 8, &t.hash);
        sdynsym = RCC_addsec(S, ".dynsym", 0, 8, &t.dynsym);
        sdynstr = RCC_addsec(S, ".dynstr", 0, 1, &t.dynstr);
        if (t.nneed) {
            sver = RCC_addsec(S, ".gnu.version", 0, 2, &t.ver);
            sneed = RCC_addsec(S, ".gnu.version_r", 0, 8, &t.need);
        }
    }
    if (S->ndr) {
        srela = RCC_newsec(S, ".rela.dyn", 0, 8);
        RCC_secspace(S, srela, (uint64_t)S->ndr * 24, 8);
    }
    if (dynamic) {
        sdyn = RCC_newsec(S, ".dynamic", RCC_S_WRITE, 8);
        RCC_secspace(S, sdyn, dyn.n + 24 * 16, 8);
    }
    for (seh = S->nsec - 1; seh && strcmp(S->sec[seh].name, ".eh_frame"); seh--) {}
    if (seh) {
        shdr = RCC_newsec(S, ".eh_frame_hdr", 0, 4);
        RCC_secspace(S, shdr, RCC_ehindex(S, seh, 0), 4);
    }
    /* layout */
    base = S->pie ? 0 : 0x400000;
    nph = 3 + (seh ? 1 : 0) + (dynamic ? 1 : 0) + (sinterp ? 2 : 0) + 1 + (S->sec[RCC_TDATA].d.n + S->sec[RCC_TBSS].d.n ? 1 : 0);
    off = 64 + 56 * (uint64_t)nph;
    addr = base + off;
    segaddr[0] = base;
    for (r = 0; r <= 5; r++) {
        int seg = r < 2 ? r : 2;
        if (r == 1 || r == 2) { /* a new segment on a new page, at the same offset within it */
            segfile[seg - 1] = off - segoff[seg - 1];
            segmem[seg - 1] = addr - segaddr[seg - 1];
            off = RCC_ALIGN(off, (uint64_t)16);
            addr = RCC_ALIGN(addr, page) + off % page;
            segoff[seg] = off;
            segaddr[seg] = addr;
        }
        if (r == 5) segfile[2] = off - segoff[2];
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            uint64_t a, tb;
            if (RCC_secrank(s) != r || (!s->d.n && !(i < RCC_NSTDSEC))) continue;
            a = (uint64_t)s->align;
            tb = RCC_ALIGN(addr, a);
            if (r != 5 && r != 3) off += tb - addr;
            s->addr = tb;
            s->foff = off;
            if (s->flags & RCC_S_TLS) {
                if (!tlsmem) { tlsaddr = tb; tlsoff = off; }
                if (a > tlsal) tlsal = a;
                tlsmem = tb + s->d.n - tlsaddr;
                if (r == 2) tlsfile = tlsmem;
            }
            if (r == 3) continue; /* thread-local zeroes take no space in the image */
            addr = tb + s->d.n;
            if (r != 5) off += s->d.n;
        }
    }
    segmem[2] = addr - segaddr[2];
    /* the thread pointer is at the end of the block on x64, 16 bytes before it on AArch64 */
    S->tlsend = S->arch == RCC_X64 ? tlsaddr + RCC_ALIGN(tlsmem, tlsal) : tlsaddr - RCC_ALIGN((uint64_t)16, tlsal);
#define RCC_SETSYM(nm, v) { RCC_Sym *q = RCC_intern(S, nm); if (q->link && S->lsym[q->link - 1].sec == RCC_SEC_ABS) S->lsym[q->link - 1].val = (v); }
    RCC_SETSYM("_end", addr); RCC_SETSYM("end", addr);
    RCC_SETSYM("_edata", segaddr[2] + segfile[2]); RCC_SETSYM("edata", segaddr[2] + segfile[2]); RCC_SETSYM("__bss_start", segaddr[2] + segfile[2]);
    RCC_SETSYM("_etext", segaddr[1] + segmem[1]); RCC_SETSYM("etext", segaddr[1] + segmem[1]);
    RCC_SETSYM("__ehdr_start", base); RCC_SETSYM("__executable_start", base);
    if (srela && !dynamic) { RCC_SETSYM("__rela_iplt_start", S->sec[srela].addr); RCC_SETSYM("__rela_iplt_end", S->sec[srela].addr + S->sec[srela].d.n); }
#undef RCC_SETSYM
    RCC_applyrels(S, base);
    if (seh) RCC_ehindex(S, seh, shdr);
    for (r = 0; r < 2; r++) /* resolver calls come last, when everything they use is ready */
        for (i = 0; i < S->ndr; i++) {
            RCC_DynRel *d = &S->dr[i];
            RCC_LSym *y = &S->lsym[d->sym];
            static const uint16_t x64[] = {8, 1, 6, 5, 37, 18}, arm[] = {1027, 257, 1025, 1024, 1032, 1030};
            char *p = S->sec[srela].d.p + 24 * nrela;
            uint64_t v = (y->sec > 0 ? S->sec[y->sec].addr + y->val : 0) + (uint64_t)d->add;
            int sy = 0;
            if ((d->kind == RCC_DR_IREL) != r) continue;
            nrela++;
            if (d->kind == RCC_DR_SYM || d->kind == RCC_DR_GOT || d->kind == RCC_DR_COPY || (d->kind == RCC_DR_TPOFF && (RCC_isdyn(y) || RCC_canreplace(S, y)))) { sy = y->dyn; v = (uint64_t)d->add; }
            else if (d->kind == RCC_DR_TPOFF) v -= tlsaddr;
            RCC_wr(p, S->sec[d->sec].addr + d->off, 8);
            RCC_wr(p + 8, (S->arch == RCC_X64 ? x64 : arm)[d->kind] | (uint64_t)sy << 32, 8);
            RCC_wr(p + 16, v, 8);
        }
    if (dynamic) {
        RCC_Sec *ds = &S->sec[sdynsym];
        for (i = 1; i < S->nlsym; i++) { /* values of the dynamic symbols */
            RCC_LSym *y = &S->lsym[i];
            char *p = ds->d.p + y->dyn * 24;
            if (!y->dyn || (RCC_isdyn(y) && !y->copy)) continue;
            RCC_wr(p + 6, 1, 2);
            RCC_wr(p + 8, RCC_symaddr_final(S, y) - (y->type == RCC_ST_TLS ? tlsaddr : 0), 8);
        }
#define RCC_DYN(tag, val) { RCC_putint(S, &dyn, tag, 8); RCC_putint(S, &dyn, val, 8); }
        for (i = 0; i < 2; i++) {
            RCC_Sym *y = RCC_intern(S, inits[i].sym);
            if (y->link && S->lsym[y->link - 1].sec > 0) RCC_DYN((uint64_t)inits[i].ty, RCC_symaddr_final(S, &S->lsym[y->link - 1]));
        }
        for (i = 0; i < 2; i++) {
            RCC_Sec *s = &S->sec[RCC_INITARR + i];
            if (s->d.n) { RCC_DYN((uint64_t)(25 + i), s->addr); RCC_DYN((uint64_t)(27 + i), s->d.n); }
        }
        RCC_DYN(4, S->sec[shash].addr);
        RCC_DYN(5, S->sec[sdynstr].addr);
        RCC_DYN(6, ds->addr);
        RCC_DYN(10, S->sec[sdynstr].d.n);
        RCC_DYN(11, 24);
        if (srela) { RCC_DYN(7, S->sec[srela].addr); RCC_DYN(8, S->sec[srela].d.n); RCC_DYN(9, 24); }
        if (sneed) { RCC_DYN(0x6ffffffe, S->sec[sneed].addr); RCC_DYN(0x6fffffff, (uint64_t)t.nneed); RCC_DYN(0x6ffffff0, S->sec[sver].addr); }
        if (!S->shared) RCC_DYN(21, 0);
#undef RCC_DYN
        memcpy(S->sec[sdyn].d.p, dyn.p, dyn.n);
    }
    /* headers */
    i = RCC_global(S, entry);
    en = &S->lsym[i];
    RCC_elfhdr(S, &o, S->pie ? 3 : 2, S->shared ? 0 : RCC_symaddr_final(S, en), 64, nph);
#define RCC_PHDR(type, fl, of, ad, fs, ms, al) { RCC_putint(S, &o, type, 4); RCC_putint(S, &o, fl, 4); RCC_putint(S, &o, of, 8); RCC_putint(S, &o, ad, 8); \
        RCC_putint(S, &o, ad, 8); RCC_putint(S, &o, fs, 8); RCC_putint(S, &o, ms, 8); RCC_putint(S, &o, al, 8); }
    if (sinterp) {
        RCC_Sec *s = &S->sec[sinterp];
        RCC_PHDR(6, 4, 64, base + 64, 56 * (uint64_t)nph, 56 * (uint64_t)nph, 8);
        RCC_PHDR(3, 4, s->foff, s->addr, s->d.n, s->d.n, 1);
    }
    for (i = 0; i < 3; i++) RCC_PHDR(1, i == 0 ? 4 : i == 1 ? 5 : 6, segoff[i], segaddr[i], segfile[i], segmem[i], page);
    if (dynamic) RCC_PHDR(2, 6, S->sec[sdyn].foff, S->sec[sdyn].addr, dyn.n + 16, dyn.n + 16, 8);
    if (tlsmem) RCC_PHDR(7, 4, tlsoff, tlsaddr, tlsfile, tlsmem, tlsal);
    if (seh) RCC_PHDR(0x6474e550, 4, S->sec[shdr].foff, S->sec[shdr].addr, S->sec[shdr].d.n, S->sec[shdr].d.n, 4);
    RCC_PHDR(0x6474e551, 6, 0, 0, 0, 0, 16);
#undef RCC_PHDR
    /* contents, then section headers for the benefit of tools */
    RCC_elfshdr(S, &h, &names, "", 0, 0, 0, 0, 0, 0, 0, 0, 0);
    for (r = 0; r <= 5; r++)
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            int ty = RCC_shtype(s);
            if (RCC_secrank(s) != r || !s->d.n) continue;
            if (!(s->flags & RCC_S_BSS)) { RCC_padto(S, &o, s->foff); RCC_put(S, &o, s->d.p, s->d.n); }
            if (i == sdynsym) ty = RCC_SHT_DYNSYM;
            if (i == sdynstr) ty = RCC_SHT_STRTAB;
            if (i == sdyn) ty = RCC_SHT_DYNAMIC;
            if (i == shash) ty = RCC_SHT_HASH;
            if (i == srela) ty = RCC_SHT_RELA;
            if (i == sver) ty = 0x6fffffff;
            if (i == sneed) ty = 0x6ffffffe;
            s->osec = nsh++;
            /* .dynstr directly follows .dynsym, which directly follows .hash */
            RCC_elfshdr(S, &h, &names, s->name, ty, RCC_shflags(s), s->addr, s->foff, s->d.n,
                        i == shash ? s->osec + 1 : i == sdynsym ? s->osec + 1 : i == sdyn || i == sneed ? S->sec[sdynstr].osec : i == srela || i == sver ? (dynamic ? S->sec[sdynsym].osec : 0) : 0,
                        i == sdynsym ? 1 : i == sneed ? t.nneed : 0, s->align, i == sdynsym || i == srela ? 24 : i == sdyn ? 16 : i == sver ? 2 : 0);
        }
    if (S->dbg) { /* -g keeps the full symbol table */
        int nl = 1, nstart;
        uint64_t at;
        RCC_putz(S, &str, "");
        RCC_elfsym(S, &sym, 0, 0, 0, 0, 0, 0, 0);
        for (r = 0; r < 2; r++) {
            for (i = 1; i < S->nlsym; i++) {
                RCC_LSym *y = &S->lsym[i];
                if ((y->bind != RCC_LOCAL) != r || y->sec <= 0 || !y->name[0] || y->name[0] == '.' || !y->type) continue;
                RCC_elfsym(S, &sym, (uint32_t)RCC_putz(S, &str, y->name), y->bind, y->type, 0, S->sec[y->sec].osec, RCC_symaddr_final(S, y), y->size);
                if (!r) nl++;
            }
        }
        nstart = nl;
        RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)8));
        at = RCC_put(S, &o, sym.p, sym.n);
        RCC_elfshdr(S, &h, &names, ".symtab", RCC_SHT_SYMTAB, 0, 0, at, sym.n, nsh + 1, nstart, 8, 24);
        at = RCC_put(S, &o, str.p, str.n);
        RCC_elfshdr(S, &h, &names, ".strtab", RCC_SHT_STRTAB, 0, 0, at, str.n, 0, 0, 1, 0);
        nsh += 2;
    }
    RCC_elfshdr(S, &h, &names, ".shstrtab", RCC_SHT_STRTAB, 0, 0, o.n, names.n + 10, 0, 0, 1, 0);
    RCC_put(S, &o, names.p, names.n);
    RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)8));
    RCC_wr(o.p + 40, o.n, 8);
    RCC_wr(o.p + 60, (uint64_t)nsh + 1, 2);
    RCC_wr(o.p + 62, (uint64_t)nsh, 2);
    RCC_put(S, &o, h.p, h.n);
    RCC_writefile(S, path, &o, 1);
    free(o.p); free(dyn.p); free(h.p); free(names.p); free(sym.p); free(str.p);
}

/* The C runtime's startup files and the libraries every program needs. */
static void RCC_libinit(RCC_State *S, int exe) {
    int i;
    RCC_runtime(S);
    if (S->nostdlib) return;
    if (exe && !S->shared) RCC_loadreq(S, S->pie ? "Scrt1.o" : "crt1.o");
    RCC_loadreq(S, "crti.o");
    RCC_EXT_LIBS(S)
    for (i = 0; i < 2; i++) { /* a static libc and libgcc need each other */
        RCC_loadlib(S, "c");
        RCC_loadopt(S, "libgcc.a");
        if (!S->staticlink) break;
        RCC_loadopt(S, "libgcc_eh.a");
    }
    RCC_loadreq(S, "crtn.o");
}
