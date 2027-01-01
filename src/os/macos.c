/* macOS on arm64: Mach-O objects, text stubs (.tbd), programs and dylibs. */

enum { RCC_MO_EXT = 1, RCC_MO_SECT = 14, RCC_MO_PEXT = 16, RCC_MH_OBJECT = 1, RCC_MH_EXECUTE = 2, RCC_MH_DYLIB = 6 };

/* Segment, section name and flags of a section. A section named by the user
   may contain both names: "__DATA,__mine". */
static uint32_t RCC_machsec(const RCC_Sec *s, int i, char *seg, char *sect) {
    static const struct { const char *seg, *sect; uint32_t flags; } std[] = {
        {"", "", 0}, {"__TEXT", "__text", 0x80000400}, {"__TEXT", "__const", 0}, {"__DATA", "__data", 0}, {"__DATA", "__bss", 1},
        {"__DATA", "__thread_data", 0x11}, {"__DATA", "__thread_bss", 0x12}, {"__DATA", "__mod_init_func", 9}, {"__DATA", "__mod_term_func", 10}};
    const char *c = strchr(s->name, ',');
    size_t n = c ? (size_t)(c - s->name) : 0;
    memset(seg, 0, 16);
    memset(sect, 0, 16);
    if (i < RCC_NSTDSEC) {
        strcpy(seg, i == RCC_RODATA && s->flags & RCC_S_WRITE ? "__DATA" : std[i].seg);
        strcpy(sect, std[i].sect);
        return std[i].flags;
    }
    if (c) { memcpy(seg, s->name, n < 16 ? n : 16); c++; }
    else { strcpy(seg, s->flags & RCC_S_WRITE ? "__DATA" : "__TEXT"); c = s->name; }
    n = strcspn(c, ",");
    memcpy(sect, c, n < 16 ? n : 16);
    if (!strncmp(sect, "__eh_frame", 16)) return 0x6800000b;
    return !strncmp(sect, "__thread_vars", 16) ? 0x13 : s->flags & RCC_S_EXEC ? 0x80000400 : s->flags & RCC_S_BSS ? 1 : 0;
}

/* A thread-local variable's symbol names a descriptor on macOS: an access
   function, a key, and where the initial value is. */
static void RCC_tlvs(RCC_State *S) {
    int i, sec = 0, n = S->nlsym;
    for (i = 1; i < n; i++) {
        RCC_LSym *y = &S->lsym[i];
        int init;
        uint64_t at;
        if (y->type != RCC_ST_TLS || (y->sec != RCC_TDATA && y->sec != RCC_TBSS)) continue;
        if (!sec) sec = RCC_findsec(S, "__thread_vars", RCC_S_WRITE, 8);
        at = RCC_secspace(S, sec, 24, 8);
        init = RCC_newsym(S, RCC_fmt(S, "%s$tlv$init", y->name), y->sec, y->val, 0, RCC_LOCAL, 0);
        RCC_addrel(S, sec, at, RCC_R_ABS64, RCC_global(S, "__tlv_bootstrap"), 0);
        RCC_addrel(S, sec, at + 16, RCC_R_TPOFF64, init, 0);
        S->lsym[i].sec = sec;
        S->lsym[i].val = at;
        S->lsym[i].type = RCC_ST_OBJ;
    }
}

static void RCC_machcmd(RCC_State *S, RCC_Buf *o, uint32_t cmd, uint32_t size) {
    RCC_putint(S, o, cmd, 4);
    RCC_putint(S, o, size, 4);
}

static void RCC_segcmd(RCC_State *S, RCC_Buf *o, const char *name, uint64_t va, uint64_t vsz, uint64_t off, uint64_t fsz, int prot, int nsect) {
    char nm[17] = {0};
    strcpy(nm, name);
    RCC_machcmd(S, o, 0x19, 72 + 80 * (uint32_t)nsect);
    RCC_put(S, o, nm, 16);
    RCC_putint(S, o, va, 8);
    RCC_putint(S, o, vsz, 8);
    RCC_putint(S, o, off, 8);
    RCC_putint(S, o, fsz, 8);
    RCC_putint(S, o, (uint64_t)prot, 4);
    RCC_putint(S, o, (uint64_t)prot, 4);
    RCC_putint(S, o, (uint64_t)nsect, 4);
    RCC_putint(S, o, 0, 4);
}

static void RCC_secthdr(RCC_State *S, RCC_Buf *o, int i, uint64_t reloff, int nrel) {
    RCC_Sec *s = &S->sec[i];
    char seg[17], sect[17];
    uint32_t fl = RCC_machsec(s, i, seg, sect);
    RCC_put(S, o, sect, 16);
    RCC_put(S, o, seg, 16);
    RCC_putint(S, o, s->addr, 8);
    RCC_putint(S, o, s->d.n, 8);
    RCC_putint(S, o, s->flags & RCC_S_BSS ? 0 : s->foff, 4);
    RCC_putint(S, o, (uint64_t)RCC_log2((uint64_t)s->align), 4);
    RCC_putint(S, o, reloff, 4);
    RCC_putint(S, o, (uint64_t)nrel, 4);
    RCC_putint(S, o, fl, 4);
    RCC_put(S, o, NULL, 12);
}

static void RCC_machhdr(RCC_State *S, RCC_Buf *o, int type, int ncmd, uint64_t size, uint32_t flags) {
    static const uint32_t magic[] = {0xfeedfacf, 0x0100000c, 0};
    int i;
    for (i = 0; i < 3; i++) RCC_putint(S, o, magic[i], 4);
    RCC_putint(S, o, (uint64_t)type, 4);
    RCC_putint(S, o, (uint64_t)ncmd, 4);
    RCC_putint(S, o, size, 4);
    RCC_putint(S, o, flags, 4);
    RCC_putint(S, o, 0, 4);
}

