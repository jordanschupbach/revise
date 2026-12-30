/* Code generation shared by all CPUs: frame layout, parallel moves, the fast
   register allocator used without optimization, and the emission loop. */

#define RCC_NOLOC 0x7fffffff
#define RCC_BYTE(x) (*S->cp++ = (char)(x))

/* The value operands of v, looking through instructions folded into it. */
static int RCC_opnds(RCC_State *S, int v, int *out, int max) {
    RCC_Func *f = S->f;
    RCC_Ins *i = &f->ins[v];
    int n = 0, k, x, o[3];
    if (i->op == RCC_CALL || i->op == RCC_RET) {
        if (i->op == RCC_CALL && !RCC_isleaf(f->ins[i->a].op)) out[n++] = i->a;
        for (k = 0; k < i->c; k++) {
            x = f->arg[i->b + k].v;
            if (n < max && !RCC_isleaf(f->ins[x].op)) out[n++] = x;
        }
        return n;
    }
    if (i->op == RCC_PHI) return 0;
    o[0] = i->a; o[1] = i->b; o[2] = i->c;
    for (k = 0; k < 3; k++) {
        if (!(x = o[k]) || RCC_isleaf(f->ins[x].op)) continue;
        if (f->ins[x].fl & RCC_FOLDED) n += RCC_opnds(S, x, out + n, max - n);
        else out[n++] = x;
    }
    return n;
}

static int RCC_hasres(const RCC_Ins *i) { return i->ty != 0; }

/* ---- frame ---- */

static int RCC_framealloc(RCC_State *S, int64_t size, int align) {
    if (size > 0x7fff0000 - S->frame) RCC_error(S, 0, "stack frame too large");
    S->frame = (int)RCC_ALIGN(S->frame + size, (int64_t)align);
    return -S->frame;
}

/* A stack home for a register-sized value. */
static int RCC_home(RCC_State *S, int ty) {
    if (ty >= RCC_LD) return RCC_framealloc(S, 16, 16);
    return S->nfree ? S->freehome[--S->nfree] : RCC_framealloc(S, 8, 8);
}

static void RCC_freehome(RCC_State *S, int off) {
    RCC_GROW(S, S->freehome, S->nfree, S->cfree);
    S->freehome[S->nfree++] = off;
}

/* ---- code buffer ---- */

static void RCC_room(RCC_State *S, size_t n) {
    RCC_Buf *b = &S->sec[RCC_TEXT].d;
    if (S->cp) b->n = (size_t)(S->cp - b->p);
    S->cp = RCC_reserve(S, b, n);
}

static int RCC_here(RCC_State *S) { return (int)(S->cp - S->sec[RCC_TEXT].d.p); }

static void RCC_code32(RCC_State *S, uint32_t v) {
    RCC_wr(S->cp, v, 4);
    S->cp += 4;
}

/* Records that the code at offset at refers to a block. */
static void RCC_fixup(RCC_State *S, int at, int blk, int kind) {
    while (S->nfix + 3 > S->cfix) S->fix = RCC_grow(S, S->fix, &S->cfix, sizeof *S->fix);
    S->fix[S->nfix++] = at;
    S->fix[S->nfix++] = blk;
    S->fix[S->nfix++] = kind;
}

/* A link symbol for a floating constant in the read-only section. */
static int RCC_fcsym(RCC_State *S, const RCC_Ins *c) {
    uint64_t bits = (uint64_t)c->imm;
    int h, sz = c->ty == RCC_F32 ? 4 : c->ty == RCC_F64 ? 8 : 16;
    uint8_t b[16];
    if (c->a) return c->a;
    h = (int)((bits ^ bits >> 47 ^ bits >> 23 ^ bits >> 52) & 63);
    if (S->fcache[h].unit != S->unit * 16 + sz || S->fcache[h].bits != bits) {
        RCC_wr(b, bits, 8);
        RCC_wr(b + 8, bits, 8);
        S->fcache[h].sym = RCC_blob(S, RCC_RODATA, b, (size_t)sz, sz);
        S->fcache[h].bits = bits;
        S->fcache[h].unit = S->unit * 16 + sz;
    }
    return S->fcache[h].sym;
}

