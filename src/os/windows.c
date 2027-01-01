/* Windows: COFF objects, import libraries, PE programs and DLLs. */

enum { RCC_CF_CODE = 0x20, RCC_CF_DATA = 0x40, RCC_CF_BSS = 0x80, RCC_CF_COMDAT = 0x1000, RCC_CF_MANYREL = 0x1000000 };

static uint32_t RCC_coffflags(const RCC_Sec *s) {
    return s->flags & RCC_S_EXEC ? 0x60000000u | RCC_CF_CODE : s->flags & RCC_S_WRITE ? 0xc0000000u | (s->flags & RCC_S_BSS ? RCC_CF_BSS : RCC_CF_DATA) : 0x40000000u | RCC_CF_DATA;
}

static void RCC_coffname(RCC_State *S, RCC_Buf *b, RCC_Buf *str, const char *name) {
    size_t n = strlen(name);
    if (n <= 8) { RCC_put(S, b, name, n); RCC_put(S, b, NULL, 8 - n); return; }
    RCC_putint(S, b, 0, 4);
    RCC_putint(S, b, RCC_putz(S, str, name) + 4, 4); /* the string table starts with its own size */
}

static void RCC_coffsym(RCC_State *S, RCC_Buf *b, RCC_Buf *str, const char *name, uint64_t val, int sec, int fn, int cls, int aux) {
    RCC_coffname(S, b, str, name);
    RCC_putint(S, b, val, 4);
    RCC_putint(S, b, (uint64_t)sec, 2);
    RCC_putint(S, b, fn ? 0x20 : 0, 2);
    RCC_putint(S, b, (uint64_t)cls, 1);
    RCC_putint(S, b, (uint64_t)aux, 1);
}

static void RCC_coff_object(RCC_State *S, const char *path) {
    static const char *const names[] = {"", ".text", ".rdata", ".data", ".bss", ".tls$", ".tls$Y", ".ctors", ".dtors"};
    RCC_Buf o = {0}, h = {0}, sym = {0}, str = {0};
    int i, j, n = 0, nsec = 0;
    uint64_t at;
    for (i = 1; i < S->nsec; i++) /* no offset table here: a pointer for each symbol does the same */
        for (j = 0; j < S->sec[i].nrel; j++) {
            RCC_Rel *r = &S->sec[i].rel[j];
            int y = r->sym;
            if (r->type != RCC_R_GOTPCX) continue;
            if (!S->lsym[y].got) {
                uint64_t cell = RCC_secspace(S, RCC_RODATA, 8, 8);
                RCC_addrel(S, RCC_RODATA, cell, RCC_R_ABS64, y, 0);
                S->lsym[y].refd = 1;
                cell = (uint64_t)RCC_newsym(S, "", RCC_RODATA, cell, 0, RCC_LOCAL, 0);
                S->lsym[cell].refd = 1;
                S->lsym[y].got = (int)cell;
            }
            r = &S->sec[i].rel[j];
            r->type = RCC_R_PC32;
            r->sym = S->lsym[y].got;
        }
    RCC_EXT_SPLIT(S)
    for (i = 1; i < S->nsec; i++) if (S->sec[i].d.n || S->sec[i].nrel) S->sec[i].osec = ++nsec;
    if (nsec > 0xfeff) RCC_error(S, 0, "too many sections for a COFF file");
    n = RCC_EXT_COFFSECS(S, &sym, &str, n);
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        int sec = y->sec > 0 ? S->sec[y->sec].osec : 0;
        if ((y->sec == RCC_SEC_UNDEF && !y->refd) || (!y->refd && !strcmp(y->name, ".L"))) continue;
        if (y->bind == RCC_WEAK) { /* a weak alias of a private definition, or of nothing: address 0 */
            RCC_coffsym(S, &sym, &str, RCC_fmt(S, ".weak.%s", y->name), sec ? y->val : 0, sec ? sec : 0xffff, y->type == RCC_ST_FUNC, 3, 0);
            n++;
        }
        y->out = n;
        RCC_coffsym(S, &sym, &str, y->name, y->bind == RCC_WEAK ? 0 : y->val, y->bind == RCC_WEAK ? 0 : sec, y->type == RCC_ST_FUNC,
                    y->bind == RCC_LOCAL && sec ? 3 : y->bind == RCC_WEAK ? 105 : 2, y->bind == RCC_WEAK);
        n++;
        if (y->bind == RCC_WEAK) {
            RCC_putint(S, &sym, (uint64_t)n - 2, 4);
            RCC_putint(S, &sym, 3, 4);
            RCC_put(S, &sym, NULL, 10);
            n++;
        }
    }
    RCC_put(S, &o, NULL, 20 + 40 * (size_t)nsec);
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        size_t raw = o.n, rel;
        int many = s->nrel > 0xfffe;
        if (!s->osec || (!s->d.n && !s->nrel)) continue;
        if (!(s->flags & RCC_S_BSS)) RCC_put(S, &o, s->d.p, s->d.n);
        rel = o.n;
        if (many) { RCC_putint(S, &o, (uint64_t)s->nrel + 1, 4); RCC_put(S, &o, NULL, 6); }
        for (j = 0; j < s->nrel; j++) {
            RCC_Rel *r = &s->rel[j];
            int t = r->type == RCC_R_ABS64 ? 1 : r->type == RCC_R_ABS32 || r->type == RCC_R_ABS32S ? 2 : r->type == RCC_R_IMGREL ? 3 : r->type == RCC_R_SECREL ? 11 : 4;
            RCC_wr(o.p + raw + r->off, (uint64_t)(r->add + (t == 4 ? 4 : 0)), t == 1 ? 8 : 4); /* the addend is stored in place */
            RCC_putint(S, &o, r->off, 4);
            RCC_putint(S, &o, (uint64_t)S->lsym[r->sym].out, 4);
            RCC_putint(S, &o, (uint64_t)t, 2);
        }
        if (i < RCC_NSTDSEC || strlen(s->name) <= 8) RCC_coffname(S, &h, &str, i < RCC_NSTDSEC ? names[i] : s->name);
        else { RCC_coffname(S, &h, &str, RCC_fmt(S, "/%d", (int)RCC_putz(S, &str, s->name) + 4)); }
        RCC_put(S, &h, NULL, 8);
        RCC_putint(S, &h, s->d.n, 4);
        RCC_putint(S, &h, s->flags & RCC_S_BSS ? 0 : raw, 4);
        RCC_putint(S, &h, s->nrel ? rel : 0, 4);
        RCC_putint(S, &h, 0, 4);
        RCC_putint(S, &h, many ? 0xffff : (uint64_t)s->nrel, 2);
        RCC_putint(S, &h, 0, 2);
        RCC_putint(S, &h, RCC_coffflags(s) | (uint32_t)(RCC_log2((uint64_t)s->align) + 1) << 20 | (s->flags & RCC_S_COMDAT ? RCC_CF_COMDAT : 0) | (many ? RCC_CF_MANYREL : 0), 4);
    }
    at = RCC_put(S, &o, sym.p, sym.n);
    RCC_putint(S, &o, str.n + 4, 4);
    RCC_put(S, &o, str.p, str.n);
    RCC_wr(o.p, 0x8664, 2);
    RCC_wr(o.p + 2, (uint64_t)nsec, 2);
    RCC_wr(o.p + 8, at, 4);
    RCC_wr(o.p + 12, (uint64_t)n, 4);
    if (h.n) memcpy(o.p + 20, h.p, h.n);
    RCC_writefile(S, path, &o, 0);
    free(o.p); free(h.p); free(sym.p); free(str.p);
}

