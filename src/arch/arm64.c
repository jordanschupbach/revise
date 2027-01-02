/* AArch64: instruction selection and encoding, for Linux and macOS. x16, x17,
   x30, v30 and v31 are scratch; x18 belongs to the system. x29 is the frame
   pointer, with the caller's x29 and x30 stored where it points. */

enum { RCC_X16 = 16, RCC_X17, RCC_FP = 29, RCC_X30, RCC_SP };
/* fixups: 0 is a 26-bit branch, positive a jump table entry, and */
enum { RCC_FIX_BR19 = -1, RCC_FIX_ADR = -2 };

typedef struct { int base, idx, shifted, sym; int64_t disp; } RCC_AMem;

static void RCC_a(RCC_State *S, uint32_t w) { RCC_code32(S, w); }

/* rd = rn op rm, for encodings with registers in the usual places */
static void RCC_a3(RCC_State *S, uint32_t op, int w, int rd, int rn, int rm) {
    RCC_a(S, op | (uint32_t)w << 31 | (uint32_t)(rm & 31) << 16 | (uint32_t)(rn & 31) << 5 | (uint32_t)(rd & 31));
}

static void RCC_amovi(RCC_State *S, int rd, int64_t v, int w) {
    uint64_t u = w ? (uint64_t)v : (uint32_t)v, inv = w ? ~u : (uint32_t)~u;
    int i, n = 0, z = 0, first = 1, neg;
    for (i = 0; i < (w ? 4 : 2); i++) {
        if (u >> 16 * i & 0xffff) n++;
        if (inv >> 16 * i & 0xffff) z++;
    }
    if (!u) { RCC_a(S, 0x52800000u | (uint32_t)rd); return; }
    neg = z < n; /* start from all ones instead of zeroes */
    for (i = 0; i < (w ? 4 : 2); i++) {
        uint32_t h = (uint32_t)(u >> 16 * i) & 0xffff;
        if (h == (neg ? 0xffff : 0) && !(first && i == (w ? 3 : 1))) continue;
        if (first && neg) h ^= 0xffff;
        RCC_a(S, (first ? (neg ? 0x12800000u : 0x52800000u) : 0x72800000u) | (uint32_t)w << 31 | (uint32_t)i << 21 | h << 5 | (uint32_t)rd);
        first = 0;
    }
}

/* rd = rn + k; either may be the stack pointer. t: scratch for large k. */
static void RCC_aaddi(RCC_State *S, int w, int rd, int rn, int64_t k, int t) {
    uint32_t op = k < 0 ? 0x51000000 : 0x11000000;
    uint64_t u = k < 0 ? 0 - (uint64_t)k : (uint64_t)k;
    if (u >> 24) {
        RCC_amovi(S, t, k, w);
        RCC_a3(S, 0x0b206000, w, rd, rn, t); /* extended form, which allows sp */
        return;
    }
    if (u >> 12) {
        RCC_a(S, op | 1u << 22 | (uint32_t)w << 31 | (uint32_t)(u >> 12) << 10 | (uint32_t)rn << 5 | (uint32_t)rd);
        rn = rd;
        u &= 4095;
        if (!u) return;
    }
    if (u || rd != rn) RCC_a(S, op | (uint32_t)w << 31 | (uint32_t)u << 10 | (uint32_t)rn << 5 | (uint32_t)rd);
}

/* The N:immr:imms field for a logical immediate, or -1 if there is none. */
static int RCC_alogimm(uint64_t v, int w) {
    int size, ones, rot;
    uint64_t m, e;
    if (!w) v = (uint32_t)v | v << 32;
    if (!v || !~v) return -1;
    for (size = 64; size > 2; size /= 2) { /* the shortest repeating pattern */
        m = ((uint64_t)1 << size / 2) - 1;
        if ((v & m) != (v >> size / 2 & m)) break;
    }
    m = size == 64 ? ~(uint64_t)0 : ((uint64_t)1 << size) - 1;
    e = v & m;
    for (rot = 0; rot < size; rot++) { /* rotate until it is a run of ones at the bottom */
        if (e & 1 && !(e & (e + 1))) break;
        e = (e >> 1 | e << (size - 1)) & m;
    }
    if (rot == size) return -1;
    for (ones = 0; ones < 64 && e >> ones & 1; ones++) {}
    return (size == 64) << 12 | ((size - rot) & (size - 1)) << 6 | ((~(size * 2 - 1) & 63) | (ones - 1));
}

/* Loads or stores rt. lg: log2 of the size, 4 for 128 bits. opc: 0 store, 1
   load, 2 load and sign-extend to 64 bits, 3 to 32 bits. */
static void RCC_amem(RCC_State *S, int opc, int lg, int fp, int rt, const RCC_AMem *m) {
    uint32_t op = 0x38000000u | (uint32_t)(lg & 3) << 30 | (uint32_t)fp << 26 | (uint32_t)(lg == 4 ? opc + 2 : opc) << 22 | (uint32_t)(m->base & 31) << 5 | (uint32_t)(rt & 31);
    if (m->idx >= 0) RCC_a(S, op | 0x206800 | (uint32_t)m->shifted << 12 | (uint32_t)m->idx << 16);
    else if (m->sym) {
        RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_LO12, m->sym, m->disp);
        S->sec[RCC_TEXT].rel[S->sec[RCC_TEXT].nrel - 1].sh = (uint8_t)lg;
        RCC_a(S, op | 1u << 24);
    } else if (m->disp >= 0 && !(m->disp & ((1 << lg) - 1)) && m->disp >> lg < 4096) RCC_a(S, op | 1u << 24 | (uint32_t)(m->disp >> lg) << 10);
    else RCC_a(S, op | ((uint32_t)m->disp & 511) << 12);
}

static int RCC_aoffok(int64_t d, int lg) { return (d >= -256 && d < 256) || (d >= 0 && !(d & ((1 << lg) - 1)) && d >> lg < 4096); }