static void RCC_buildversion(RCC_State *S, RCC_Buf *o) { /* for macOS 11 or later, the first on arm64 */
    RCC_machcmd(S, o, 0x32, 24);
    RCC_putint(S, o, 1, 4);
    RCC_putint(S, o, 0xb0000, 4);
    RCC_putint(S, o, 0xb0000, 4);
    RCC_putint(S, o, 0, 4);
}

/* Writes symbols in the order the format wants: local, defined, undefined.
   cnt receives how many there are of each. all: include local symbols. */
static void RCC_machsyms(RCC_State *S, RCC_Buf *sym, RCC_Buf *str, int all, int *cnt) {
    int i, k, n = 0;
    RCC_putint(S, str, 0, 1);
    for (k = 0; k < 3; k++) {
        cnt[k] = 0;
        for (i = 1; i < S->nlsym; i++) {
            RCC_LSym *y = &S->lsym[i];
            int local = y->bind == RCC_LOCAL, type;
            const char *nm = y->name;
            if (y->sec == RCC_SEC_ABS || (y->sec > 0 && !S->sec[y->sec].osec)) continue;
            if (k != (y->sec <= 0 ? 2 : !local) || (local && !all)) continue;
            if (!y->refd && (k == 2 || !*nm || !strcmp(nm, ".L"))) continue;
            if (!*nm || *nm == '.') nm = RCC_fmt(S, "ltmp%d", i);
            type = (y->sec > 0 ? RCC_MO_SECT : 0) | (local ? 0 : RCC_MO_EXT) | (y->hidden && !local ? RCC_MO_PEXT : 0);
            RCC_putint(S, sym, RCC_putz(S, str, nm), 4);
            RCC_putint(S, sym, (uint64_t)type, 1);
            RCC_putint(S, sym, y->sec > 0 ? (uint64_t)S->sec[y->sec].osec : 0, 1);
            RCC_putint(S, sym, y->bind == RCC_WEAK ? y->sec > 0 ? 0x80 : 0x40 : y->sec == RCC_SEC_DYN ? (uint64_t)(y->lib < 0 ? 254 : S->dlls[y->lib].used) << 8 : 0, 2);
            RCC_putint(S, sym, y->sec > 0 ? S->sec[y->sec].addr + y->val : 0, 8);
            y->out = n++;
            cnt[k]++;
        }
    }
}

static void RCC_symcmds(RCC_State *S, RCC_Buf *o, uint64_t symoff, const int *cnt, uint64_t strsize) {
    int n = cnt[0] + cnt[1] + cnt[2];
    RCC_machcmd(S, o, 2, 24);
    RCC_putint(S, o, symoff, 4);
    RCC_putint(S, o, (uint64_t)n, 4);
    RCC_putint(S, o, symoff + 16 * (uint64_t)n, 4);
    RCC_putint(S, o, strsize, 4);
    RCC_machcmd(S, o, 0xb, 80);
    RCC_putint(S, o, 0, 4);
    RCC_putint(S, o, (uint64_t)cnt[0], 4);
    RCC_putint(S, o, (uint64_t)cnt[0], 4);
    RCC_putint(S, o, (uint64_t)cnt[1], 4);
    RCC_putint(S, o, (uint64_t)(cnt[0] + cnt[1]), 4);
    RCC_putint(S, o, (uint64_t)cnt[2], 4);
    RCC_put(S, o, NULL, 48);
}