/* Encodes a long double constant in the target's format. */
static void RCC_ldbytes(RCC_State *S, long double f, uint8_t *b) {
    uint64_t hi = 0, lo = 0;
    int e = 0, neg = f < 0 || (f == 0 && 1 / f < 0), i, bits = S->arch == RCC_X64 ? 64 : 113;
    memset(b, 0, 16);
    if (neg) f = -f;
    if (f != f || (f != 0 && f / 2 == f)) {
        lo = f != f ? 1 : 0; /* NaN or infinity */
        e = 0x7fff;
        if (S->arch == RCC_X64) lo = (uint64_t)1 << 63 | lo << 62;
        else { hi = lo << 47; lo = 0; }
    } else if (f != 0) {
        while (f >= 18446744073709551616.0L) { f /= 18446744073709551616.0L; e += 64; }
        while (f < 1 && e > -16400) { f *= 18446744073709551616.0L; e -= 64; }
        while (f >= 2) { f /= 2; e++; }
        for (i = 0; i < bits; i++) { /* most significant bit first */
            int d = f >= 1;
            hi = hi << 1 | lo >> 63;
            lo = lo << 1 | (unsigned)d;
            if (d) f -= 1;
            f *= 2;
        }
        e += 16383;
        if (e <= 0) { lo = 0; hi = 0; e = 0; }
        if (S->arch != RCC_X64) hi &= ((uint64_t)1 << 48) - 1;
    }
    RCC_wr(b, lo, 8);
    if (S->arch == RCC_X64) RCC_wr(b + 8, (uint64_t)(e | neg << 15), 2);
    else RCC_wr(b + 8, hi | (uint64_t)(e | neg << 15) << 48, 8);
}

static int RCC_ldconst(RCC_State *S, long double f) {
    uint8_t b[16];
    RCC_ldbytes(S, f, b);
    return RCC_blob(S, RCC_RODATA, b, 16, 16);
}

/* Must the address of this symbol come from the global offset table? */
static int RCC_viagot(RCC_State *S, int sym) {
    RCC_LSym *y = &S->lsym[sym];
    if (y->bind == RCC_LOCAL || y->hidden) return 0;
    if (S->os == RCC_WINDOWS) return RCC_EXT_CELL(y);
    if (S->pic) return 1;
    if (y->sec != RCC_SEC_UNDEF) return 0;
    /* a position-independent program cannot take the address of a function in
       a shared library directly; the same goes for data on macOS and, for other
       linkers, on arm64: they allow no copy of it there */
    return y->bind == RCC_WEAK || S->gotdata || (y->type == RCC_ST_FUNC && !(y->decl && y->decl->defined & 1 && !y->decl->gnu_inline)) ||
           ((S->os == RCC_MACOS || S->arch == RCC_ARM64) && !(y->decl && ((y->decl->defined & 1 && !y->decl->gnu_inline) || y->decl->tentative)));
}

/* ---- parallel moves ---- */

typedef struct { int dst, src, ty, v; } RCC_Mv; /* src is RCC_NOLOC for leaves */

static void RCC_addmv(RCC_State *S, RCC_Mv *m, int *n, int dst, int v) {
    RCC_Ins *i = RCC_I(v);
    m[*n].dst = dst;
    m[*n].src = RCC_isleaf(i->op) ? RCC_NOLOC : S->loc[v];
    m[*n].ty = i->ty;
    m[(*n)++].v = v;
}

/* Performs all moves as if at once. */
static void RCC_pmove(RCC_State *S, RCC_Mv *m, int n) {
    const RCC_Arch *A = S->A;
    int i, j, k = 0, progress;
    for (i = j = 0; i < n; i++) /* leaves depend on nothing: do them last */
        if (m[i].src != RCC_NOLOC && m[i].src != m[i].dst) { RCC_Mv t = m[j]; m[j++] = m[i]; if (i != j - 1) m[i] = t; }
    k = j;
    while (k) {
        progress = 0;
        for (i = 0; i < k; i++) {
            for (j = 0; j < k && (j == i || m[j].src != m[i].dst); j++) {}
            if (j < k) continue;
            RCC_room(S, 256);
            A->mov(S, m[i].ty, m[i].dst, m[i].src);
            m[i] = m[--k];
            m[k].src = m[k].dst = 0; /* spent */
            i--;
            progress = 1;
        }
        if (!progress) { /* only cycles are left: break one */
            int t = RCC_isfp(m[0].ty) ? A->fscratch[0] : A->scratch[0];
            RCC_room(S, 256);
            A->mov(S, m[0].ty, t, m[0].src);
            m[0].src = t;
        }
    }
    for (i = 0; i < n; i++)
        if (m[i].src == RCC_NOLOC) { RCC_room(S, 256); A->leaf(S, m[i].dst, m[i].v); }
}