/* base + disp, using scratch register t if the offset does not fit */
static RCC_AMem RCC_abase(RCC_State *S, int base, int64_t disp, int lg, int t) {
    RCC_AMem m;
    m.idx = -1;
    m.shifted = m.sym = 0;
    m.base = base;
    m.disp = disp;
    if (base == RCC_FP && S->framesize && !RCC_aoffok(disp, lg)) { /* the stack pointer is nearer */
        m.base = RCC_SP;
        m.disp = disp + S->framesize;
    }
    if (!RCC_aoffok(m.disp, lg)) {
        RCC_aaddi(S, 1, t, m.base, m.disp, t);
        m.base = t;
        m.disp = 0;
    }
    return m;
}

static int RCC_alg(int ty) { return ty >= RCC_LD ? 4 : ty == RCC_I64 || ty == RCC_F64 ? 3 : ty == RCC_I32 || ty == RCC_U32 || ty == RCC_F32 ? 2 : ty >= RCC_I16 ? 1 : 0; }

static void RCC_a64mov(RCC_State *S, int ty, int dst, int src) {
    RCC_AMem m;
    int lg = RCC_alg(ty);
    if (dst == src) return;
    if (src < 0 && dst < 0) {
        RCC_a64mov(S, ty >= RCC_LD ? ty : RCC_F64, 62, src);
        src = 62;
        if (ty < RCC_LD) lg = 3;
    }
    if (src < 0 || dst < 0) {
        m = RCC_abase(S, RCC_FP, src < 0 ? src : dst, lg, RCC_X30);
        RCC_amem(S, src < 0, lg, (src < 0 ? dst : src) >= 32, src < 0 ? dst : src, &m);
    } else if (dst >= 32 && src >= 32) {
        if (ty >= RCC_LD) RCC_a3(S, 0x4ea01c00, 0, dst, src, src); /* mov v.16b */
        else RCC_a3(S, ty == RCC_F32 ? 0x1e204000 : 0x1e604000, 0, dst, src, 0);
    } else if (dst >= 32) RCC_a3(S, lg == 3 ? 0x1e670000 : 0x1e270000, lg == 3, dst, src, 0);
    else if (src >= 32) RCC_a3(S, lg == 3 ? 0x1e660000 : 0x1e260000, lg == 3, dst, src, 0);
    else RCC_a3(S, 0x2a000000, lg == 3, dst, 31, src);
}

static void RCC_aadrp(RCC_State *S, int rd, int type, int sym, int64_t add) {
    RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), type, sym, add);
    RCC_a(S, 0x90000000u | (uint32_t)rd);
}

/* rd = address of a symbol */
static void RCC_asymaddr(RCC_State *S, int rd, int sym, int64_t add) {
    if (RCC_viagot(S, sym)) {
        RCC_aadrp(S, rd, RCC_R_GOTPAGE21, sym, 0);
        RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_GOTLO12, sym, 0);
        RCC_a3(S, 0xf9400000, 0, rd, rd, 0);
        if (add) RCC_aaddi(S, 1, rd, rd, add, rd == RCC_X17 ? RCC_X16 : RCC_X17);
        return;
    }
    RCC_aadrp(S, rd, RCC_R_PAGE21, sym, add);
    RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_LO12, sym, add);
    RCC_a3(S, 0x91000000, 0, rd, rd, 0);
}

static int RCC_a64slot(RCC_State *S, const RCC_Ins *l) {
    RCC_SlotI *s = &S->f->slot[l->a];
    return s->off + (s->fixed ? 16 : 0);
}

static void RCC_a64leaf(RCC_State *S, int dst, int v) {
    RCC_Ins *i = RCC_I(v);
    RCC_AMem m;
    int lg = RCC_alg(i->ty);
    if (dst < 0) {
        int t = i->ty >= RCC_LD ? 62 : RCC_X17;
        if (i->ty < RCC_LD && !i->imm && (i->op == RCC_ICONST || i->op == RCC_FCONST)) t = 31;
        else RCC_a64leaf(S, t, v);
        m = RCC_abase(S, RCC_FP, dst, lg, RCC_X30);
        RCC_amem(S, 0, lg, t >= 32, t, &m);
        return;
    }
    switch (i->op) {
    case RCC_FCONST: {
        uint64_t b = (uint64_t)i->imm;
        int e;
        if (dst < 32) { RCC_amovi(S, dst, i->imm, lg == 3); return; }
        if (i->ty == RCC_V128 && !i->a && i->imm == RCC_repeat(i->imm, 1)) { /* movi v.16b */
            RCC_a(S, 0x4f00e400u | (uint32_t)(b >> 5 & 7) << 16 | (uint32_t)(b & 31) << 5 | (uint32_t)(dst & 31));
            return;
        }
        if (i->ty < RCC_LD) {
            if (!b) { RCC_a3(S, lg == 3 ? 0x9e670000 : 0x1e270000, 0, dst, 31, 0); return; }
            /* fmov with an 8-bit constant: sign, 3 exponent bits, 4 of mantissa */
            if (lg == 2) b = (b & 0x80000000u) << 32 | ((b >> 30 & 1) ? (uint64_t)0x400 : 0x380) << 52 | (b & 0x3fffffff) << 29;
            if (lg == 2 && !((i->imm >> 30 & 1) ? (i->imm >> 27 & 7) == 0 : (i->imm >> 27 & 7) == 7)) b = 1;
            e = (int)(b >> 52 & 0x7ff) - 1023;
            if (!(b << 16) && e >= -3 && e <= 4) {
                uint32_t k = (uint32_t)(b >> 63) << 7 | (uint32_t)((e + 7) & 7) << 4 | (uint32_t)(b >> 48 & 15);
                k = (k & 0x8f) | ((uint32_t)(e <= 0) << 6) | (((uint32_t)(e - 1) & 3) << 4);
                RCC_a(S, (lg == 3 ? 0x1e601000u : 0x1e201000u) | k << 13 | (uint32_t)(dst & 31));
                return;
            }
        }
        m.sym = RCC_fcsym(S, i);
        m.base = RCC_X30;
        m.idx = -1;
        m.shifted = 0;
        m.disp = 0;
        RCC_aadrp(S, RCC_X30, RCC_R_PAGE21, m.sym, 0);
        RCC_amem(S, 1, lg, 1, dst, &m);
        return;
    }
    case RCC_ICONST: RCC_amovi(S, dst, i->imm, i->ty == RCC_I64); return;
    case RCC_SLOT: {
        int64_t d = RCC_a64slot(S, i) + i->imm;
        if (S->framesize && (d < -4095 || d > 4095)) RCC_aaddi(S, 1, dst, RCC_SP, d + S->framesize, dst);
        else RCC_aaddi(S, 1, dst, RCC_FP, d, dst);
        return;
    }
    case RCC_OUTARG: RCC_aaddi(S, 1, dst, RCC_SP, i->imm, dst); return;
    default: RCC_asymaddr(S, dst, i->a, i->imm);
    }
}