static void RCC_macho_object(RCC_State *S, const char *path) {
    static const struct { uint8_t from, to, pcrel, len; } map[] = {
        {RCC_R_ABS64, 0, 0, 3}, {RCC_R_TPOFF64, 0, 0, 3}, {RCC_R_CALL26, 2, 1, 2}, {RCC_R_PAGE21, 3, 1, 2}, {RCC_R_LO12, 4, 0, 2},
        {RCC_R_GOTPAGE21, 5, 1, 2}, {RCC_R_GOTLO12, 6, 0, 2}, {RCC_R_TLVPAGE21, 8, 1, 2}, {RCC_R_TLVLO12, 9, 0, 2}, {RCC_R_GOTPC, 7, 1, 2}, {RCC_R_PC32, 0, 0, 2}, {RCC_R_PC64, 0, 0, 3}};
    enum { NMAP = sizeof map / sizeof *map };
    RCC_Buf o = {0}, sym = {0}, str = {0}, rel = {0};
    int i, j, k, n = 0, cnt[3], cmds, *start_of = RCC_alloc(S, &S->perm, (size_t)S->nsec * sizeof *start_of); /* symbols that distances are measured from */
    uint64_t addr = 0, off, start, relstart[2];
    RCC_tlvs(S);
    for (i = 1; i < S->nsec; i++) {
        if (S->sec[i].d.n) S->sec[i].osec = ++n;
        for (j = 0; j < S->sec[i].nrel && !start_of[i]; j++)
            if (S->sec[i].rel[j].type == RCC_R_PC32 || S->sec[i].rel[j].type == RCC_R_PC64) { start_of[i] = RCC_newsym(S, "", i, 0, 0, RCC_LOCAL, 0); S->lsym[start_of[i]].refd = 1; }
    }
    cmds = 72 + 80 * n + 24 + 24 + 80;
    start = off = RCC_ALIGN(32 + (uint64_t)cmds, (uint64_t)16);
    for (k = 0; k < 2; k++) { /* zero-filled sections come last */
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            if (!s->osec || !(s->flags & RCC_S_BSS) != !k) continue;
            addr = s->addr = RCC_ALIGN(addr, (uint64_t)s->align);
            s->foff = start + addr;
            addr += s->d.n;
        }
        if (!k) off = start + addr;
    }
    RCC_machsyms(S, &sym, &str, 1, cnt);
    RCC_machhdr(S, &o, RCC_MH_OBJECT, 4, (uint64_t)cmds, 0);
    RCC_segcmd(S, &o, "", 0, addr, start, off - start, 7, n);
    off = relstart[0] = RCC_ALIGN(off, (uint64_t)8);
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        relstart[1] = rel.n;
        if (!s->osec) continue;
        for (j = 0; j < s->nrel; j++) {
            RCC_Rel *r = &s->rel[j];
            uint32_t w = (uint32_t)S->lsym[r->sym].out;
            for (k = 0; k < NMAP && map[k].from != r->type; k++) {}
            if (k == NMAP) RCC_error(S, 0, "a relocation cannot be written to a Mach-O file");
            if (r->type == RCC_R_PC32 || r->type == RCC_R_PC64) { /* a difference of two symbols */
                RCC_wr(s->d.p + r->off, (uint64_t)r->add - r->off, 1 << map[k].len);
                RCC_putint(S, &rel, r->off, 4);
                RCC_putint(S, &rel, (uint32_t)S->lsym[start_of[i]].out | (uint32_t)map[k].len << 25 | 1u << 27 | 1u << 28, 4);
            } else if (map[k].len == 3) RCC_wr(s->d.p + r->off, (uint64_t)r->add, 8);
            else if (r->add) { /* the addend is an entry of its own */
                if (r->add >= 1 << 23 || r->add < -(1 << 23)) RCC_error(S, 0, "offset from '%s' is too large", S->lsym[r->sym].name);
                RCC_putint(S, &rel, r->off, 4);
                RCC_putint(S, &rel, ((uint32_t)r->add & 0xffffff) | 2u << 25 | 10u << 28, 4);
            }
            RCC_putint(S, &rel, r->off, 4);
            RCC_putint(S, &rel, w | (uint32_t)map[k].pcrel << 24 | (uint32_t)map[k].len << 25 | 1u << 27 | (uint32_t)map[k].to << 28, 4);
        }
        RCC_secthdr(S, &o, i, rel.n > relstart[1] ? off + relstart[1] : 0, (int)((rel.n - relstart[1]) / 8));
    }
    RCC_buildversion(S, &o);
    RCC_symcmds(S, &o, off + rel.n, cnt, str.n);
    for (i = 1; i < S->nsec; i++) {
        RCC_Sec *s = &S->sec[i];
        if (!s->osec || s->flags & RCC_S_BSS) continue;
        RCC_padto(S, &o, s->foff);
        RCC_put(S, &o, s->d.p, s->d.n);
    }
    RCC_padto(S, &o, off);
    RCC_put(S, &o, rel.p, rel.n);
    RCC_put(S, &o, sym.p, sym.n);
    RCC_put(S, &o, str.p, str.n);
    RCC_writefile(S, path, &o, 0);
    free(o.p); free(sym.p); free(str.p); free(rel.p);
}

/* ---- reading ---- */

/* The load command after p, or the first one, with a given number. */
static const char *RCC_findcmd(const char *d, const char *p, uint32_t cmd) {
    const char *q = d + 32;
    uint32_t n = (uint32_t)RCC_rd(d + 16, 4);
    for (; n--; q += RCC_rd(q + 4, 4)) if (q > p && RCC_rd(q, 4) == cmd) return q;
    return NULL;
}

/* Picks the arm64 part of a file for several processors. */
static char *RCC_machslice(char *d, size_t *n) {
    const uint8_t *u = (const uint8_t *)d;
    int i;
    if (*n < 32 || u[0] != 0xca || u[1] != 0xfe || u[2] != 0xba || u[3] != 0xbe) return d;
    for (i = 0; i < u[7] && 8 + 20 * (size_t)i + 20 <= *n; i++) {
        const uint8_t *a = u + 8 + 20 * i;
        size_t off = (size_t)a[8] << 24 | (size_t)a[9] << 16 | (size_t)a[10] << 8 | a[11], sz = (size_t)a[12] << 24 | (size_t)a[13] << 16 | (size_t)a[14] << 8 | a[15];
        if (a[0] == 1 && a[3] == 12 && off + sz <= *n) { *n = sz; return d + off; }
    }
    return d;
}