/* ---- operand access for the emitters ---- */

/* A register that holds v, using scratch register s if v is not in one. */
static int RCC_src(RCC_State *S, int v, int s) {
    RCC_Ins *i = RCC_I(v);
    if (RCC_isleaf(i->op)) { S->A->leaf(S, s, v); return s; }
    if (S->loc[v] >= 0) return S->loc[v];
    S->A->mov(S, i->ty, s, S->loc[v]);
    return s;
}

static int RCC_dst(RCC_State *S, int v, int s) { return S->loc[v] >= 0 ? S->loc[v] : s; }

/* Stores the result to its home, if it has no register. */
static void RCC_done(RCC_State *S, int v, int r) {
    if (S->loc[v] != r) S->A->mov(S, RCC_I(v)->ty, S->loc[v], r);
}

/* ---- the fast allocator: one forward pass, no liveness analysis ---- */

static uint64_t RCC_usable(RCC_State *S, int ty) {
    const uint8_t *o = RCC_isfp(ty) ? S->A->forder : S->A->iorder;
    uint64_t m = 0;
    for (; *o != 255; o++) m |= (uint64_t)1 << *o;
    return m & ~S->A->callee;
}

static int RCC_pickreg(RCC_State *S, int ty, uint64_t avoid) {
    const uint8_t *o = RCC_isfp(ty) ? S->A->forder : S->A->iorder;
    avoid |= S->busy | S->A->callee;
    for (; *o != 255; o++) if (!(avoid >> *o & 1)) return *o;
    return -1;
}

/* Moves the value in register r elsewhere. */
static void RCC_evict(RCC_State *S, int r, uint64_t avoid, int tostack) {
    int v = S->regval[r], ty = RCC_I(v)->ty, to = tostack ? -1 : RCC_pickreg(S, ty, avoid);
    if (to < 0) to = RCC_home(S, ty);
    else { S->busy |= (uint64_t)1 << to; S->regval[to] = v; }
    RCC_room(S, 256);
    S->A->mov(S, ty, to, r);
    S->loc[v] = to;
    S->busy &= ~((uint64_t)1 << r);
}

static void RCC_evictall(RCC_State *S, uint64_t which, uint64_t avoid, int tostack) {
    int r;
    uint64_t m = S->busy & which;
    for (r = 0; r < 64; r++) if (m >> r & 1) RCC_evict(S, r, which | avoid, tostack);
}

static void RCC_fastalloc(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    int ops[300], n, k, r, hint = RCC_NOLOC;
    uint64_t cl, opregs = 0;
    /* homes of values that died in the last instruction are only free now */
    for (k = 0; k < S->ndead; k++) RCC_freehome(S, S->dead[k]);
    S->ndead = 0;
    n = RCC_opnds(S, v, ops, 290);
    for (k = 0; k < n; k++) { /* release operands that die here */
        int x = ops[k];
        if (S->loc[x] >= 0) opregs |= (uint64_t)1 << S->loc[x];
        if (--RCC_I(x)->uses > 0) continue;
        r = S->loc[x];
        if (r >= 0) { S->busy &= ~((uint64_t)1 << r); if (!k) hint = r; }
        else if (RCC_I(x)->ty < RCC_LD) S->dead[S->ndead++] = r;
    }
    cl = S->A->clobbers(S, i);
    if (cl & S->busy) RCC_evictall(S, cl, opregs, i->op == RCC_CALL);
    if (i->op >= RCC_JMP) { RCC_evictall(S, ~(uint64_t)0, 0, 1); return; }
    i = RCC_I(v);
    if (!RCC_hasres(i)) return;
    if (i->ty == RCC_LD) { S->loc[v] = RCC_home(S, RCC_LD); return; }
    opregs = 0;
    if (i->op == RCC_PARAM) { /* leave the registers of later parameters alone */
        RCC_Ins *p;
        for (p = i; p->op == RCC_PARAM; p = RCC_I(p->next)) if (p != i) opregs |= (uint64_t)1 << p->imm;
        hint = (int)i->imm;
    }
    k = RCC_isfp(i->ty);
    /* the result must survive until the clobbers have happened */
    if (hint == RCC_NOLOC || (hint >= 32) != k || S->busy >> hint & 1 || !(RCC_usable(S, i->ty) >> hint & 1)) hint = RCC_pickreg(S, i->ty, opregs);
    if (hint < 0) { /* evict a register that no operand of this instruction uses */
        const uint8_t *o = k ? S->A->forder : S->A->iorder;
        for (r = *o; *o != 255; o++) {
            int j;
            if (S->A->callee >> *o & 1) continue;
            for (j = 0; j < n && S->loc[ops[j]] != *o; j++) {}
            if (j == n) { r = *o; break; }
        }
        RCC_evict(S, r, 0, 1);
        hint = r;
    }
    S->loc[v] = hint;
    S->busy |= (uint64_t)1 << hint;
    S->regval[hint] = v;
}