/* The memory operand of a LOAD, STORE or LEA; may overwrite x16 and x17. */
static RCC_AMem RCC_aaddr(RCC_State *S, const RCC_Ins *i, int lg) {
    RCC_Ins *a = RCC_I(i->a);
    RCC_AMem m;
    int64_t d = i->imm;
    int b, x;
    if (!i->b) {
        if (a->op == RCC_SLOT) return RCC_abase(S, RCC_FP, RCC_a64slot(S, a) + a->imm + d, lg, RCC_X16);
        if (a->op == RCC_OUTARG) return RCC_abase(S, RCC_SP, a->imm + d, lg, RCC_X16);
        if (a->op == RCC_ADDR && !RCC_viagot(S, a->a) && lg >= 0 && a->imm + d == (int32_t)(a->imm + d)) {
            int al = S->lsym[a->a].decl ? RCC_alignof(S, S->lsym[a->a].decl->ty) : 1;
            if (!((a->imm + d) & ((1 << lg) - 1)) && al >= 1 << lg) { /* the scaled offset must be exact */
                RCC_aadrp(S, RCC_X16, RCC_R_PAGE21, a->a, a->imm + d);
                m.base = RCC_X16;
                m.idx = -1;
                m.shifted = 0;
                m.sym = a->a;
                m.disp = a->imm + d;
                return m;
            }
        }
        return RCC_abase(S, RCC_src(S, i->a, RCC_X16), d, lg < 0 ? 0 : lg, RCC_X16);
    }
    b = RCC_src(S, i->a, RCC_X16);
    if (d) { RCC_aaddi(S, 1, RCC_X16, b, d, RCC_X17); b = RCC_X16; }
    x = RCC_src(S, i->b, RCC_X17);
    m.base = b;
    m.idx = x;
    m.shifted = i->sc != 0;
    m.sym = 0;
    m.disp = 0;
    if (i->sc && i->sc != lg) {
        RCC_a3(S, 0x8b000000u | (uint32_t)i->sc << 10, 0, RCC_X16, b, x);
        m = RCC_abase(S, RCC_X16, 0, 0, RCC_X16);
    }
    return m;
}

/* Compares, and returns the condition code. */
static int RCC_a64cmp(RCC_State *S, const RCC_Ins *i) {
    static const uint8_t cc[] = {0, 1, 11, 10, 13, 12, 3, 2, 9, 8, 0, 1, 4, 9, 12, 10};
    RCC_Ins *b = RCC_I(i->b);
    int w = i->mt == RCC_I64, a;
    if (i->op >= RCC_FEQ) {
        a = RCC_src(S, i->a, 63);
        RCC_a3(S, i->mt == RCC_F64 ? 0x1e602000 : 0x1e202000, 0, 0, a, RCC_src(S, i->b, 62));
        return cc[i->op - RCC_EQ];
    }
    a = RCC_src(S, i->a, RCC_X16);
    if (b->op == RCC_ICONST && b->imm > -4096 && b->imm < 4096)
        RCC_a(S, (b->imm < 0 ? 0x3100001fu : 0x7100001fu) | (uint32_t)w << 31 | (uint32_t)(b->imm < 0 ? -b->imm : b->imm) << 10 | (uint32_t)a << 5);
    else RCC_a3(S, 0x6b000000, w, 31, a, RCC_src(S, i->b, RCC_X17));
    return cc[i->op - RCC_EQ];
}

static void RCC_a64b(RCC_State *S, int b, int next) {
    if (b == next) return;
    RCC_fixup(S, RCC_here(S), b, 0);
    RCC_a(S, 0x14000000);
}

static void RCC_a64br(RCC_State *S, RCC_Ins *i, int t, int e, int next) {
    RCC_Ins *c = RCC_I(i->a);
    uint32_t op, inv; /* a conditional branch, and the bit that inverts it */
    if (c->fl & RCC_FOLDED) {
        RCC_Ins *b = RCC_I(c->b);
        if ((c->op == RCC_EQ || c->op == RCC_NE) && b->op == RCC_ICONST && !b->imm) {
            op = 0x34000000u | (uint32_t)(c->op == RCC_NE) << 24 | (uint32_t)(c->mt == RCC_I64) << 31 | (uint32_t)RCC_src(S, c->a, RCC_X16);
            inv = 1u << 24;
        } else {
            op = 0x54000000u | (uint32_t)RCC_a64cmp(S, c);
            inv = 1;
        }
    } else {
        op = 0x35000000u | (uint32_t)(c->ty == RCC_I64) << 31 | (uint32_t)RCC_src(S, i->a, RCC_X16);
        inv = 1u << 24;
    }
    if (t == next) { t = e; e = next; op ^= inv; }
    RCC_fixup(S, RCC_here(S), t, RCC_FIX_BR19);
    RCC_a(S, op);
    RCC_a64b(S, e, next);
}

static uint64_t RCC_a64clobbers(RCC_State *S, RCC_Ins *i) {
    if (i->op == RCC_CALL) return ~S->A->callee;
    if (i->op == RCC_ATOM) return 3 << 14;
    return i->op == RCC_TLSADDR && S->os == RCC_MACOS ? 1 : 0; /* the access function returns in x0 */
}