static void RCC_loadmacho(RCC_State *S, const char *path, char *d, size_t n) {
    static const uint8_t map[] = {RCC_R_ABS64, 0, RCC_R_CALL26, RCC_R_PAGE21, RCC_R_LO12, RCC_R_GOTPAGE21, RCC_R_GOTLO12, 0, RCC_R_TLVPAGE21, RCC_R_TLVLO12};
    const char *seg, *st, *h, *p, *str;
    int nsec, i, *to, *ssym, *sym;
    uint32_t nsym, k;
    uint64_t *base;
    if (n < 32 || RCC_rd(d, 4) != 0xfeedfacf || RCC_rd(d + 4, 4) != 0x0100000c || RCC_rd(d + 12, 4) != RCC_MH_OBJECT) RCC_error(S, 0, "%s: unknown file format", path);
    if (!(seg = RCC_findcmd(d, d, 0x19))) return;
    st = RCC_findcmd(d, d, 2);
    nsec = (int)RCC_rd(seg + 64, 4);
    nsym = st ? (uint32_t)RCC_rd(st + 12, 4) : 0;
    to = RCC_alloc(S, &S->perm, (size_t)(nsec + 1) * sizeof *to);
    ssym = RCC_alloc(S, &S->perm, (size_t)(nsec + 1) * sizeof *ssym);
    base = RCC_alloc(S, &S->perm, (size_t)(nsec + 1) * sizeof *base);
    sym = RCC_alloc(S, &S->perm, (size_t)(nsym + 1) * sizeof *sym);
#define RCC_SECT(i) (seg + 72 + 80 * ((i) - 1))
    for (i = 1; i <= nsec; i++) {
        uint32_t fl, type, off;
        uint64_t size;
        int al, f;
        h = RCC_SECT(i);
        fl = (uint32_t)RCC_rd(h + 64, 4);
        type = fl & 255;
        off = (uint32_t)RCC_rd(h + 48, 4);
        size = RCC_rd(h + 40, 8);
        al = 1 << RCC_rd(h + 52, 4);
        if (!strncmp(h + 16, "__DWARF", 16) || !strncmp(h + 16, "__LD", 16)) continue;
        f = !strncmp(h + 16, "__TEXT", 16) ? fl & 0x80000400 ? RCC_S_EXEC : 0 : RCC_S_WRITE;
        if (type == 1 || type == 12) f |= RCC_S_BSS;
        if (type == 0x11) to[i] = RCC_TDATA;
        else if (type == 0x12) to[i] = RCC_TBSS;
        else if (type == 0x13) to[i] = RCC_findsec(S, "__thread_vars", RCC_S_WRITE, 8);
        else if (type == 9) to[i] = RCC_INITARR;
        else if (type == 10) to[i] = RCC_FINIARR;
        else if (f & RCC_S_BSS) to[i] = RCC_BSS;
        else if (!strncmp(h, "__text", 16)) to[i] = RCC_TEXT;
        else if (!strncmp(h, "__data", 16) || (!strncmp(h, "__const", 16) && f & RCC_S_WRITE)) to[i] = RCC_DATA;
        else if (!strncmp(h, "__const", 16) || !strncmp(h, "__cstring", 16) || !strncmp(h, "__literal", 9)) to[i] = RCC_RODATA;
        else {
            const char *sg = RCC_strn(S, h + 16, h[31] ? 16 : strlen(h + 16)), *sc = RCC_strn(S, h, h[15] ? 16 : strlen(h));
            to[i] = RCC_findsec(S, RCC_fmt(S, "%s,%s", sg, sc), f, al);
        }
        base[i] = RCC_secspace(S, to[i], size, al);
        ssym[i] = RCC_newsym(S, "", to[i], base[i], 0, RCC_LOCAL, 0);
        if (S->sec[to[i]].flags & RCC_S_BSS) continue;
        if (off + size > n) RCC_error(S, 0, "%s: damaged file", path);
        memcpy(S->sec[to[i]].d.p + base[i], d + off, size);
    }
    p = st ? d + RCC_rd(st + 8, 4) : d;
    str = st ? d + RCC_rd(st + 16, 4) : d;
    for (k = 0; k < nsym; k++) {
        const char *q = p + 16 * k, *nm = str + RCC_rd(q, 4);
        int type = (uint8_t)q[4], sec = (uint8_t)q[5], desc = (int)RCC_rd(q + 6, 2);
        uint64_t val = RCC_rd(q + 8, 8);
        RCC_LSym *y;
        if (type & 0xe0) continue; /* debugging information */
        if ((type & 14) == RCC_MO_SECT) {
            if (sec < 1 || sec > nsec || !to[sec]) continue;
            val += base[sec] - RCC_rd(RCC_SECT(sec) + 32, 8);
        }
        if (!(type & RCC_MO_EXT)) { sym[k] = RCC_newsym(S, nm, (type & 14) == 2 ? RCC_SEC_ABS : to[sec], val, 0, RCC_LOCAL, 0); continue; }
        sym[k] = RCC_global(S, nm);
        if ((type & 14) == RCC_MO_SECT) {
            RCC_define_lsym(S, sym[k], to[sec], val, 0, desc & 0x80 ? RCC_WEAK : RCC_GLOBAL, to[sec] == RCC_TEXT ? RCC_ST_FUNC : RCC_ST_NONE, path);
            if (type & RCC_MO_PEXT) S->lsym[sym[k]].hidden = 1;
            continue;
        }
        y = &S->lsym[sym[k]];
        if (val) { /* common */
            uint64_t al = (uint64_t)1 << (desc >> 8 & 15);
            if (y->sec == RCC_SEC_UNDEF) { y->sec = RCC_SEC_COMMON; y->size = val; y->val = al; }
            else if (y->sec == RCC_SEC_COMMON && val > y->size) y->size = val;
        } else {
            if (y->sec == RCC_SEC_UNDEF) y->bind = desc & 0x40 && (!y->refd || y->bind == RCC_WEAK) ? RCC_WEAK : RCC_GLOBAL;
            y->refd = 1;
        }
    }
/* where symbol k is in this file, even if another file's weak definition won */
#define RCC_HERE(k) ((p[16 * (k) + 4] & 14) == RCC_MO_SECT && !(p[16 * (k) + 4] & 0xe0) ? (uint8_t)p[16 * (k) + 5] : 0)
    for (i = 1; i <= nsec; i++) {
        const char *r, *e;
        int64_t add = 0;
        h = RCC_SECT(i);
        RCC_EXT_COMPACT(S, d, h, p, seg, sym, ssym)
        r = d + RCC_rd(h + 56, 4);
        e = r + 8 * RCC_rd(h + 60, 4);
        if (!to[i]) continue;
        for (; r < e; r += 8) {
            uint64_t off = base[i] + RCC_rd(r, 4);
            uint32_t w = (uint32_t)RCC_rd(r + 4, 4), t = w >> 28, num = w & 0xffffff;
            char *at = S->sec[to[i]].d.p + off;
            int target;
            if (t == 10) { add = (int32_t)(num << 8) >> 8; continue; }
            target = w >> 27 & 1 ? num < nsym ? sym[num] : 0 : num <= (uint32_t)nsec ? ssym[num] : 0;
            if (t == 1 && r + 8 < e) { /* a difference: fine if it is relative to this section */
                RCC_LSym *y = &S->lsym[target];
                int len = 1 << (w >> 25 & 3);
                r += 8;
                num = RCC_rd(r + 4, 4) & 0xffffff;
                add = len == 8 ? (int64_t)RCC_rd(at, 8) : (int32_t)RCC_rd(at, 4);
                if (y->sec != to[i] || len < 4 || !(RCC_rd(r + 4, 4) >> 27 & 1) || num >= nsym) RCC_error(S, 0, "%s: unsupported relocation", path);
                add += (int64_t)(off - y->val);
                if ((k = (uint32_t)RCC_HERE(num)) != 0) RCC_addrel(S, to[i], off, len == 8 ? RCC_R_PC64 : RCC_R_PC32, ssym[k], add + (int64_t)(RCC_rd(p + 16 * num + 8, 8) - RCC_rd(RCC_SECT(k) + 32, 8)));
                else RCC_addrel(S, to[i], off, len == 8 ? RCC_R_PC64 : RCC_R_PC32, sym[num], add);
            } else if (t == 7 && w >> 24 & 1) {
                RCC_addrel(S, to[i], off, RCC_R_GOTPC, target, 0); /* what is there now means nothing */
            } else {
                int ty = t < 10 ? map[t] : 0;
                if (!ty || (!t && (w >> 25 & 3) != 3)) RCC_error(S, 0, "%s: unsupported relocation type %d", path, (int)t);
                if (!t) {
                    add = (int64_t)RCC_rd(at, 8);
                    if (!(w >> 27 & 1) && num <= (uint32_t)nsec) add -= (int64_t)RCC_rd(RCC_SECT(num) + 32, 8);
                    if ((RCC_rd(h + 64, 4) & 255) == 0x13 && (off - base[i]) % 24 == 16) ty = RCC_R_TPOFF64;
                }
                RCC_addrel(S, to[i], off, ty, target, add);
                if (ty == RCC_R_LO12) { /* loads and stores scale the offset by their size */
                    uint32_t ins = (uint32_t)RCC_rd(at, 4);
                    if ((ins & 0x3b000000) == 0x39000000) S->sec[to[i]].rel[S->sec[to[i]].nrel - 1].sh = (uint8_t)((ins & 0x04800000) == 0x04800000 ? 4 : ins >> 30);
                }
            }
            add = 0;
        }
    }
#undef RCC_HERE
#undef RCC_SECT
}