/* ---- emission ---- */

static void RCC_phimoves(RCC_State *S, int b) {
    RCC_Func *f = S->f;
    int s = f->blk[b].succ[0], v, k, n = 0, cnt = 0;
    RCC_Mv small[32], *m = small;
    if (!s || f->ins[f->blk[s].first].op != RCC_PHI) return;
    for (v = f->blk[s].first; f->ins[v].op == RCC_PHI; v = f->ins[v].next) cnt++;
    if (cnt > 32) m = RCC_alloc(S, &S->tmp, (size_t)cnt * sizeof *m);
    for (k = 0; k < f->blk[s].npred && f->pool[f->blk[s].pred + k] != b; k++) {}
    if (k == f->blk[s].npred) return; /* there was a block without code in between */
    for (v = f->blk[s].first; f->ins[v].op == RCC_PHI; v = f->ins[v].next)
        if (S->loc[v] != RCC_NOLOC && f->pool[f->ins[v].b + k]) RCC_addmv(S, m, &n, S->loc[v], f->pool[f->ins[v].b + k]);
    RCC_pmove(S, m, n);
}

/* Marks the blocks that control can reach. */
static void RCC_reach(RCC_State *S, RCC_Func *f) {
    int n = 0, i, b, *stk;
    RCC_Blk *k;
    for (b = 1; b < f->nblk; b++) f->blk[b].live = 0;
    stk = RCC_alloc(S, &S->tmp, (size_t)f->nblk * sizeof *stk);
#define RCC_VISIT(x) if ((x) && !f->blk[x].live) { f->blk[x].live = 1; stk[n++] = (x); }
    RCC_VISIT(f->entry);
    while (n) {
        k = &f->blk[stk[--n]];
        RCC_VISIT(k->succ[0]);
        RCC_VISIT(k->succ[1]);
        for (i = 0; i < k->ntab; i++) RCC_VISIT(f->pool[k->tab + i]);
    }
#undef RCC_VISIT
}

static void RCC_regalloc(RCC_State *S, RCC_Func *f);

/* A comparison can be fused with the branch right after it. */
static int RCC_fusable(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v), *n = RCC_I(i->next);
    return i->uses == 1 && i->next && RCC_iscmp(i->op) && n->op == RCC_BR && n->a == v;
}