/* ---- reading ---- */

/* Declares that symbol sym is imp (or number ord) in a DLL, and __imp_sym the
   address of the pointer to it. Either may be the only one of interest. */
static void RCC_import(RCC_State *S, int lib, const char *sym, const char *imp, int ord) {
    int k = RCC_global(S, sym), p;
    RCC_LSym *y = &S->lsym[k];
    if (y->sec == RCC_SEC_UNDEF) {
        y->sec = RCC_SEC_DYN;
        y->type = RCC_ST_FUNC;
        y->lib = lib;
        y->impname = imp;
        y->ver = (uint16_t)ord;
    } else if (y->sec != RCC_SEC_DYN) { /* the program has its own: keep the import under another name */
        k = RCC_newsym(S, sym, RCC_SEC_DYN, 0, 0, RCC_LOCAL, RCC_ST_FUNC);
        S->lsym[k].lib = lib;
        S->lsym[k].impname = imp;
        S->lsym[k].ver = (uint16_t)ord;
    }
    p = RCC_global(S, RCC_fmt(S, "__imp_%s", sym));
    if (S->lsym[p].sec == RCC_SEC_UNDEF) { S->lsym[p].sec = RCC_SEC_IAT; S->lsym[p].val = (uint64_t)k; }
}

static const char *RCC_coffstr(RCC_State *S, const char *d, const char *p) {
    size_t n;
    if (!RCC_rd(p, 4)) return d + RCC_rd(d + 8, 4) + RCC_rd(d + 12, 4) * 18 + RCC_rd(p + 4, 4);
    for (n = 0; n < 8 && p[n]; n++) {}
    return RCC_strn(S, p, n);
}

/* Import library members made by GNU tools describe one function in sections
   named .idata$N. Returns the member's data for one of those, or NULL. */
static const char *RCC_idata(const char *d, int which) {
    int i, n = (int)RCC_rd(d + 2, 2);
    const char *h = d + 20 + RCC_rd(d + 16, 2);
    for (i = 0; i < n; i++, h += 40)
        if (!memcmp(h, ".idata$", 7) && h[7] == which && RCC_rd(h + 16, 4)) return d + RCC_rd(h + 20, 4);
    return NULL;
}

/* The name of the first undefined symbol that has the given text in it. */
static const char *RCC_coffundef(RCC_State *S, const char *d, const char *has) {
    uint32_t i, n = (uint32_t)RCC_rd(d + 12, 4);
    const char *p = d + RCC_rd(d + 8, 4), *s;
    for (i = 0; i < n; i += 1 + (uint8_t)p[i * 18 + 17])
        if (!RCC_rd(p + i * 18 + 12, 2) && strstr(s = RCC_coffstr(S, d, p + i * 18), has)) return s;
    return NULL;
}

/* A GNU import member names its DLL in two steps, through the library's first
   and last members. */
static int RCC_gnuimport(RCC_State *S, const char *path, const char *d) {
    const char *nm = RCC_idata(d, '6'), *thunk = RCC_idata(d, '5'), *s, *m, *dll = NULL, *p;
    uint32_t i, n = (uint32_t)RCC_rd(d + 12, 4);
    int lib;
    if (!thunk || !(s = RCC_coffundef(S, d, "_head_"))) return 0;
    m = RCC_armember(S, s);
    if (m && (s = RCC_coffundef(S, m, "_iname")) != NULL) m = RCC_armember(S, s);
    if (!m || !(dll = RCC_idata(m, '7'))) RCC_error(S, 0, "%s: damaged import library", path);
    lib = RCC_addlib(S, dll);
    p = d + RCC_rd(d + 8, 4);
    for (i = 0; i < n; i += 1 + (uint8_t)p[i * 18 + 17]) {
        s = RCC_coffstr(S, d, p + i * 18);
        if (RCC_rd(p + i * 18 + 12, 2) && p[i * 18 + 16] == 2 && !strncmp(s, "__imp_", 6)) RCC_import(S, lib, s + 6, nm ? nm + 2 : NULL, nm ? 0 : (int)RCC_rd(thunk, 2));
    }
    return 1;
}

/* Was the code dropped that these unwind tables belong to? Only the end of the
   section's name tells, from the '$' on. */