/* A dylib, or the .tbd text file that stands for one in Apple's SDK. */
static void RCC_loaddylib(RCC_State *S, const char *path, char *d) {
    const char *nm = NULL, *p;
    int l;
    if (!strncmp(d, "---", 3)) {
        p = strstr(d, "install-name:");
        if (p) { p += 13 + strspn(p + 13, " '\""); nm = RCC_strn(S, p, strcspn(p, "'\"\n")); }
    } else if ((p = RCC_findcmd(d, d, 0xd)) != NULL) nm = p + RCC_rd(p + 8, 4);
    if (!nm) RCC_error(S, 0, "%s: damaged library", path);
    l = RCC_addlib(S, nm);
    S->dlls[l].data = d;
    S->dlls[l].path = path;
}

static void RCC_machimport(RCC_State *S, int l, const char *s, int n) {
    RCC_Sym *y = RCC_findsym(S, s, n);
    RCC_LSym *k;
    if (!y || !y->link) return;
    k = &S->lsym[y->link - 1];
    if (k->sec != RCC_SEC_UNDEF || !k->refd) return;
    k->sec = RCC_SEC_DYN;
    k->lib = l;
    S->dlls[l].used = 1;
}

/* Finds undefined symbols in the libraries. Without Apple's list of what is in
   libSystem, the system's loader is left to find the rest. */
static void RCC_machbind(RCC_State *S) {
    int l, i, sys = 0;
    for (l = 0; l < S->ndll; l++) {
        const char *d = S->dlls[l].data, *p;
        if (!d) continue;
        sys |= !strcmp(S->dlls[l].name, "/usr/lib/libSystem.B.dylib");
        if (*d == '-') {
            for (p = d; *p; p++)
                if (*p == '_' && strchr(" ,['\"\n", p[-1])) {
                    size_t n = strcspn(p, ",]'\" \n");
                    RCC_machimport(S, l, p, (int)n);
                    p += n - 1;
                }
        } else if ((p = RCC_findcmd(d, d, 2)) != NULL) {
            const char *str = d + RCC_rd(p + 16, 4), *q = d + RCC_rd(p + 8, 4);
            uint32_t n = (uint32_t)RCC_rd(p + 12, 4);
            for (; n--; q += 16) if ((q[4] & 0xff) == (RCC_MO_SECT | RCC_MO_EXT)) RCC_machimport(S, l, str + RCC_rd(q, 4), (int)strlen(str + RCC_rd(q, 4)));
        }
    }
    if (sys) return;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->sec == RCC_SEC_UNDEF && y->refd && y->bind != RCC_LOCAL) { y->sec = RCC_SEC_DYN; y->lib = -1; }
    }
}

/* ---- programs and dylibs ---- */

static void RCC_uleb(RCC_State *S, RCC_Buf *b, uint64_t v) {
    do { RCC_putint(S, b, (v & 127) | (v > 127 ? 128 : 0), 1); v >>= 7; } while (v);
}

static void RCC_sha256(const uint8_t *p, size_t n, uint8_t *out) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, w[64], v[8];
    uint8_t last[128] = {0};
    size_t left = n & 63, tail = left < 56 ? 64 : 128, at = 0, end = n - left + tail;
    int i;
    memcpy(last, p + n - left, left);
    last[left] = 0x80;
    for (i = 0; i < 8; i++) last[tail - 1 - (size_t)i] = (uint8_t)((uint64_t)n * 8 >> 8 * i);
