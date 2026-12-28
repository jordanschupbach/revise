/* COFF objects: weak definitions in sections of their own ("COMDAT"), of which
   a linker keeps one. ELF and Mach-O have weak symbols for that; in COFF
   files those only help within one file. */

/* From this offset on, up to the next piece, a section's contents moved to sec. */
typedef struct { uint64_t from; int64_t delta; int sec, sym; } RCC_XPiece;
typedef struct { RCC_XPiece *p; int n, c; } RCC_XPieces;

static const RCC_XPiece *RCC_xpiece(const RCC_XPieces *l, uint64_t off) {
    int lo = 0, hi = l->n;
    while (hi - lo > 1) { int m = (lo + hi) / 2; if (l->p[m].from <= off) lo = m; else hi = m; }
    return &l->p[lo];
}

static void RCC_xaddpiece(RCC_State *S, RCC_XPieces *l, uint64_t from, int64_t delta, int sec, int sym) {
    RCC_GROW(S, l->p, l->n, l->c);
    l->p[l->n].from = from; l->p[l->n].delta = delta; l->p[l->n].sec = sec; l->p[l->n++].sym = sym;
}

static int RCC_xbyval(const void *a, const void *b) {
    const RCC_LSym *x = *(RCC_LSym *const *)a, *y = *(RCC_LSym *const *)b;
    return x->val != y->val ? x->val < y->val ? -1 : 1 : x < y ? -1 : x > y;
}

static int RCC_xcomdat(const RCC_State *S, const RCC_LSym *y) { return y->sec > 0 && S->sec[y->sec].flags & RCC_S_COMDAT; }

/* A section for one definition. Its first symbol, which stands for the section, is made here. */
static int RCC_xnewpart(RCC_State *S, const char *part, const char *name, int flags, int align, int *sym) {
    int k = RCC_newsec(S, RCC_fmt(S, "%s$%s", part, name), flags | RCC_S_COMDAT, align);
    *sym = RCC_newsym(S, ".L", k, 0, 0, RCC_LOCAL, 0);
    return k;
}

/* Moves the contents of a section to the pieces' new places. */
static void RCC_xmovepieces(RCC_State *S, int sec, const RCC_XPieces *l) {
    RCC_Buf old = S->sec[sec].d;
    RCC_Rel *rel = S->sec[sec].rel;
    int i, n = S->sec[sec].nrel, bss = S->sec[sec].flags & RCC_S_BSS;
    memset(&S->sec[sec].d, 0, sizeof old);
    S->sec[sec].rel = NULL;
    S->sec[sec].nrel = S->sec[sec].crel = 0;
    for (i = 0; i < l->n; i++) {
        const RCC_XPiece *p = &l->p[i];
        uint64_t end = i + 1 < l->n ? p[1].from : old.n;
        RCC_Buf *b = &S->sec[p->sec].d;
        if (end <= p->from) continue;
        if (S->sec[p->sec].flags & RCC_S_BSS) { b->n = (size_t)(end + (uint64_t)p->delta); continue; }
        if (bss) { RCC_put(S, b, NULL, (size_t)(end - p->from)); continue; }
        RCC_padto(S, b, (size_t)(p->from + (uint64_t)p->delta));
        RCC_put(S, b, old.p + p->from, (size_t)(end - p->from));
    }
    for (i = 0; i < n; i++) {
        const RCC_XPiece *p = RCC_xpiece(l, rel[i].off);
        RCC_addrel(S, p->sec, rel[i].off + (uint64_t)p->delta, rel[i].type, rel[i].sym, rel[i].add);
    }
    free(old.p);
    free(rel);
}