static int RCC_coffdropped(RCC_State *S, const char *d, int nsec, const int *map, const char *str, const char *end) {
    int i;
    for (i = 1; i <= nsec; i++) {
        const char *h = d + 20 + 40 * (i - 1), *nm;
        if (map[i] >= 0 || !(RCC_rd(h + 36, 4) & RCC_CF_CODE)) continue;
        nm = RCC_strn(S, h, h[7] ? 8 : strlen(h));
        if (nm[0] == '/') nm = str + strtoul(nm + 1, NULL, 10);
        if ((nm = strchr(nm, '$')) != NULL && !strcmp(nm, end)) return 1;
    }
    return 0;
}

static void RCC_loadcoff(RCC_State *S, const char *path, char *d, size_t n) {
    int nsec, i, *map, *sym;
    uint32_t nsym, k, j;
    uint64_t *base;
    const char *h, *p, *nm;
    if (n > 20 && !RCC_rd(d, 2) && RCC_rd(d + 2, 2) == 0xffff) { /* a short import, as in Microsoft's libraries */
        const char *s = d + 20, *dll = s + strlen(s) + 1;
        int how = (int)RCC_rd(d + 18, 2) >> 2 & 7;
        const char *imp = s;
        if (how >= 2) while (*imp == '_' || *imp == '?' || *imp == '@') imp++;
        RCC_import(S, RCC_addlib(S, dll), s, how ? imp : NULL, (int)RCC_rd(d + 16, 2));
        return;
    }
    if (n < 20 || RCC_rd(d, 2) != 0x8664) RCC_error(S, 0, "%s: unknown file format", path);
    if (S->inlib && RCC_gnuimport(S, path, d)) return;
    nsec = (int)RCC_rd(d + 2, 2);
    nsym = (uint32_t)RCC_rd(d + 12, 4);
    if ((uint64_t)nsym * 18 + RCC_rd(d + 8, 4) > n || 20 + (size_t)nsec * 40 > n) RCC_error(S, 0, "%s: damaged file", path);
    p = d + RCC_rd(d + 8, 4);
    map = RCC_alloc(S, &S->perm, (size_t)(nsec + 1) * sizeof *map);
    base = RCC_alloc(S, &S->perm, (size_t)(nsec + 1) * sizeof *base);
    sym = RCC_alloc(S, &S->perm, (size_t)(nsym + 1) * sizeof *sym);
    /* a COMDAT section is dropped if its symbol, the second one that is in it, has a definition */
    for (k = 0; k < nsym; k += 1 + (uint8_t)p[k * 18 + 17]) {
        int s = (int)RCC_rd(p + k * 18 + 12, 2);
        if (s <= 0 || s > nsec || !(RCC_rd(d + 20 + (s - 1) * 40 + 36, 4) & RCC_CF_COMDAT)) continue;
        if (p[k * 18 + 16] == 3 && p[k * 18 + 17]) { /* the section's own symbol */
            if (p[k * 18 + 18 + 14] == 5 && map[RCC_rd(p + k * 18 + 18 + 12, 2)] < 0) map[s] = -1;
        } else if (p[k * 18 + 16] == 2 && !map[s]) {
            RCC_Sym *y = RCC_intern(S, RCC_coffstr(S, d, p + k * 18));
            map[s] = y->link && S->lsym[y->link - 1].sec > 0 ? -1 : 0;
        }
    }
    for (i = 1, h = d + 20; i <= nsec; i++, h += 40) {
        uint32_t fl = (uint32_t)RCC_rd(h + 36, 4), size = (uint32_t)RCC_rd(h + 16, 4), raw = (uint32_t)RCC_rd(h + 20, 4);
        int al = fl >> 20 & 15 ? 1 << ((fl >> 20 & 15) - 1) : 1, f, to;
        nm = RCC_strn(S, h, h[7] ? 8 : strlen(h));
        if (nm[0] == '/') nm = d + RCC_rd(d + 8, 4) + nsym * 18 + strtoul(nm + 1, NULL, 10);
        if (!strncmp(nm, ".pdata", 6) || !strncmp(nm, ".xdata", 6)) {
            if (!RCC_EXT_UNWIND || (nm[6] == '$' && RCC_coffdropped(S, d, nsec, map, p + nsym * 18, nm + 6))) map[i] = -1;
            else nm = nm[1] == 'p' ? ".pdata" : ".xdata";
        }
        if (map[i] < 0 || fl & 0xa00 || !strncmp(nm, ".debug", 6) || !strncmp(nm, ".rsrc", 5) || !strcmp(nm, ".eh_frame")) { map[i] = map[i] < 0 ? -1 : 0; continue; }
        f = (fl & RCC_CF_CODE ? RCC_S_EXEC : 0) | (fl & 0x80000000u ? RCC_S_WRITE : 0) | (fl & RCC_CF_BSS ? RCC_S_BSS : 0);
        if (!strncmp(nm, ".tls", 4)) to = f & RCC_S_BSS ? RCC_TBSS : RCC_TDATA;
        else if (!strncmp(nm, ".ctors", 6)) to = RCC_INITARR;
        else if (!strncmp(nm, ".dtors", 6)) to = RCC_FINIARR;
        else if (!strncmp(nm, ".rdata", 6)) to = RCC_RODATA;
        else if (f & RCC_S_BSS) to = RCC_BSS;
        else to = RCC_findsec(S, nm, f, al);
        map[i] = to;
        base[i] = RCC_secspace(S, to, size, al);
        if (S->sec[to].flags & RCC_S_BSS || !raw) continue;
        if ((uint64_t)raw + size > n) RCC_error(S, 0, "%s: damaged file", path);
        memcpy(S->sec[to].d.p + base[i], d + raw, size);
    }
    for (k = 0; k < nsym; k += 1 + (uint8_t)p[k * 18 + 17]) {
        const char *q = p + k * 18;
        int s = (int)RCC_rd(q + 12, 2), cls = (uint8_t)q[16], type = RCC_rd(q + 14, 2) == 0x20 ? RCC_ST_FUNC : RCC_ST_NONE, sec = s > 0 && s <= nsec ? map[s] : 0;
        uint64_t val = RCC_rd(q + 8, 4) + (s > 0 && s <= nsec ? base[s] : 0);
        if (s > 0xfeff) s -= 0x10000; /* -1: absolute, -2: for debuggers */
        if (s == -2) continue;
        nm = RCC_coffstr(S, d, q);
        if (sec == RCC_TDATA || sec == RCC_TBSS) type = RCC_ST_TLS;
        if ((cls == 3 || cls == 6) && sec < 0) continue; /* the jump table of a dropped function may name it */
        if (cls == 3 || cls == 6) { sym[k] = RCC_newsym(S, nm, s == -1 ? RCC_SEC_ABS : sec > 0 ? sec : 0, val, 0, RCC_LOCAL, type); continue; }
        if (cls != 2 && cls != 105) continue;
        sym[k] = RCC_global(S, nm);
        if (cls == 105) {
            RCC_GROW(S, S->weakal, S->nweakal, S->cweakal);
            S->weakal[S->nweakal++] = sym[k]; /* the default is filled in below */
            if (S->lsym[sym[k]].sec == RCC_SEC_UNDEF && !S->lsym[sym[k]].refd) S->lsym[sym[k]].bind = RCC_WEAK;
            S->lsym[sym[k]].refd = 1;
        } else if (s == -1) RCC_define_lsym(S, sym[k], RCC_SEC_ABS, val, 0, RCC_GLOBAL, 0, path);
        else if (s > 0) { if (sec > 0) { RCC_define_lsym(S, sym[k], sec, val, 0, RCC_rd(d + 20 + (s - 1) * 40 + 36, 4) & RCC_CF_COMDAT ? RCC_WEAK : RCC_GLOBAL, type, path); S->lsym[sym[k]].fromlib = (uint8_t)S->inlib; } }
        else if (val) { /* common */
            RCC_LSym *y = &S->lsym[sym[k]];
            if (y->sec == RCC_SEC_UNDEF) { y->sec = RCC_SEC_COMMON; y->size = val; y->val = 32; }
            else if (y->sec == RCC_SEC_COMMON && val > y->size) y->size = val;
        } else {
            if (S->lsym[sym[k]].sec == RCC_SEC_UNDEF) S->lsym[sym[k]].bind = RCC_GLOBAL;
            S->lsym[sym[k]].refd = 1;
        }
    }
    for (k = 0; k < nsym; k += 1 + (uint8_t)p[k * 18 + 17])
        if ((uint8_t)p[k * 18 + 16] == 105) {
            int def = sym[RCC_rd(p + k * 18 + 18, 4)];
            RCC_GROW(S, S->weakal, S->nweakal, S->cweakal);
            for (i = S->nweakal; S->weakal[i - 1] != sym[k]; i--) {}
            memmove(S->weakal + i + 1, S->weakal + i, (size_t)(S->nweakal++ - i) * sizeof *S->weakal);
            S->weakal[i] = -def; /* negative: the default of the entry before it */
            S->lsym[def].refd = 1;
        }
    for (i = 1, h = d + 20; i <= nsec; i++, h += 40) {
        const char *r = d + RCC_rd(h + 24, 4);
        uint32_t cnt = (uint32_t)RCC_rd(h + 32, 2);
        if (map[i] <= 0) continue;
        if (RCC_rd(h + 36, 4) & RCC_CF_MANYREL && cnt == 0xffff) { cnt = (uint32_t)RCC_rd(r, 4) - 1; r += 10; }
        for (j = 0; j < cnt; j++, r += 10) {
            int t = (int)RCC_rd(r + 8, 2), sy = sym[RCC_rd(r + 4, 4) < nsym ? RCC_rd(r + 4, 4) : 0], ty;
            uint64_t off = base[i] + RCC_rd(r, 4);
            char *at = S->sec[map[i]].d.p + off;
            int64_t add;
            if (!t || !sy) continue;
            add = t == 1 ? (int64_t)RCC_rd(at, 8) : (int32_t)RCC_rd(at, 4);
            if (t >= 4 && t <= 9) { ty = RCC_R_PC32; add -= t; }
            else ty = t == 1 ? RCC_R_ABS64 : t == 2 ? RCC_R_ABS32 : t == 3 ? RCC_R_IMGREL : t == 11 ? RCC_R_SECREL : 0;
            if (!ty) RCC_error(S, 0, "%s: unsupported relocation type %d", path, t);
            RCC_addrel(S, map[i], off, ty, sy, add);
        }
    }
}