#define RCC_ROR(x, k) ((x) >> (k) | (x) << (32 - (k)))
    for (; at < end; at += 64) {
        const uint8_t *q = at < n - left ? p + at : last + (at - (n - left));
        for (i = 0; i < 16; i++, q += 4) w[i] = (uint32_t)q[0] << 24 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 8 | q[3];
        for (; i < 64; i++)
            w[i] = w[i - 16] + w[i - 7] + (RCC_ROR(w[i - 15], 7) ^ RCC_ROR(w[i - 15], 18) ^ w[i - 15] >> 3) + (RCC_ROR(w[i - 2], 17) ^ RCC_ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, sizeof v);
        for (i = 0; i < 64; i++) {
            uint32_t a = v[0], e = v[4];
            uint32_t t = v[7] + (RCC_ROR(e, 6) ^ RCC_ROR(e, 11) ^ RCC_ROR(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + K[i] + w[i];
            uint32_t u = (RCC_ROR(a, 2) ^ RCC_ROR(a, 13) ^ RCC_ROR(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 28);
            v[4] += t;
            v[0] = t + u;
        }
        for (i = 0; i < 8; i++) h[i] += v[i];
    }
#undef RCC_ROR
    for (i = 0; i < 32; i++) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i & 3)));
}

static void RCC_putbe(RCC_State *S, RCC_Buf *b, uint64_t v, int n) { while (n--) RCC_putint(S, b, v >> 8 * n & 255, 1); }

static size_t RCC_signsize(size_t n, const char *id) { return 20 + 88 + strlen(id) + 1 + (n + 4095) / 4096 * 32; }

/* Appends the signature without an identity that arm64 Macs insist on: a hash
   of every page. */
static void RCC_sign(RCC_State *S, RCC_Buf *o, const char *id, uint64_t textsize) {
    size_t n = o->n, size = RCC_signsize(n, id), pages = (n + 4095) / 4096, at;
    uint8_t h[32];
    static const uint8_t kind[] = {32, 2, 0, 12}; /* SHA-256, pages of 1 << 12 */
    RCC_putbe(S, o, 0xfade0cc0, 4);
    RCC_putbe(S, o, size, 4);
    RCC_putbe(S, o, 1, 4);
    RCC_putbe(S, o, 0, 4);
    RCC_putbe(S, o, 20, 4);
    RCC_putbe(S, o, 0xfade0c02, 4);
    RCC_putbe(S, o, size - 20, 4);
    RCC_putbe(S, o, 0x20400, 4);
    RCC_putbe(S, o, 0x20002, 4); /* ad hoc, signed by the linker */
    RCC_putbe(S, o, 88 + strlen(id) + 1, 4);
    RCC_putbe(S, o, 88, 4);
    RCC_putbe(S, o, 0, 4);
    RCC_putbe(S, o, pages, 4);
    RCC_putbe(S, o, n, 4);
    RCC_put(S, o, kind, 4);
    RCC_put(S, o, NULL, 24 + 8);
    RCC_putbe(S, o, textsize, 8);
    RCC_putbe(S, o, S->shared ? 0 : 1, 8);
    RCC_putz(S, o, id);
    for (at = 0; at < n; at += 4096) {
        RCC_sha256((const uint8_t *)o->p + at, n - at < 4096 ? n - at : 4096, h);
        RCC_put(S, o, h, 32);
    }
}

/* The exported names v[0..n-1], sorted and equal in their first len bytes, as
   a tree. Offsets take a fixed four bytes so that they can be filled in later. */
static void RCC_trie(RCC_State *S, RCC_Buf *b, const RCC_Export *v, int n, size_t len, uint64_t base) {
    int i = 0, j, kids = 0, first;
    size_t count, *at, e;
    RCC_Buf t = {0};
    if (n && !v[0].name[len]) {
        const RCC_LSym *y = &S->lsym[v[0].sym];
        RCC_uleb(S, &t, y->bind == RCC_WEAK ? 4 : 0);
        RCC_uleb(S, &t, S->sec[y->sec].addr + y->val - base);
        i = 1;
    }
    RCC_uleb(S, b, t.n);
    RCC_put(S, b, t.p, t.n);
    free(t.p);
    count = b->n;
    RCC_putint(S, b, 0, 1);
    first = i;
    at = RCC_alloc(S, &S->perm, 257 * sizeof *at);
    for (; i < n; i = j) {
        for (j = i; j < n && v[j].name[len] == v[i].name[len]; j++) {}
        for (e = len + 1; v[i].name[e] && v[i].name[e] == v[j - 1].name[e]; e++) {}
        RCC_put(S, b, v[i].name + len, e - len);
        RCC_putint(S, b, 0, 1);
        at[kids++] = b->n;
        RCC_putint(S, b, 0, 4);
    }
    b->p[count] = (char)kids;
    for (i = first, kids = 0; i < n; i = j) {
        size_t k = b->n;
        for (j = i; j < n && v[j].name[len] == v[i].name[len]; j++) {}
        for (e = len + 1; v[i].name[e] && v[i].name[e] == v[j - 1].name[e]; e++) {}
        RCC_wr(b->p + at[kids++], (k & 127) | 128 | ((k >> 7 & 127) | 128) << 8 | ((k >> 14 & 127) | 128) << 16 | (k >> 21 & 127) << 24, 4);
        RCC_trie(S, b, v + i, j - i, e, base);
    }
}

static int RCC_machrank(const RCC_Sec *s) {
    if (s->flags & RCC_S_NOALLOC) return 9;
    if (s->flags & RCC_S_EXEC) return 1;
    if (!(s->flags & RCC_S_WRITE)) return 0;
    if (s->flags & RCC_S_TLS) return s->flags & RCC_S_BSS ? 4 : 3;
    return s->flags & RCC_S_BSS ? 5 : 2;
}