static void RCC_emitfunc(RCC_State *S, RCC_Decl *d, RCC_Func *f) {
    int b, v, next, k, sym, i;
    RCC_LSym *y;
    RCC_Sec *t = &S->sec[RCC_TEXT];
    RCC_Func *oldf = S->f;
    S->f = f;
    if (f->asmloc) RCC_error(S, f->asmloc, "inline assembly is not supported");
    d->defined |= 4;
    d->used = 1;
    sym = RCC_link(S, d);
    S->nland = S->nfix = S->nfree = S->ndead = S->ldtmp = S->regsave = S->framesize = 0;
    S->frame = S->opt && S->os == RCC_WINDOWS && f->hasalloca ? 224 : 0; /* for the saved registers, which unwinding needs near rbp */
    S->busy = 0;
    S->usedcallee = RCC_EXT_SAVES(d);
    if (f->nins > S->cloc) { free(S->loc); S->cloc = f->nins + f->nins / 2; S->loc = RCC_xrealloc(S, NULL, (size_t)S->cloc * sizeof *S->loc); }
    for (v = 0; v < f->nins; v++) {
        S->loc[v] = RCC_NOLOC;
        /* whatever the code refers to must be emitted too */
        if (f->ins[v].op == RCC_ADDR && f->ins[v].uses) { S->lsym[f->ins[v].a].refd = 1; RCC_need(S, S->lsym[f->ins[v].a].decl); }
        if (f->ins[v].op == RCC_SLOT && f->ins[v].uses) f->slot[f->ins[v].a].used = 1;
    }
    RCC_reach(S, f);
    for (i = 1; i < f->nslot; i++) {
        RCC_SlotI *s = &f->slot[i];
        if (s->used && !s->fixed) s->off = RCC_framealloc(S, s->size, s->align > 16 ? 16 : s->align < 8 && s->size >= 8 ? 8 : s->align);
    }
    if (S->opt) RCC_regalloc(S, f);
    RCC_padto(S, &t->d, RCC_ALIGN(t->d.n, (size_t)16));
    S->cp = NULL;
    RCC_room(S, 512);
    S->fnstart = RCC_here(S);
    S->A->prologue(S);
    for (b = f->entry; b; b = next) {
        for (next = f->blk[b].next; next && !f->blk[next].live; next = f->blk[next].next) {}
        if (!f->blk[b].live) continue;
        RCC_room(S, 512);
        f->blk[b].label = RCC_here(S);
        S->cur = b;
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *in = &f->ins[v];
            if (in->op == RCC_PHI || in->op == RCC_NOP || in->fl & RCC_FOLDED) continue;
            RCC_room(S, 512);
            if (!S->opt) {
                if (!in->uses && in->op < RCC_PARAM && in->op != RCC_NOP && !(in->fl & RCC_VOL)) continue;
                if (RCC_fusable(S, v)) { in->fl |= RCC_FOLDED; continue; }
                RCC_fastalloc(S, v);
                in = &f->ins[v];
            } else if (in->op == RCC_JMP) {
                RCC_phimoves(S, b);
            } else if (in->op == RCC_PARAM) { /* all parameters move at once */
                RCC_Mv mv[40];
                for (k = 0;; v = f->ins[v].next) {
                    mv[k].dst = S->loc[v];
                    mv[k].src = (int)f->ins[v].imm;
                    mv[k].ty = f->ins[v].ty;
                    mv[k].v = v;
                    if (S->loc[v] != RCC_NOLOC) k++; /* else unused */
                    if (f->ins[f->ins[v].next].op != RCC_PARAM) break;
                }
                RCC_pmove(S, mv, k);
                continue;
            }
            RCC_room(S, 512);
            k = RCC_here(S);
            S->A->ins(S, v, next);
            (void)k;
            RCC_EXT_EMITTED(S, f->ins[v].op, f->blk[b], k)
        }
    }
    RCC_room(S, 512);
    S->A->finish(S);
    t->d.n = (size_t)RCC_here(S);
    S->cp = NULL;
    y = &S->lsym[sym];
    if (y->sec != RCC_SEC_UNDEF && y->sec != RCC_SEC_DYN && y->bind != RCC_WEAK) RCC_error(S, d->loc, "redefinition of '%s'", y->name);
    y->sec = RCC_TEXT;
    y->type = RCC_ST_FUNC;
    y->val = (uint64_t)S->fnstart;
    y->size = t->d.n - (size_t)S->fnstart;
    for (k = 0; k < f->nlab; k += 2) {
        S->lsym[f->lab[k + 1]].sec = RCC_TEXT;
        S->lsym[f->lab[k + 1]].val = (uint64_t)f->blk[f->lab[k]].label;
    }
    if (d->is_inline && !d->is_extern && !d->is_static) y->bind = RCC_WEAK;
    for (k = 0; k < 2; k++)
        if (k ? d->dtor : d->ctor) {
            RCC_Sec *s = &S->sec[k ? RCC_FINIARR : RCC_INITARR];
            RCC_putint(S, &s->d, 0, 8);
            RCC_addrel(S, k ? RCC_FINIARR : RCC_INITARR, s->d.n - 8, RCC_R_ABS64, sym, 0);
        }
    for (k = S->nland; k; k -= 3) *RCC_succ(f, S->land[k - 3], S->land[k - 2]) = S->land[k - 1]; /* for the inliner */
    if (S->opt) for (b = f->entry; b; b = f->blk[b].next) f->blk[b].live = 1;
    S->f = oldf;
}