static void RCC_a64saves(RCC_State *S, int load) {
    int r;
    for (r = 0; r < 64; r++)
        if (S->usedcallee >> r & 1) {
            RCC_AMem m = RCC_abase(S, RCC_FP, S->calleeoff[r], 3, RCC_X16);
            RCC_amem(S, load, 3, r >= 32, r, &m);
        }
}

static void RCC_a64prologue(RCC_State *S) {
    int r;
    RCC_a(S, 0xa9bf7bfd); /* stp x29, x30, [sp, -16]! */
    RCC_a(S, 0x910003fd); /* mov x29, sp */
    S->framesize = 0;
    for (r = 0; r < 64; r++) if (S->usedcallee >> r & 1) S->calleeoff[r] = RCC_framealloc(S, 8, 8);
    if (S->f->variadic && S->os == RCC_LINUX) S->regsave = RCC_framealloc(S, 192, 16);
    S->prologue_at = RCC_here(S);
    if (S->opt) { /* everything has its place already */
        int size = RCC_ALIGN(S->frame + (int)S->f->outsize, 16);
        if (size) RCC_aaddi(S, 1, RCC_SP, RCC_SP, -size, RCC_X16);
        if (!S->f->hasalloca) S->framesize = size;
    } else {
        RCC_a(S, 0xd503201f);
        RCC_a(S, 0xd503201f);
    }
    RCC_a64saves(S, 0);
    if (S->regsave)
        for (r = 0; r < 16; r++) {
            RCC_AMem m = RCC_abase(S, RCC_FP, S->regsave + (r < 8 ? r * 8 : 64 + (r - 8) * 16), r < 8 ? 3 : 4, RCC_X16);
            RCC_amem(S, 0, r < 8 ? 3 : 4, r >= 8, r & 7, &m);
        }
}

static void RCC_a64finish(RCC_State *S) {
    char *text = S->sec[RCC_TEXT].d.p, *p;
    int size = RCC_ALIGN(S->frame + (int)S->f->outsize, 16), i;
    if (size >> 24) RCC_error(S, S->f->decl->loc, "stack frame too large");
    if (!S->opt) {
        if (size & 4095) RCC_wr(text + S->prologue_at, 0xd10003ffu | (uint32_t)(size & 4095) << 10, 4);
        if (size >> 12) RCC_wr(text + S->prologue_at + 4, 0xd14003ffu | (uint32_t)(size >> 12) << 10, 4);
    }
    for (i = 0; i < S->nfix; i += 3) {
        int at = S->fix[i], kind = S->fix[i + 2], d = S->f->blk[S->fix[i + 1]].label - (kind > 0 ? kind : at);
        uint32_t w;
        p = text + at;
        w = (uint32_t)RCC_rd(p, 4);
        if (kind > 0) w = (uint32_t)d;
        else if (!kind) w |= (uint32_t)(d >> 2) & 0x3ffffff;
        else {
            if (d >= 1 << 20 || d < -(1 << 20)) RCC_error(S, S->f->decl->loc, "function too large");
            w |= ((uint32_t)(d >> 2) & 0x7ffff) << 5; /* an ADR has the same field, plus two low bits */
        }
        RCC_wr(p, w, 4);
    }
}

static void RCC_a64call(RCC_State *S, int v) {
    RCC_Func *f = S->f;
    RCC_Ins *i = RCC_I(v), *c = RCC_I(i->a);
    RCC_Mv mv[100];
    int n = 0, k, direct = c->op == RCC_ADDR && !c->imm;
    RCC_Arg *g = &f->arg[i->b];
    for (k = 0; k < i->c; k++) RCC_addmv(S, mv, &n, g[k].reg, g[k].v);
    if (!direct) RCC_addmv(S, mv, &n, 15, i->a);
    RCC_pmove(S, mv, n);
    RCC_room(S, 512);
    if (direct) {
        RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_CALL26, c->a, 0);
        RCC_a(S, 0x94000000);
    } else RCC_a(S, 0xd63f01e0); /* blr x15 */
    if (i->imm) {
        int base = f->slot[i->imm - 1].off;
        for (g += i->c; g->reg != -1; g++) {
            int lg = RCC_alg(g->ty);
            RCC_AMem m = RCC_abase(S, RCC_FP, base + g->off, lg, RCC_X30);
            RCC_amem(S, 0, lg, g->reg >= 32, g->reg, &m);
        }
    } else if (i->ty && S->loc[v] != RCC_NOLOC) RCC_a64mov(S, i->ty, S->loc[v], RCC_isfp(i->ty) ? 32 : 0);
}

static void RCC_a64block(RCC_State *S, RCC_Ins *i) {
    int64_t n = i->imm, o = 0;
    int copy = i->op == RCC_MCOPY, d, s = 0, lg;
    RCC_AMem m;
    if (!n) return;
    d = RCC_src(S, i->a, RCC_X16);
    if (copy) s = RCC_src(S, i->b, RCC_X17);
    else if (n >= 16) RCC_a(S, 0x6f00e41f); /* movi v31.2d, 0 */
    if (n > 128) {
        RCC_a64mov(S, RCC_I64, RCC_X16, d);
        if (copy) RCC_a64mov(S, RCC_I64, RCC_X17, s);
        RCC_amovi(S, RCC_X30, n >> 4, 1);
        if (copy) RCC_a(S, 0x3cc1063f);       /* loop: ldr q31, [x17], 16 */
        RCC_a(S, 0x3c81061f);                 /* str q31, [x16], 16 */
        RCC_a(S, 0xf10007de);                 /* subs x30, x30, 1 */
        RCC_a(S, copy ? 0x54ffffa1 : 0x54ffffc1); /* b.ne loop */
        if (!(n &= 15)) return;
        d = RCC_X16;
        s = RCC_X17;
        o = n - 16;
        n = 0;
    }
    for (;;) {
        for (lg = 4; !(n == 0 || n - o >= 1 << lg); lg--) {}
        if (n >= 16 && o + 16 > n) { o = n - 16; lg = 4; } /* the last piece may overlap */
        if (copy) { m = RCC_abase(S, s, o, lg, RCC_X30); RCC_amem(S, 1, lg, 1, 31, &m); }
        m = RCC_abase(S, d, o, lg, RCC_X30);
        if (copy || lg == 4) RCC_amem(S, 0, lg, 1, 31, &m);
        else RCC_amem(S, 0, lg, 0, 31, &m); /* the zero register */
        o += 1 << lg;
        if (o >= n) return;
    }
}