static int RCC_draddr(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

/* Tells the loader which words to adjust and which to fill in. */
static void RCC_dyldinfo(RCC_State *S, RCC_Buf *re, RCC_Buf *bi, int seg, uint64_t data) {
    uint64_t *v = RCC_alloc(S, &S->perm, (size_t)(S->ndr + 1) * sizeof *v), cur = 0;
    int i, j, n = 0;
    for (i = 0; i < S->ndr; i++) {
        RCC_DynRel *d = &S->dr[i];
        uint64_t at = S->sec[d->sec].addr + d->off - data;
        RCC_LSym *y = &S->lsym[d->sym];
        int ord;
        if (d->kind == RCC_DR_RELATIVE) { v[n++] = at; continue; }
        ord = y->lib < 0 ? -2 : S->dlls[y->lib].used;
        if (ord > 15) { RCC_putint(S, bi, 0x20, 1); RCC_uleb(S, bi, (uint64_t)ord); }
        else RCC_putint(S, bi, ord < 0 ? 0x3e : 0x10 | (uint64_t)ord, 1);
        RCC_putint(S, bi, y->bind == RCC_WEAK ? 0x41 : 0x40, 1);
        RCC_putz(S, bi, y->name);
        RCC_putint(S, bi, 0x51, 1);
        RCC_putint(S, bi, 0x60, 1); /* the addend, as a signed LEB128 of ten bytes */
        for (j = 0; j < 9; j++) RCC_putint(S, bi, ((uint64_t)(d->add >> 7 * j) & 127) | 128, 1);
        RCC_putint(S, bi, d->add < 0 ? 0x7f : 0, 1);
        RCC_putint(S, bi, 0x70 | (uint64_t)seg, 1);
        RCC_uleb(S, bi, at);
        RCC_putint(S, bi, 0x90, 1);
    }
    if (bi->n) RCC_putint(S, bi, 0, 1);
    if (n) RCC_putint(S, re, 0x11, 1);
    qsort(v, (size_t)n, sizeof *v, RCC_draddr);
    for (i = 0; i < n; i = j) { /* runs of adjacent words */
        for (j = i + 1; j < n && v[j] == v[j - 1] + 8; j++) {}
        if (v[i] != cur || !i) { RCC_putint(S, re, 0x20 | (uint64_t)seg, 1); RCC_uleb(S, re, v[i]); }
        RCC_putint(S, re, 0x60, 1);
        RCC_uleb(S, re, (uint64_t)(j - i));
        cur = v[j - 1] + 8;
    }
    if (n) RCC_putint(S, re, 0, 1);
    RCC_padto(S, re, RCC_ALIGN(re->n, (size_t)8));
    RCC_padto(S, bi, RCC_ALIGN(bi->n, (size_t)8));
}

/* A load command that holds a string after its first fields. */
static void RCC_strcmd(RCC_State *S, RCC_Buf *o, uint32_t cmd, const char *s, int *ncmd) {
    int lib = cmd == 0xc || cmd == 0xd, head = lib ? 24 : 12;
    size_t start = o->n, size = RCC_ALIGN((size_t)head + strlen(s) + 1, (size_t)8);
    RCC_machcmd(S, o, cmd, (uint32_t)size);
    RCC_putint(S, o, (uint64_t)head, 4);
    if (lib) { RCC_putint(S, o, 2, 4); RCC_putint(S, o, 0x10000, 4); RCC_putint(S, o, 0x10000, 4); }
    RCC_putz(S, o, s);
    RCC_padto(S, o, start + size);
    ++*ncmd;
}

static void RCC_macho_exe(RCC_State *S, const char *path) {
    RCC_Buf o = {0}, c = {0}, re = {0}, bi = {0}, ex = {0}, sym = {0}, str = {0};
    int i, j, r, n[2] = {0, 0}, cnt[3], ncmd = 0, entry = 0, nex = 0, ord = 0;
    uint64_t base = S->shared ? 0 : (uint64_t)1 << 32, page = 16384, addr, data, fend = 0, link, at, hash = 14695981039346656037u;
    size_t uuid, hsize;
    const char *id = path, *p, *rp;
    RCC_Export *v;
    S->pie = 1;
    for (p = path; *p; p++) if (*p == '/') id = p + 1;
    RCC_runtime(S);
    if (!S->nostdlib) { RCC_EXT_LIBS(S) RCC_loadopt(S, "libSystem.tbd"); }
    RCC_commons(S);
    RCC_tlvs(S);
    RCC_EXT_REGISTER(S, -1)
    RCC_boundaries(S);
    RCC_special(S, "___dso_handle", RCC_SEC_ABS, base);
    RCC_special(S, "__mh_execute_header", RCC_SEC_ABS, base);
    RCC_machbind(S);
    for (i = 1; i < S->nsec; i++) /* the loader cannot adjust pointers in read-only data */
        for (j = 0; j < S->sec[i].nrel; j++)
            if (S->sec[i].rel[j].type == RCC_R_ABS64) { S->sec[i].flags |= RCC_S_WRITE; break; }
    RCC_scanrels(S, 0);
    if (!S->shared) {
        entry = RCC_global(S, S->entry ? S->entry : "_main");
        S->lsym[entry].refd = 1;
    }
    RCC_checkundef(S);
    if (!S->nostdlib) { /* every program needs this one, used or not */
        for (i = 0; i < S->ndll && strcmp(S->dlls[i].name, "/usr/lib/libSystem.B.dylib"); i++) {}
        if (i == S->ndll) i = RCC_addlib(S, "/usr/lib/libSystem.B.dylib");
        S->dlls[i].used = 1;
    }
    hsize = 32 + 5 * 72 + 400 + (S->rpath ? strlen(S->rpath) * 24 + 24 : 0) + strlen(S->soname ? S->soname : path) + 40;
    for (i = 0; i < S->ndll; i++) if (S->dlls[i].used) { S->dlls[i].used = ++ord; hsize += strlen(S->dlls[i].name) + 40; }
    for (i = 1; i < S->nsec; i++) hsize += 80;
    addr = base + hsize;
    data = 0;
    for (r = 0, j = 0; r <= 5; r++) { /* headers, constants and code; then data */
        if (r == 2) { data = addr = RCC_ALIGN(addr, page); fend = addr; }
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            if (RCC_machrank(s) != r || !s->d.n) continue;
            s->osec = ++j;
            n[r > 1]++;
            s->addr = addr = RCC_ALIGN(addr, (uint64_t)s->align);
            s->foff = addr - base;
            if (r == 3 || (r == 4 && !S->tlsend)) S->tlsend = addr;
            addr += s->d.n;
        }
        if (r <= 3) fend = addr;
    }
    addr = RCC_ALIGN(addr, page);
    link = RCC_ALIGN(fend, page) - base; /* where the tables for the loader start in the file */
    RCC_applyrels(S, base);
    RCC_dyldinfo(S, &re, &bi, S->shared ? 1 : 2, data);
    v = RCC_alloc(S, &S->perm, (size_t)S->nlsym * sizeof *v);
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        if (y->bind == RCC_LOCAL || y->sec <= 0 || y->hidden || !S->sec[y->sec].osec || !(S->shared || S->rdynamic || i == entry)) continue;
        v[nex].name = y->name;
        v[nex++].sym = i;
    }
    qsort(v, (size_t)nex, sizeof *v, RCC_expcmp);
    RCC_trie(S, &ex, v, nex, 0, base);
    RCC_padto(S, &ex, RCC_ALIGN(ex.n, (size_t)8));
    RCC_machsyms(S, &sym, &str, S->dbg, cnt);
    if (!S->shared) { RCC_segcmd(S, &c, "__PAGEZERO", 0, base, 0, 0, 0, 0); ncmd++; }
    RCC_segcmd(S, &c, "__TEXT", base, data - base, 0, data - base, 5, n[0]);
    ncmd++;
    for (r = 0; r <= 5; r++) {
        if (r == 2 && n[1]) { RCC_segcmd(S, &c, "__DATA", data, addr - data, data - base, link - (data - base), 3, n[1]); ncmd++; }
        for (i = 1; i < S->nsec; i++) if (S->sec[i].osec && RCC_machrank(&S->sec[i]) == r) RCC_secthdr(S, &c, i, 0, 0);
    }
    at = link + re.n + bi.n + ex.n + sym.n + RCC_ALIGN(str.n, (size_t)16);
    RCC_segcmd(S, &c, "__LINKEDIT", addr, RCC_ALIGN(at - link + RCC_signsize(at, id), page), link, at - link + RCC_signsize(at, id), 1, 0);
    if (S->shared) RCC_strcmd(S, &c, 0xd, S->soname ? S->soname : path, &ncmd);
    RCC_machcmd(S, &c, 0x80000022, 48);
    RCC_putint(S, &c, re.n ? link : 0, 4);
    RCC_putint(S, &c, re.n, 4);
    RCC_putint(S, &c, bi.n ? link + re.n : 0, 4);
    RCC_putint(S, &c, bi.n, 4);
    RCC_put(S, &c, NULL, 16);
    RCC_putint(S, &c, link + re.n + bi.n, 4);
    RCC_putint(S, &c, ex.n, 4);
    RCC_symcmds(S, &c, link + re.n + bi.n + ex.n, cnt, RCC_ALIGN(str.n, (size_t)16));
    if (!S->shared) RCC_strcmd(S, &c, 0xe, "/usr/lib/dyld", &ncmd);
    RCC_machcmd(S, &c, 0x1b, 24);
    uuid = 32 + RCC_put(S, &c, NULL, 16);
    RCC_buildversion(S, &c);
    if (!S->shared) {
        RCC_machcmd(S, &c, 0x80000028, 24);
        RCC_putint(S, &c, RCC_symaddr_final(S, &S->lsym[entry]) - base, 8);
        RCC_putint(S, &c, 0, 8);
        ncmd++;
    }
    for (i = 0; i < S->ndll; i++) if (S->dlls[i].used) RCC_strcmd(S, &c, 0xc, S->dlls[i].name, &ncmd);
    for (rp = S->rpath; rp && *rp; rp += strcspn(rp, ":"), rp += *rp == ':') if (*rp != ':') RCC_strcmd(S, &c, 0x8000001c, RCC_strn(S, rp, strcspn(rp, ":")), &ncmd);
    RCC_machcmd(S, &c, 0x1d, 16);
    RCC_putint(S, &c, at, 4);
    RCC_putint(S, &c, RCC_signsize(at, id), 4);
    ncmd += 7; /* linkedit, dyld info, two for symbols, UUID, version, signature */
    if (32 + c.n > hsize) RCC_error(S, 0, "too many load commands");
    RCC_machhdr(S, &o, S->shared ? RCC_MH_DYLIB : RCC_MH_EXECUTE, ncmd, c.n, 0x85u | (S->shared ? 0x100000u : 0x200000u) | (S->tlsend ? 0x800000u : 0));
    RCC_put(S, &o, c.p, c.n);
    for (r = 0; r <= 3; r++)
        for (i = 1; i < S->nsec; i++) {
            RCC_Sec *s = &S->sec[i];
            if (!s->osec || RCC_machrank(s) != r) continue;
            RCC_padto(S, &o, s->foff);
            RCC_put(S, &o, s->d.p, s->d.n);
        }
    RCC_padto(S, &o, link);
    RCC_put(S, &o, re.p, re.n);
    RCC_put(S, &o, bi.p, bi.n);
    RCC_put(S, &o, ex.p, ex.n);
    RCC_put(S, &o, sym.p, sym.n);
    RCC_put(S, &o, str.p, str.n);
    RCC_padto(S, &o, at);
    for (at = 0; at < o.n; at++) hash = (hash ^ (uint8_t)o.p[at]) * 1099511628211u;
    RCC_wr(o.p + uuid, hash, 8);
    RCC_wr(o.p + uuid + 8, hash * 0x9e3779b97f4a7c15u, 8);
    o.p[uuid + 6] = (char)((o.p[uuid + 6] & 15) | 0x40);
    o.p[uuid + 8] = (char)((o.p[uuid + 8] & 63) | 0x80);
    RCC_sign(S, &o, id, data - base);
    RCC_writefile(S, path, &o, 1);
    free(o.p); free(c.p); free(re.p); free(bi.p); free(ex.p); free(sym.p); free(str.p);
}