static void RCC_xcoffsplit(RCC_State *S) {
    static const char *const names[] = {"", ".text", ".rdata", ".data", ".data"}; /* GNU ld goes by the names, and this is how g++ does it */
    struct RCC_XState *x = S->x;
    int i, j, k, sec, nsym = S->nlsym, nold = 0, cold = 0, *old = NULL;
    RCC_XPieces text = {0}, l;
    RCC_Sec *s;
    for (sec = RCC_TEXT; sec <= RCC_BSS; sec++) {
        RCC_LSym **v = RCC_alloc(S, &S->tmp, (size_t)nsym * sizeof *v);
        int n = 0, al = S->sec[sec].align, *made;
        uint64_t at = 0, to = 0; /* the end of what is dealt with, and where that is now */
        for (i = 1; i < nsym; i++) {
            RCC_LSym *y = &S->lsym[i];
            if (y->sec == sec && y->bind == RCC_WEAK && y->size && !(y->decl && y->decl->weak == 2)) v[n++] = y;
        }
        qsort(v, (size_t)n, sizeof *v, RCC_xbyval);
        for (made = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *made), i = 0; i < n; i++) made[i] = (int)(v[i] - S->lsym);
        memset(&l, 0, sizeof l);
        RCC_xaddpiece(S, &l, 0, 0, sec, 0);
        for (i = 0; i < n; i++) {
            RCC_LSym *y = &S->lsym[made[i]], *z;
            uint64_t val = y->val, end = val + y->size;
            int sym, part = 1;
            if (val < at) continue; /* another name for the same thing: below */
            to += val - at;
            while (part < al && !(val & (uint64_t)part)) part *= 2;
            k = RCC_xnewpart(S, names[sec], y->name, S->sec[sec].flags & ~RCC_S_BSS, part, &sym);
            RCC_xaddpiece(S, &l, val, -(int64_t)val, k, sym);
            for (at = end, end = to; (at - end) % (uint64_t)al; end++) {}
            to = end; /* what follows stays aligned */
            RCC_xaddpiece(S, &l, at, (int64_t)(to - at), sec, 0);
            for (j = i + 1; j < n && (z = &S->lsym[made[j]])->val == val; j++) { /* they get copies: other files' copies have one name each */
                if (!z->refd) { z->sec = RCC_SEC_UNDEF; continue; }
                RCC_GROW(S, old, nold, cold);
                old[nold++] = made[j];
            }
        }
        if (l.n == 1) { if (sec == RCC_TEXT) text = l; else free(l.p); continue; }
        RCC_xmovepieces(S, sec, &l);
        for (i = 1; i < nsym; i++) {
            RCC_LSym *y = &S->lsym[i];
            const RCC_XPiece *p;
            if (y->sec != sec || i == x->textsym) continue;
            p = RCC_xpiece(&l, y->val);
            y->val += (uint64_t)p->delta;
            y->sec = p->sec;
            if (y->bind == RCC_WEAK && p->sym) y->bind = RCC_GLOBAL;
        }
        if (sec == RCC_TEXT) text = l; else free(l.p);
    }
    if (x->ehsec) { /* the unwind table follows: one entry of 12 bytes for each function */
        memset(&l, 0, sizeof l);
        for (i = 0, k = x->ehsec; i < S->sec[k].nrel; i++) {
            RCC_Rel *r = &S->sec[k].rel[i];
            const RCC_XPiece *p;
            int end = r->off % 12 == 4, sym, to;
            if (r->sym != x->textsym) continue;
            p = RCC_xpiece(&text, (uint64_t)(r->add - end));
            r->add += p->delta;
            if (!p->sym) { if (!end && (!l.n || l.p[l.n - 1].sec != k)) RCC_xaddpiece(S, &l, r->off, 0, k, 0); continue; }
            r->sym = p->sym;
            if (end) continue;
            to = RCC_xnewpart(S, ".pdata", S->sec[p->sec].name + 6, 0, 4, &sym);
            S->sec[to].symidx = p->sec;
            RCC_xaddpiece(S, &l, S->sec[k].rel[i].off, -(int64_t)S->sec[k].rel[i].off, to, sym);
        }
        for (i = 0, j = 0; i < l.n; i++) if (!l.p[i].sym) { /* close the gaps */
            l.p[i].delta = j - (int64_t)l.p[i].from;
            j += (int)((i + 1 < l.n ? l.p[i + 1].from : S->sec[k].d.n) - l.p[i].from);
        }
        if (l.n) RCC_xmovepieces(S, k, &l);
        free(l.p);
    }
    free(text.p);
    for (i = 0; i < nold; i++) {
        int n = S->nsec, from = S->lsym[old[i]].sec, sym, to = from, pass;
        for (pass = 0; pass < 2; pass++) { /* the thing itself, and its entry in the unwind table */
            if (pass) {
                for (from = x->ehsec ? 1 : n; from < n && !(S->sec[from].symidx == S->lsym[old[i]].sec && !strncmp(S->sec[from].name, ".pdata$", 7)); from++) {}
                if (from == n) break;
            }
            j = RCC_xnewpart(S, pass ? ".pdata" : names[S->sec[from].flags & RCC_S_EXEC ? 1 : S->sec[from].flags & RCC_S_WRITE ? 3 : 2], S->lsym[old[i]].name, S->sec[from].flags, S->sec[from].align, &sym);
            s = &S->sec[from];
            RCC_put(S, &S->sec[j].d, s->d.p, s->d.n);
            for (k = 0; k < S->sec[from].nrel; k++) {
                RCC_Rel r = S->sec[from].rel[k];
                RCC_addrel(S, j, r.off, r.type, pass && S->lsym[r.sym].sec == S->lsym[old[i]].sec ? to : r.sym, r.add);
            }
            if (pass) S->sec[j].symidx = S->lsym[to].sec; else to = sym;
        }
        S->lsym[old[i]].sec = S->lsym[to].sec;
    }
    free(old);
    for (i = 1; i < S->nsec; i++) { /* GNU ld warns if the sizes differ, and g++ fills up data to 16 bytes */
        s = &S->sec[i];
        if (s->flags & RCC_S_COMDAT && !(s->flags & RCC_S_EXEC) && !s->symidx) { RCC_padto(S, &s->d, RCC_ALIGN(s->d.n, (size_t)16)); if (s->align < 16) s->align = 16; }
    }
}

/* The symbols that stand for the sections; they come before all others. */
static int RCC_xcoffsecs(RCC_State *S, RCC_Buf *sym, RCC_Buf *str, int n) {
    int i;
    for (i = 1; i < S->nlsym; i++) {
        RCC_LSym *y = &S->lsym[i];
        const RCC_Sec *s = &S->sec[y->sec > 0 ? y->sec : 0];
        if (!RCC_xcomdat(S, y) || strcmp(y->name, ".L") || y->val || y->out || y->bind != RCC_LOCAL || y->decl) continue;
        y->out = n;
        n += 2;
        RCC_coffsym(S, sym, str, s->name, 0, s->osec, 0, 3, 1);
        RCC_putint(S, sym, s->d.n, 4);
        RCC_putint(S, sym, (uint64_t)s->nrel, 2);
        RCC_putint(S, sym, 0, 6);
        RCC_putint(S, sym, 0, 2);
        RCC_putint(S, sym, 2, 4); /* any copy will do. (The unwind tables should have 5, "kept if that section is", but GNU ld goes by the names.) */
    }
    return n;
}