/* A register other than x14 and x15 that holds v: maybe s. */
static int RCC_a64to(RCC_State *S, int v, int s) {
    int r = RCC_src(S, v, s);
    if (r >> 1 != 7) return r;
    RCC_a64mov(S, RCC_I(v)->ty, s, r);
    return s;
}

/* The opcode for a vector operation, or 0. */
static int RCC_a64vop(int k, int mt) {
    static const struct { uint8_t lanes; uint32_t op; } ops[] = { /* lanes: a bit for each of I8, I16, I32, I64 */
        {15, 0x4e208400}, {15, 0x6e208400}, {7, 0x4e209c00}, {0, 0}, {8, 0x4e201c00}, {8, 0x4ea01c00}, {8, 0x6e201c00}, {8, 0x4e601c00}, /* ADD to ANDN */
        {15, 0x6e208c00}, {15, 0x4e203400}, {0, 0}, {8, 0x2ea0c000}, {15, 0x4f005400}, {15, 0x6f000400}, {15, 0x4f000400}, {0, 0}, {0, 0}, /* EQ to BSHR */
        {15, 0x4e000c00}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {4, 0x4e21d800}, {0, 0}, {0, 0}}; /* SPLAT to MASK */
    static const uint32_t fp[] = {0x4e20d400, 0x4ea0d400, 0x6e20dc00, 0x6e20fc00, 0, 0, 0, 0, 0x4e20e400, 0x6ea0e400, 0x6e20e400, 0, 0, 0, 0, 0, 0,
                                  0x4e000400, 0x5e000400, 0x6e000400, 0, 0, 0, 0x4ea1b800, 0x6ea1f800, 0};
    if (RCC_isfp(mt)) return (int)(mt == RCC_F64 && k != RCC_V_INS && k != RCC_V_LANE && k != RCC_V_SPLAT && fp[k] ? k == RCC_V_CVT ? 0 : fp[k] | 1u << 22 : fp[k]);
    return ops[k].lanes >> mt / 2 & 1 ? (int)ops[k].op : 0;
}

static void RCC_a64vec(RCC_State *S, int v, int d) {
    RCC_Ins *i = RCC_I(v), *b = RCC_I(i->b);
    int k = i->sc, mt = i->mt, lg = RCC_alg(mt), x, y, n = (int)i->imm;
    uint32_t op = (uint32_t)RCC_a64vop(k, mt), size = (uint32_t)lg << 22;
    if (k == RCC_V_SPLAT) {
        x = RCC_src(S, i->a, RCC_isfp(mt) ? 63 : RCC_X16);
        RCC_a3(S, op, 0, d, x, 1 << lg);
        RCC_done(S, v, d);
        return;
    }
    x = RCC_src(S, i->a, 63);
    if (k == RCC_V_LANE) RCC_a3(S, op, 0, d, x, (2 * n + 1) << lg);
    else if (k == RCC_V_CVT || k == RCC_V_SQRT) RCC_a3(S, op, 0, d, x, 0);
    else if (k == RCC_V_INS) {
        y = RCC_src(S, i->b, 62);
        if (y == d) { RCC_a64mov(S, RCC_V128, 62, y); y = 62; }
        RCC_a64mov(S, RCC_V128, d, x);
        RCC_a3(S, op, 0, d, y, (2 * n + 1) << lg);
    } else if (k >= RCC_V_SHL && k <= RCC_V_SAR) {
        int bits = 8 << lg;
        if (b->op == RCC_ICONST) {
            n = (int)b->imm & (bits - 1);
            if (n) RCC_a3(S, op | (uint32_t)(k == RCC_V_SHL ? bits + n : 2 * bits - n) << 16, 0, d, x, 0);
            else RCC_a64mov(S, RCC_V128, d, x);
        } else { /* the only shift by a register goes to the left, or to the right by a negative number */
            y = RCC_src(S, i->b, RCC_X16);
            if (k != RCC_V_SHL) { RCC_a3(S, 0x4b000000, 0, RCC_X16, 31, y); y = RCC_X16; }
            RCC_a3(S, 0x4e000c00, 0, 62, y, 1 << lg);
            RCC_a3(S, (k == RCC_V_SAR ? 0x4e204400 : 0x6e204400) | size, 0, d, x, 62);
        }
    } else {
        y = RCC_src(S, i->b, 62);
        if (k == RCC_V_MULU) { /* of what is left of the lanes when narrowed */
            RCC_a3(S, 0x0ea12800, 0, 63, x, 0);
            RCC_a3(S, 0x0ea12800, 0, 62, y, 0);
            x = 63;
            y = 62;
        }
        if (k == RCC_V_ANDN) { n = x; x = y; y = n; } /* bic */
        if (!RCC_isfp(mt) && !(k >= RCC_V_AND && k <= RCC_V_ANDN) && k != RCC_V_MULU) op |= size;
        RCC_a3(S, op, 0, d, x, y);
    }
    RCC_done(S, v, d);
}