/* ---- DLLs used directly ---- */

static char *RCC_rva(char *d, uint32_t rva) {
    char *pe = d + RCC_rd(d + 60, 4), *s = pe + 24 + RCC_rd(pe + 20, 2);
    int n = (int)RCC_rd(pe + 6, 2);
    for (; n--; s += 40) if (rva >= RCC_rd(s + 12, 4) && rva < RCC_rd(s + 12, 4) + RCC_rd(s + 16, 4)) return d + RCC_rd(s + 20, 4) + (rva - RCC_rd(s + 12, 4));
    return NULL;
}

static void RCC_loaddll(RCC_State *S, const char *path, char *d) {
    char *pe = d + RCC_rd(d + 60, 4), *e = RCC_rva(d, (uint32_t)RCC_rd(pe + 24 + 112, 4));
    int l;
    if (!e) RCC_error(S, 0, "%s: the DLL exports nothing", path);
    l = RCC_addlib(S, RCC_rva(d, (uint32_t)RCC_rd(e + 12, 4)));
    S->dlls[l].data = d;
    S->dlls[l].path = path;
}

static void RCC_pe_bind(RCC_State *S) {
    int i, k, n = S->nlsym;
    for (k = 0; k < S->ndll; k++) {
        char *d = S->dlls[k].data, *e;
        if (!d) continue;
        e = RCC_rva(d, (uint32_t)RCC_rd(d + RCC_rd(d + 60, 4) + 24 + 112, 4));
        for (i = 1; i < n; i++) {
            RCC_LSym *y = &S->lsym[i];
            const char *want = y->name;
            uint32_t lo = 0, hi = (uint32_t)RCC_rd(e + 24, 4);
            char *names = RCC_rva(d, (uint32_t)RCC_rd(e + 32, 4));
            if (y->sec != RCC_SEC_UNDEF || !y->refd || y->bind == RCC_LOCAL) continue;
            if (!strncmp(want, "__imp_", 6)) want += 6;
            while (lo < hi) { /* the names are sorted */
                uint32_t m = (lo + hi) / 2;
                int c = strcmp(want, RCC_rva(d, (uint32_t)RCC_rd(names + m * 4, 4)));
                if (!c) { RCC_import(S, k, want, want, 0); break; }
                if (c < 0) hi = m; else lo = m + 1;
            }
        }
    }
}