static void RCC_a64ins(RCC_State *S, int v, int next) {
    static const uint32_t alu[] = {0x0b000000, 0x4b000000, 0x1b007c00, 0x0a000000, 0x2a000000, 0x4a000000, 0x1ac02000, 0x1ac02400, 0x1ac02800,
                                   0x1ac00c00, 0x1ac00800};
    static const uint32_t fpu[] = {0x1e202800, 0x1e203800, 0x1e200800, 0x1e201800};
    RCC_Func *f = S->f;
    RCC_Ins *i = RCC_I(v), *b = RCC_I(i->b);
    int op = i->op, w = i->ty == RCC_I64, d, r, t, cc;
    uint32_t dbl = i->ty == RCC_F64 ? 1u << 22 : 0;
    RCC_Blk *k = &f->blk[S->cur];
    RCC_AMem m;
    if (op >= RCC_COPY && op < RCC_LOAD) d = S->loc[v] >= 0 ? S->loc[v] : RCC_isfp(i->ty) ? 63 : RCC_X16;
    else d = 0;
    switch (op) {
    case RCC_COPY:
        if (RCC_isleaf(RCC_I(i->a)->op)) RCC_a64leaf(S, S->loc[v], i->a);
        else RCC_a64mov(S, i->ty, S->loc[v], S->loc[i->a]);
        return;
    case RCC_ADD: case RCC_SUB:
        if (b->op == RCC_ICONST && b->imm > -(1 << 24) && b->imm < 1 << 24) {
            r = RCC_src(S, i->a, RCC_X16);
            RCC_aaddi(S, w, d, r, op == RCC_SUB ? -b->imm : b->imm, RCC_X17);
            if (d != r || b->imm) RCC_done(S, v, d);
            else RCC_done(S, v, r);
            return;
        }
        goto reg3;
    case RCC_AND: case RCC_OR: case RCC_XOR:
        if (b->op == RCC_ICONST && (t = RCC_alogimm((uint64_t)b->imm, w)) >= 0) {
            r = RCC_src(S, i->a, RCC_X16);
            RCC_a(S, (op == RCC_AND ? 0x12000000u : op == RCC_OR ? 0x32000000u : 0x52000000u) | (uint32_t)w << 31 | (uint32_t)t << 10 | (uint32_t)r << 5 | (uint32_t)d);
            RCC_done(S, v, d);
            return;
        }
        goto reg3;
    case RCC_SHL: case RCC_SHR: case RCC_SAR:
        if (b->op == RCC_ICONST) {
            int bits = w ? 63 : 31, n = (int)b->imm & bits;
            r = RCC_src(S, i->a, RCC_X16);
            t = op == RCC_SHL ? ((bits + 1 - n) & bits) << 6 | (bits - n) : n << 6 | bits;
            RCC_a(S, (op == RCC_SAR ? 0x13000000u : 0x53000000u) | (w ? 0x80400000u : 0) | (uint32_t)t << 10 | (uint32_t)r << 5 | (uint32_t)d);
            RCC_done(S, v, d);
            return;
        }
        /* fall through */
    case RCC_MUL: case RCC_DIVS: case RCC_DIVU:
    reg3:
        r = RCC_src(S, i->a, RCC_X16);
        RCC_a3(S, alu[op - RCC_ADD], w, d, r, RCC_src(S, i->b, RCC_X17));
        RCC_done(S, v, d);
        return;
    case RCC_REMS: case RCC_REMU:
        r = RCC_src(S, i->a, RCC_X16);
        t = RCC_src(S, i->b, RCC_X17);
        RCC_a3(S, op == RCC_REMS ? 0x1ac00c00 : 0x1ac00800, w, RCC_X30, r, t);
        RCC_a3(S, 0x1b008000u | (uint32_t)r << 10, w, d, RCC_X30, t); /* msub */
        RCC_done(S, v, d);
        return;
    case RCC_NEG: RCC_a3(S, 0x4b000000, w, d, 31, RCC_src(S, i->a, RCC_X16)); RCC_done(S, v, d); return;
    case RCC_NOT: RCC_a3(S, 0x2a200000, w, d, 31, RCC_src(S, i->a, RCC_X16)); RCC_done(S, v, d); return;
    case RCC_FADD: case RCC_FSUB: case RCC_FMUL: case RCC_FDIV:
        r = RCC_src(S, i->a, 63);
        RCC_a3(S, fpu[op - RCC_FADD] | dbl, 0, d, r, RCC_src(S, i->b, 62));
        RCC_done(S, v, d);
        return;
    case RCC_FNEG: RCC_a3(S, 0x1e214000 | dbl, 0, d, RCC_src(S, i->a, 63), 0); RCC_done(S, v, d); return;
    case RCC_FSQRT: RCC_a3(S, 0x1e21c000 | dbl, 0, d, RCC_src(S, i->a, 63), 0); RCC_done(S, v, d); return;
    case RCC_SX8: case RCC_ZX8: case RCC_SX16: case RCC_ZX16: case RCC_SX32: {
        static const uint32_t ext[] = {0x13001c00, 0x53001c00, 0x13003c00, 0x53003c00, 0x13007c00};
        r = RCC_src(S, i->a, RCC_X16);
        RCC_a3(S, ext[op - RCC_SX8] | (w && op != RCC_ZX8 && op != RCC_ZX16 ? 0x80400000u : 0), 0, d, r, 0);
        RCC_done(S, v, d);
        return;
    }
    case RCC_ZX32: case RCC_TRUNC:
        r = RCC_src(S, i->a, RCC_X16);
        if (op == RCC_ZX32 || d != r) RCC_a3(S, 0x2a000000, 0, d, 31, r);
        RCC_done(S, v, d);
        return;
    case RCC_I2F: case RCC_U2F:
        r = RCC_src(S, i->a, RCC_X16);
        RCC_a3(S, (op == RCC_I2F ? 0x1e220000 : 0x1e230000) | dbl, RCC_I(i->a)->ty == RCC_I64, d, r, 0);
        RCC_done(S, v, d);
        return;
    case RCC_F2I: case RCC_F2U:
        r = RCC_src(S, i->a, 63);
        RCC_a3(S, (op == RCC_F2I ? 0x1e380000 : 0x1e390000) | (RCC_I(i->a)->ty == RCC_F64 ? 1u << 22 : 0), w, d, r, 0);
        RCC_done(S, v, d);
        return;
    case RCC_F2F: RCC_a3(S, i->ty == RCC_F32 ? 0x1e624000 : 0x1e22c000, 0, d, RCC_src(S, i->a, 63), 0); RCC_done(S, v, d); return;
    case RCC_BITCAST:
        t = RCC_I(i->a)->ty;
        r = RCC_src(S, i->a, RCC_isfp(t) ? 63 : RCC_X16);
        RCC_a64mov(S, t, d, r);
        RCC_done(S, v, d);
        return;
    case RCC_VEC: if (RCC_EXT_VECTORS) RCC_a64vec(S, v, d); return;
    case RCC_LEA:
        m = RCC_aaddr(S, i, -1);
        if (m.idx >= 0) RCC_a3(S, 0x8b000000u, 0, d, m.base, m.idx);
        else if (m.disp || m.base != d) RCC_aaddi(S, 1, d, m.base, m.disp, RCC_X17);
        RCC_done(S, v, d);
        return;
    case RCC_SELECT: {
        RCC_Ins *c = RCC_I(i->a);
        int fp = RCC_isfp(i->ty), x, y;
        cc = 1;
        if (c->fl & RCC_FOLDED) cc = RCC_a64cmp(S, c);
        else RCC_a3(S, 0x6a000000, c->ty == RCC_I64, 31, RCC_src(S, i->a, RCC_X16), RCC_src(S, i->a, RCC_X16));
        x = RCC_src(S, i->b, fp ? 63 : RCC_X16);
        y = RCC_src(S, i->c, fp ? 62 : RCC_X17);
        RCC_a3(S, (fp ? 0x1e200c00u | dbl : 0x1a800000u) | (uint32_t)cc << 12, fp ? 0 : w, d, x, y);
        RCC_done(S, v, d);
        return;
    }
    case RCC_CLZ: case RCC_CTZ:
        t = RCC_I(i->a)->ty == RCC_I64;
        r = RCC_src(S, i->a, RCC_X16);
        if (op == RCC_CTZ) { RCC_a3(S, 0x5ac00000, t, RCC_X16, r, 0); r = RCC_X16; }
        RCC_a3(S, 0x5ac01000, t, d, r, 0);
        RCC_done(S, v, d);
        return;
    case RCC_BSWAP: RCC_a3(S, w ? 0xdac00c00 : 0x5ac00800, 0, d, RCC_src(S, i->a, RCC_X16), 0); RCC_done(S, v, d); return;
    case RCC_TLSADDR: {
        int sym = RCC_I(i->a)->a;
        if (S->os == RCC_MACOS) { /* call the function in the variable's descriptor */
            RCC_aadrp(S, 0, RCC_R_TLVPAGE21, sym, 0);
            RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_TLVLO12, sym, 0);
            RCC_a(S, 0xf9400000); /* ldr x0, [x0] */
            RCC_a(S, 0xf9400010); /* ldr x16, [x0] */
            RCC_a(S, 0xd63f0200); /* blr x16 */
            r = 0;
        } else {
            r = RCC_X16;
            RCC_a(S, 0xd53bd050); /* mrs x16, tpidr_el0 */
            if (S->pic || S->lsym[sym].sec == RCC_SEC_UNDEF) {
                RCC_aadrp(S, RCC_X17, RCC_R_GOTTPPAGE21, sym, 0);
                RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_GOTTPLO12, sym, 0);
                RCC_a3(S, 0xf9400000, 0, RCC_X17, RCC_X17, 0);
                RCC_a3(S, 0x8b000000, 0, RCC_X16, RCC_X16, RCC_X17);
            } else {
                RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_TPHI12, sym, 0);
                RCC_a3(S, 0x91400000, 0, RCC_X16, RCC_X16, 0);
                RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_TPLO12, sym, 0);
                RCC_a3(S, 0x91000000, 0, RCC_X16, RCC_X16, 0);
            }
        }
        if (RCC_I(i->a)->imm) { RCC_aaddi(S, 1, RCC_X16, r, RCC_I(i->a)->imm, RCC_X17); r = RCC_X16; }
        RCC_a64mov(S, RCC_I64, S->loc[v], r);
        return;
    }
    case RCC_LABELADDR:
        RCC_fixup(S, RCC_here(S), (int)i->imm, RCC_FIX_ADR);
        RCC_a(S, 0x10000000u | (uint32_t)d);
        RCC_done(S, v, d);
        return;
    case RCC_VAREGS:
        RCC_aaddi(S, 1, d, RCC_FP, i->imm == 0 ? 16 + f->vaoff_stk : i->imm == 1 ? S->regsave : 0, RCC_X17);
        RCC_done(S, v, d);
        return;
    case RCC_LOAD:
        m = RCC_aaddr(S, i, RCC_alg(i->mt));
        d = S->loc[v] >= 0 && S->loc[v] != RCC_NOLOC ? S->loc[v] : RCC_isfp(i->ty) ? 63 : RCC_X16;
        RCC_amem(S, i->mt == RCC_I32 && w ? 2 : i->mt == RCC_I8 || i->mt == RCC_I16 ? 3 : 1, RCC_alg(i->mt), RCC_isfp(i->ty), d, &m);
        if (S->loc[v] != RCC_NOLOC) RCC_done(S, v, d);
        return;
    case RCC_STORE: {
        RCC_Ins *c = RCC_I(i->c);
        t = RCC_alg(i->mt);
        m = RCC_aaddr(S, i, t);
        if ((c->op == RCC_ICONST || (c->op == RCC_FCONST && i->mt < RCC_LD)) && !c->imm) { RCC_amem(S, 0, t, 0, 31, &m); return; }
        r = RCC_isfp(c->ty) && !(c->op == RCC_FCONST && i->mt == RCC_F32) ? 63 : RCC_X30;
        r = RCC_src(S, i->c, r);
        RCC_amem(S, 0, t, r >= 32, r, &m);
        return;
    }
    case RCC_PARAM:
        if (S->loc[v] != RCC_NOLOC && !S->opt) RCC_a64mov(S, i->ty, S->loc[v], (int)i->imm);
        return;
    case RCC_MCOPY: case RCC_MZERO: RCC_a64block(S, i); return;
    case RCC_CALL: RCC_a64call(S, v); return;
    case RCC_ALLOCA:
        RCC_aaddi(S, 1, RCC_X16, RCC_src(S, i->a, RCC_X16), 15, RCC_X17);
        RCC_a(S, 0x927cee10); /* and x16, x16, -16 */
        RCC_a(S, 0xcb3063ff); /* sub sp, sp, x16 */
        d = S->loc[v] >= 0 ? S->loc[v] : RCC_X16;
        RCC_aaddi(S, 1, d, RCC_SP, RCC_ALIGN(f->outsize, (int64_t)16), RCC_X17);
        RCC_done(S, v, d);
        return;
    case RCC_GETSP:
        d = S->loc[v] >= 0 ? S->loc[v] : RCC_X16;
        RCC_aaddi(S, 1, d, RCC_SP, 0, d);
        RCC_done(S, v, d);
        return;
    case RCC_SETSP: RCC_aaddi(S, 1, RCC_SP, RCC_src(S, i->a, RCC_X16), 0, RCC_X17); return;
    case RCC_TRAP: RCC_a(S, 0xd4200020); return;
    case RCC_ATOM: {
        int b, k = 2, lg = RCC_alg(i->mt);
        uint32_t sz = (uint32_t)lg << 30, p = (uint32_t)RCC_a64to(S, i->a, RCC_X16) << 5;
        if (i->imm == RCC_AT_LOAD) {
            d = S->loc[v] >= 0 && S->loc[v] != RCC_NOLOC ? S->loc[v] : RCC_X16;
            RCC_a(S, 0x08dffc00 | sz | p | (uint32_t)d);
            if (S->loc[v] != RCC_NOLOC) RCC_done(S, v, d);
            return;
        }
        b = RCC_a64to(S, i->b, RCC_X30);
        if (i->imm == RCC_AT_STORE) { RCC_a(S, 0x089ffc00 | sz | p | (uint32_t)b); return; }
        r = i->imm == RCC_AT_CAS ? RCC_a64to(S, i->c, RCC_X17) : 0;
        RCC_a(S, 0x085ffc00 | sz | p | 15); /* ldaxr */
        if (i->imm == RCC_AT_CAS) {
            RCC_a(S, (lg == 3 ? 0xeb0001ff : lg == 2 ? 0x6b0001ff : lg ? 0x6b2021ff : 0x6b2001ff) | (uint32_t)r << 16);
            RCC_a(S, 0x54000061); /* b.ne past the end */
            k = 4;
        } else if (i->imm == RCC_AT_ADD) {
            RCC_a(S, (lg == 3 ? 0x8b0001f1 : 0x0b0001f1) | (uint32_t)b << 16); /* add x17, x15, b */
            b = RCC_X17;
            k = 3;
        }
        RCC_a(S, 0x080efc00 | sz | p | (uint32_t)b); /* stlxr w14 */
        RCC_a(S, 0x3500000e | ((0u - (uint32_t)k) & 0x7ffff) << 5); /* cbnz w14 */
        if (S->loc[v] != RCC_NOLOC) RCC_done(S, v, 15);
        return;
    }
    case RCC_FENCE: if (!i->imm) RCC_a(S, 0xd5033bbf); return;
    case RCC_RET: {
        RCC_Mv mv[4];
        int n = 0;
        if (i->fl & RCC_NORET) return;
        for (t = 0; t < i->c; t++) RCC_addmv(S, mv, &n, f->arg[i->b + t].reg, f->arg[i->b + t].v);
        RCC_pmove(S, mv, n);
        RCC_a64saves(S, 1);
        RCC_a(S, 0x910003bf); /* mov sp, x29 */
        RCC_a(S, 0xa8c17bfd); /* ldp x29, x30, [sp], 16 */
        RCC_a(S, i->fl & RCC_TAIL ? 0xd61f0120 : 0xd65f03c0); /* br x9, or ret */
        return;
    }
    case RCC_IGOTO: RCC_a3(S, 0xd61f0000, 0, 0, RCC_src(S, i->a, RCC_X16), 0); return;
    case RCC_JMP: case RCC_INVOKE: RCC_a64b(S, k->succ[0], next); return;
    case RCC_BR: RCC_a64br(S, i, k->succ[0], k->succ[1], next); return;
    case RCC_SWITCH:
        r = RCC_src(S, i->a, RCC_X16);
        RCC_a(S, 0x10000091);                    /* adr x17, table */
        RCC_a3(S, 0xb8a05a30, 0, RCC_X16, RCC_X17, r); /* ldrsw x16, [x17, w<r>, uxtw 2] */
        RCC_a(S, 0x8b100231);                    /* add x17, x17, x16 */
        RCC_a(S, 0xd61f0220);
        t = RCC_here(S);
        for (r = 0; r < k->ntab; r++) {
            RCC_room(S, 512);
            RCC_fixup(S, RCC_here(S), f->pool[k->tab + r], t);
            RCC_a(S, 0);
        }
        return;
    }
    if (RCC_iscmp(op)) {
        cc = RCC_a64cmp(S, i);
        RCC_a(S, 0x1a9f07e0u | (uint32_t)(cc ^ 1) << 12 | (uint32_t)d); /* cset */
        RCC_done(S, v, d);
    }
}

static int RCC_a64fold(RCC_State *S, RCC_Ins *i, int k) { (void)S; (void)i; (void)k; return 0; }
static int RCC_a64okaddr(int idx, int sc, int64_t disp, int size) {
    return idx ? !disp && (!sc || 1 << sc == size) : disp >= -256 && disp < 4096 * size;
}

static const uint8_t RCC_a64iord[] = {9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7, 8, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 255};
static const uint8_t RCC_a64ford[] = {48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 255};
static const RCC_Arch RCC_a64 = {RCC_a64iord, RCC_a64ford, 0x0000ff001ff80000, 0x1ff80000, RCC_a64clobbers, RCC_a64fold, RCC_a64okaddr, RCC_a64mov, RCC_a64leaf, RCC_a64ins,
                                 RCC_a64prologue, RCC_a64finish, RCC_a64vop, {RCC_X16, RCC_X17}, {63, 62}};