/* ---- programs and DLLs ---- */

/* rcc has its own startup code, so it needs no object files from a C runtime. */
static const char RCC_winstart[] =
    "typedef void F(void); extern F *__init_array_start[], *__init_array_end[], *__fini_array_start[], *__fini_array_end[];\n"
    "static void fini(void) { F **p = __fini_array_end; while (p > __fini_array_start) (*--p)(); }\n"
    "static void init(void) { F **p = __init_array_start; while (p < __init_array_end) (*p++)(); }\n"
    "#ifdef DLL\n"
    "static F *at[64]; static int nat;\n"
    "int atexit(F *f) { if (nat == 64) return -1; at[nat++] = f; return 0; }\n"
    "__attribute__((weak)) int DllMain(void *h, unsigned r, void *p) { return 1; }\n"
    "int DllMainCRTStartup(void *h, unsigned r, void *p) { int k; if (r == 1) init(); k = DllMain(h, r, p); if (!r) { while (nat) at[--nat](); fini(); } return k; }\n"
    "#else\n"
    "int main(int, char **, char **); void exit(int); int _crt_atexit(F *); void __set_app_type(int); void _fpreset(void);\n"
    "int __getmainargs(int *, char ***, char ***, int, int *);\n"
    "void __main(void) {}\nint atexit(F *f) { return _crt_atexit(f); }\n"
    "void mainCRTStartup(void) { int n, m = 0; char **a, **e; _fpreset(); __set_app_type(APP); __getmainargs(&n, &a, &e, 0, &m); atexit(fini); init(); n = main(n, a, e); END; exit(n); }\n"
    "#endif\n";


static void RCC_crtlibs(RCC_State *S) {
    static const char *const libs[] = {"mingwex", "mingw32", "gcc", "msvcrt", "moldname", "kernel32"};
    int i, k;
    for (k = 0; k < 2; k++) /* they need each other */
        for (i = 0; i < 6; i++) if (!RCC_loadopt(S, RCC_fmt(S, "lib%s.a", libs[i])) && i >= 3 && i != 4) RCC_loadopt(S, RCC_fmt(S, "%s.lib", i == 3 ? "ucrt" : libs[i]));
}

static void RCC_winlibs(RCC_State *S, int exe) {
    if (S->nostdlib) return;
    if (exe) {
        RCC_Buf defs = S->defs;
        memset(&S->defs, 0, sizeof S->defs);
        RCC_puts(S, &S->defs, S->shared ? "#define DLL 1\n" : S->subsystem == 2 ? "#define APP 2\n" : "#define APP 1\n");
        RCC_puts(S, &S->defs, RCC_EXT_WINDEFS);
        RCC_dosource(S, "<startup>", RCC_winstart);
        RCC_EXT_WINSTART(S)
        free(S->defs.p);
        S->defs = defs;
    }
    RCC_EXT_LIBS(S)
    RCC_crtlibs(S);
}

/* Gives every imported symbol a slot in the import address table, grouped by
   DLL, and builds the import directory. Returns its section. */
static int RCC_imports(RCC_State *S) {
    int l, i, n, dir, pass, slot;
    RCC_LSym *y;
    S->gotsec = RCC_newsec(S, ".got", RCC_S_WRITE, 8);
    S->pltsec = RCC_newsec(S, ".plt", RCC_S_EXEC, 16);
    dir = RCC_newsec(S, ".idata", 0, 8);
    slot = RCC_newsym(S, "", S->gotsec, 0, 0, RCC_LOCAL, 0);
    for (i = 1; i < S->nlsym; i++) if (S->lsym[i].sec == RCC_SEC_IAT && S->lsym[i].refd) S->lsym[S->lsym[i].val].refd = 1;
    for (l = 0; l < S->ndll; l++) {
        for (n = 0, i = 1; i < S->nlsym; i++) n += S->lsym[i].sec == RCC_SEC_DYN && S->lsym[i].lib == l && S->lsym[i].refd;
        S->dlls[l].used = n;
        if (n) RCC_secspace(S, dir, 20, 4);
    }
    RCC_secspace(S, dir, 20, 4); /* an empty entry ends the directory */
    for (l = 0, n = 0; l < S->ndll; l++) {
        uint64_t ilt, iat, at;
        int cnt = S->dlls[l].used, d0 = S->nlsym;
        if (!cnt) continue;
        ilt = RCC_secspace(S, dir, 8 * ((uint64_t)cnt + 1), 8);
        iat = RCC_secspace(S, S->gotsec, 8 * ((uint64_t)cnt + 1), 8);
        RCC_newsym(S, "", dir, 0, 0, RCC_LOCAL, 0);
        RCC_addrel(S, dir, (uint64_t)n * 20, RCC_R_IMGREL, d0, (int64_t)ilt);
        RCC_addrel(S, dir, (uint64_t)n * 20 + 16, RCC_R_IMGREL, slot, (int64_t)iat);
        at = RCC_putz(S, &S->sec[dir].d, S->dlls[l].name);
        RCC_addrel(S, dir, (uint64_t)n * 20 + 12, RCC_R_IMGREL, d0, (int64_t)at);
        n++;
        for (i = 1; i < d0; i++) {
            y = &S->lsym[i];
            if (y->sec != RCC_SEC_DYN || y->lib != l || !y->refd) continue;
            y->got = (int)(iat / 8) + 1;
            if (y->impname) {
                if (S->sec[dir].d.n & 1) RCC_put(S, &S->sec[dir].d, NULL, 1);
                at = RCC_put(S, &S->sec[dir].d, NULL, 2); /* hint */
                RCC_putz(S, &S->sec[dir].d, y->impname);
                for (pass = 0; pass < 2; pass++) RCC_addrel(S, pass ? dir : S->gotsec, pass ? ilt : iat, RCC_R_IMGREL, d0, (int64_t)at);
            } else {
                RCC_wr(S->sec[dir].d.p + ilt, (uint64_t)1 << 63 | y->ver, 8);
                RCC_wr(S->sec[S->gotsec].d.p + iat, (uint64_t)1 << 63 | y->ver, 8);
            }
            ilt += 8;
            iat += 8;
        }
    }
    for (i = 1; i < S->nlsym; i++) {
        y = &S->lsym[i];
        if (y->sec != RCC_SEC_IAT) continue;
        y->sec = S->gotsec;
        y->val = y->refd ? (uint64_t)(S->lsym[y->val].got - 1) * 8 : 0;
    }
    return dir;
}

/* The export directory: what is marked dllexport, or else every global that
   does not come from a library. */
static int RCC_exports(RCC_State *S, const char *path) {
    int i, n = 0, any = 0, dir = RCC_newsec(S, ".edata", 0, 8), self = RCC_newsym(S, "", dir, 0, 0, RCC_LOCAL, 0);
    RCC_Export *v = RCC_alloc(S, &S->perm, (size_t)S->nlsym * sizeof *v);
    RCC_Buf *b = &S->sec[dir].d;
    const char *base = path;
    for (; *path; path++) if (*path == '/' || *path == '\\') base = path + 1;
    for (i = 1; i < S->nlsym; i++) any |= S->lsym[i].exported;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->bind == RCC_LOCAL || y->sec <= 0 || y->hidden || (any ? !y->exported : y->fromlib) || !strncmp(y->name, "Dll", 3) || !strncmp(y->name, "__", 2)) continue;
        v[n].name = y->name;
        v[n++].sym = i;
    }
    qsort(v, (size_t)n, sizeof *v, RCC_expcmp);
    RCC_put(S, b, NULL, 40 + 10 * (size_t)n);
    RCC_wr(b->p + 16, 1, 4); /* first ordinal */
    RCC_wr(b->p + 20, (uint64_t)n, 4);
    RCC_wr(b->p + 24, (uint64_t)n, 4);
    RCC_addrel(S, dir, 12, RCC_R_IMGREL, self, (int64_t)RCC_putz(S, b, base));
    RCC_addrel(S, dir, 28, RCC_R_IMGREL, self, 40);
    RCC_addrel(S, dir, 32, RCC_R_IMGREL, self, 40 + 4 * n);
    RCC_addrel(S, dir, 36, RCC_R_IMGREL, self, 40 + 8 * n);
    for (i = 0; i < n; i++) {
        RCC_addrel(S, dir, 40 + 4 * (uint64_t)i, RCC_R_IMGREL, v[i].sym, 0);
        RCC_addrel(S, dir, 40 + 4 * (uint64_t)(n + i), RCC_R_IMGREL, self, (int64_t)RCC_putz(S, b, v[i].name));
        RCC_wr(b->p + 40 + 8 * n + 2 * i, (uint64_t)i, 2);
    }
    return dir;
}

static int RCC_rvacmp(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* Lists the places to adjust when the image is not loaded where it prefers. */
static void RCC_baserelocs(RCC_State *S, RCC_Buf *b, uint64_t base) {
    uint32_t *v = RCC_alloc(S, &S->perm, (size_t)(S->ndr + 1) * sizeof *v), page = 0;
    int i;
    size_t head = 0;
    for (i = 0; i < S->ndr; i++) v[i] = (uint32_t)(S->sec[S->dr[i].sec].addr + S->dr[i].off - base);
    qsort(v, (size_t)S->ndr, sizeof *v, RCC_rvacmp);
    for (i = 0; i <= S->ndr; i++) {
        if (i == S->ndr || !i || v[i] >> 12 != page) {
            if (b->n > head) {
                if (b->n & 2) RCC_putint(S, b, 0, 2);
                RCC_wr(b->p + head + 4, b->n - head, 4);
            }
            if (i == S->ndr) break;
            head = b->n;
            page = v[i] >> 12;
            RCC_putint(S, b, (uint64_t)page << 12, 4);
            RCC_putint(S, b, 0, 4);
        }
        RCC_putint(S, b, 0xa000 | (v[i] & 4095), 2);
    }
}

/* Replaces weak aliases that nothing defined by their defaults. */
static void RCC_weakdefaults(RCC_State *S) {
    int i;
    for (i = 0; i + 1 < S->nweakal; i++) {
        RCC_LSym *y = &S->lsym[S->weakal[i] > 0 ? S->weakal[i] : 0], *d;
        if (S->weakal[i] <= 0 || S->weakal[i + 1] > 0 || y->sec != RCC_SEC_UNDEF) continue;
        d = &S->lsym[-S->weakal[i + 1]];
        if (d->sec == RCC_SEC_ABS && !d->val) { y->bind = RCC_WEAK; continue; } /* missing, and that's fine */
        y->sec = d->sec; y->val = d->val; y->type = d->type; y->lib = d->lib; y->impname = d->impname; y->ver = d->ver;
    }
}

/* Code compiled for a DLL may turn out to be linked with the definition itself:
   make the import pointers that nothing provides. */
static void RCC_ownimports(RCC_State *S) {
    int i, k, n = S->nlsym;
    for (i = 1; i < n; i++) {
        RCC_Sym *y;
        if (S->lsym[i].sec != RCC_SEC_UNDEF || !S->lsym[i].refd || strncmp(S->lsym[i].name, "__imp_", 6)) continue;
        y = RCC_intern(S, S->lsym[i].name + 6);
        if (!y->link || S->lsym[k = y->link - 1].sec <= 0) continue;
        S->lsym[i].val = RCC_secspace(S, RCC_DATA, 8, 8);
        S->lsym[i].sec = RCC_DATA;
        RCC_addrel(S, RCC_DATA, S->lsym[i].val, RCC_R_ABS64, k, 0);
    }
}

static int RCC_groupcmp(const void *a, const void *b) {
    const RCC_Sec *x = *(RCC_Sec *const *)a, *y = *(RCC_Sec *const *)b;
    int c = strcmp(x->name, y->name);
    return c ? c : x < y ? -1 : 1;
}

/* The C runtime finds the ends of its lists of functions by their names: the
   sections .CRT$* must follow each other in that order. Returns the symbol of the
   first function in .CRT$XL*, to be called when threads start and end, or 0. */
static int RCC_crtlists(RCC_State *S) {
    RCC_Sec **v = RCC_alloc(S, &S->perm, (size_t)S->nsec * sizeof *v);
    uint64_t *base = RCC_alloc(S, &S->perm, (size_t)S->nsec * sizeof *base), first = 0;
    int i, j, k, n = 0, to, last = -1, any = 0;
    for (i = RCC_NSTDSEC; i < S->nsec; i++) if (!strncmp(S->sec[i].name, ".CRT$", 5)) n++;
    if (!n) return 0;
    to = RCC_newsec(S, ".CRT", RCC_S_WRITE, 8); /* may move S->sec */
    for (i = RCC_NSTDSEC, n = 0; i < to; i++) if (!strncmp(S->sec[i].name, ".CRT$", 5)) v[n++] = &S->sec[i];
    qsort(v, (size_t)n, sizeof *v, RCC_groupcmp);
    for (i = 0; i < n; i++) if (!strncmp(v[i]->name, ".CRT$XL", 7)) last = i;
    for (i = 0; i < n; i++) {
        RCC_Sec *s = v[i];
        uint64_t at = base[s - S->sec] = RCC_secspace(S, to, s->d.n, 8);
        if (s->d.n) memcpy(S->sec[to].d.p + at, s->d.p, s->d.n);
        for (j = 0; j < s->nrel; j++) {
            RCC_Rel r = s->rel[j];
            RCC_addrel(S, to, at + r.off, r.type, r.sym, r.add);
            if (!strncmp(s->name, ".CRT$XL", 7) && (!any || at + r.off < first)) { first = at + r.off; any = 1; }
        }
        s->nrel = 0;
        s->d.n = 0;
        if (i == last) RCC_secspace(S, to, 8, 8); /* the end of the list */
    }
    for (k = 1; k < S->nlsym; k++) {
        RCC_LSym *y = &S->lsym[k];
        if (y->sec >= RCC_NSTDSEC && y->sec < to && !strncmp(S->sec[y->sec].name, ".CRT$", 5)) { y->val += base[y->sec]; y->sec = to; }
    }
    return any ? RCC_newsym(S, "", to, first, 0, RCC_LOCAL, 0) : 0;
}

static void *RCC_hostsym(RCC_State *S, const char *name);
static void RCC_ownexit(RCC_State *S, int need);

/* Running from memory: what mingw-w64 has in no DLL, such as its printf. */
static void RCC_memlibs(RCC_State *S) {
    int i, at;
    for (i = 1; i < S->nlsym && !(S->lsym[i].sec == RCC_SEC_UNDEF && S->lsym[i].refd && !RCC_hostsym(S, S->lsym[i].name)); i++) {}
    if (i == S->nlsym || S->nostdlib) return;
    at = RCC_global(S, "atexit"); /* the library uses it too; this may move S->lsym */
    RCC_ownexit(S, S->lsym[at].sec == RCC_SEC_UNDEF);
    RCC_crtlibs(S);
    RCC_ownimports(S);
    for (i = 1; i < S->nlsym; i++)
        if (S->lsym[i].sec == RCC_SEC_IAT) {
            int k = (int)S->lsym[i].val;
            S->lsym[i].val = RCC_secspace(S, RCC_DATA, 8, 8);
            S->lsym[i].sec = RCC_DATA;
            RCC_addrel(S, RCC_DATA, S->lsym[i].val, RCC_R_ABS64, k, 0);
            S->lsym[k].refd |= S->lsym[i].refd;
        }
}

static void RCC_pe_exe(RCC_State *S, const char *path) {
    static const char *const names[] = {".rdata", ".text", ".data", ".reloc"};
    static const uint32_t flags[] = {0x40000040, 0x60000020, 0xc0000040, 0x42000040};
    RCC_Buf o = {0}, rel = {0};
    int i, r, g, dir, edir = 0, tls = 0, seg = -1, entry, calls;
    uint64_t base = S->shared ? 0x180000000 : 0x140000000, addr = base + 0x1000, off = 0x400, va[4] = {0}, foff[4] = {0}, fsz[4] = {0}, msz[4] = {0}, tstart = 0, tend = 0, tzero = 0;
    char *h;
    S->pie = 1;
    RCC_runtime(S);
    RCC_winlibs(S, 1);
    RCC_pe_bind(S);
    RCC_weakdefaults(S);
    RCC_commons(S);
    RCC_ownimports(S);
    RCC_boundaries(S);
    { static const char *const bases[] = {"__ImageBase", "__image_base__"}; for (i = 0; i < 2; i++) RCC_special(S, bases[i], RCC_SEC_ABS, base); }
    calls = RCC_crtlists(S);
    if (calls || S->sec[RCC_TDATA].d.n + S->sec[RCC_TBSS].d.n) { /* the directory for thread-local data */
        tls = RCC_newsec(S, ".tlsdir", 0, 8);
        RCC_secspace(S, tls, 40, 8);
        i = RCC_global(S, "_tls_index");
        if (S->lsym[i].sec == RCC_SEC_UNDEF) { S->lsym[i].val = RCC_secspace(S, RCC_BSS, 4, 4); S->lsym[i].sec = RCC_BSS; }
        RCC_addrel(S, tls, 16, RCC_R_ABS64, i, 0);
        if (!calls) calls = RCC_newsym(S, "", RCC_RODATA, RCC_secspace(S, RCC_RODATA, 8, 8), 0, RCC_LOCAL, 0); /* an empty list */
        RCC_addrel(S, tls, 24, RCC_R_ABS64, calls, 0);
    }
    if (S->shared) edir = RCC_exports(S, path);
    dir = RCC_imports(S);
    RCC_scanrels(S, 0);
    entry = RCC_global(S, S->entry ? S->entry : S->shared ? "DllMainCRTStartup" : "mainCRTStartup");
    if (!S->nostdlib) S->lsym[entry].refd = 1;
    RCC_checkundef(S);
    for (r = 0; r <= 5; r++) {
        g = r < 2 ? r : 2;
        if (g != seg) {
            addr = RCC_ALIGN(addr, (uint64_t)4096);
            off = RCC_ALIGN(off, (uint64_t)512);
            va[g] = addr;
            foff[g] = off;
            seg = g;
        }
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            if (RCC_secrank(s) != r) continue;
            addr = RCC_ALIGN(addr, (uint64_t)s->align);
            s->addr = addr;
            if (r == 3) { /* thread-local zeroes exist only in each thread's copy */
                tzero = s->d.n;
                s->addr = tend = RCC_ALIGN(tend ? tend : tstart, (uint64_t)s->align);
                continue;
            }
            if (r == 2 && !tstart) tstart = addr;
            addr += s->d.n;
            if (r == 2) tend = addr;
        }
        if (r != 5) fsz[g] = addr - va[g];
        msz[g] = addr - va[g];
        if (r != 5) off = foff[g] + RCC_ALIGN(fsz[g], (uint64_t)512);
    }
    S->tlsend = tstart;
    RCC_applyrels(S, base);
    if (tls) {
        char *t = S->sec[tls].d.p;
        RCC_wr(t, tstart, 8);
        RCC_wr(t + 8, tend, 8);
        RCC_wr(t + 32, tzero, 4);
        RCC_dynrel(S, RCC_DR_RELATIVE, tls, 0, 0, 0);
        RCC_dynrel(S, RCC_DR_RELATIVE, tls, 8, 0, 0);
    }
    RCC_baserelocs(S, &rel, base);
    va[3] = RCC_ALIGN(addr, (uint64_t)4096);
    foff[3] = RCC_ALIGN(off, (uint64_t)512);
    fsz[3] = msz[3] = rel.n;
    RCC_put(S, &o, NULL, 0x400);
    h = o.p;
    h[0] = 'M'; h[1] = 'Z';
    RCC_wr(h + 60, 64, 4);
    memcpy(h + 64, "PE\0", 4);
    RCC_wr(h + 68, 0x8664, 2);
    RCC_wr(h + 70, rel.n ? 4 : 3, 2);
    RCC_wr(h + 84, 240, 2);
    RCC_wr(h + 86, S->shared ? 0x2022 : 0x22, 2);
    h += 88; /* the "optional" header */
    RCC_wr(h, 0x20b, 2);
    RCC_wr(h + 4, RCC_ALIGN(fsz[1], (uint64_t)512), 4);
    RCC_wr(h + 8, RCC_ALIGN(fsz[0], (uint64_t)512) + RCC_ALIGN(fsz[2], (uint64_t)512), 4);
    if (S->lsym[entry].sec > 0) RCC_wr(h + 16, RCC_symaddr_final(S, &S->lsym[entry]) - base, 4);
    RCC_wr(h + 20, va[1] - base, 4);
    RCC_wr(h + 24, base, 8);
    RCC_wr(h + 32, 4096, 4);
    RCC_wr(h + 36, 512, 4);
    RCC_wr(h + 40, 6, 2); /* Windows Vista or later */
    RCC_wr(h + 48, 6, 2);
    RCC_wr(h + 56, RCC_ALIGN(va[3] + msz[3], (uint64_t)4096) - base, 4);
    RCC_wr(h + 60, 0x400, 4);
    RCC_wr(h + 68, S->subsystem ? (uint64_t)S->subsystem : 3, 2);
    RCC_wr(h + 70, 0x8160, 2); /* any address, no execution of data, terminal server aware */
    RCC_wr(h + 72, 0x800000, 8); /* stack: 8 MiB, as on Linux */
    RCC_wr(h + 80, 0x1000, 8);
    RCC_wr(h + 88, 0x100000, 8);
    RCC_wr(h + 96, 0x1000, 8);
    RCC_wr(h + 108, 16, 4);
    if (edir) { RCC_wr(h + 112, S->sec[edir].addr - base, 4); RCC_wr(h + 116, S->sec[edir].d.n, 4); }
    RCC_wr(h + 120, S->sec[dir].addr - base, 4);
    RCC_wr(h + 124, S->sec[dir].d.n, 4);
    if (rel.n) { RCC_wr(h + 152, va[3] - base, 4); RCC_wr(h + 156, rel.n, 4); }
    if (tls) { RCC_wr(h + 184, S->sec[tls].addr - base, 4); RCC_wr(h + 188, 40, 4); }
    RCC_EXT_PDATA(S, h + 136, base)
    h += 240;
    for (i = 0; i < (rel.n ? 4 : 3); i++, h += 40) {
        memcpy(h, names[i], strlen(names[i]));
        RCC_wr(h + 8, msz[i] ? msz[i] : 1, 4);
        RCC_wr(h + 12, va[i] - base, 4);
        RCC_wr(h + 16, RCC_ALIGN(fsz[i], (uint64_t)512), 4);
        RCC_wr(h + 20, fsz[i] ? foff[i] : 0, 4);
        RCC_wr(h + 36, flags[i], 4);
    }
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        g = RCC_secrank(s);
        if (g == 3 || g == 5 || g > 5 || !s->d.n) continue;
        g = g < 2 ? g : 2;
        s->foff = foff[g] + s->addr - va[g];
        if (o.n < s->foff + s->d.n) RCC_padto(S, &o, s->foff + s->d.n);
        memcpy(o.p + s->foff, s->d.p, s->d.n);
    }
    if (rel.n) { RCC_padto(S, &o, foff[3]); RCC_put(S, &o, rel.p, rel.n); }
    RCC_padto(S, &o, RCC_ALIGN(o.n, (size_t)512));
    RCC_writefile(S, path, &o, 1);
    free(o.p); free(rel.p);
}
