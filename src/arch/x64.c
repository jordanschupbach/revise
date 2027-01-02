/* x86-64: instruction selection and encoding, for the System V and Windows
   calling conventions. rax, rcx and two xmm registers are scratch. */

enum { RCC_RAX, RCC_RCX, RCC_RDX, RCC_RBX, RCC_RSP, RCC_RBP, RCC_RSI, RCC_RDI, RCC_RIP = 100 };

typedef struct { int base, idx, sc, sym; int64_t disp; int rel; } RCC_Mem;

#define RCC_X0 (S->A->fscratch[0])
#define RCC_X1 (S->A->fscratch[1])

/* Opcodes: the low byte, 0x0f00 for the escape byte, and a mandatory prefix
   in bits 16-23. reg and rm are register numbers. */
static void RCC_xop(RCC_State *S, int op, int w, int reg, int x, int b, int byte) {
    int rex = (w ? 8 : 0) | (reg & 8 ? 4 : 0) | (x & 8 ? 2 : 0) | (b & 8 ? 1 : 0);
    if (op >> 16) RCC_BYTE(op >> 16);
    if (rex || byte) RCC_BYTE(0x40 | rex);
    if (op & 0xff00) RCC_BYTE(0x0f);
    RCC_BYTE(op);
}

/* Register to register. byte: an operand is an 8-bit register that may need a
   REX prefix to mean sil or dil. */
static void RCC_xrr(RCC_State *S, int op, int w, int reg, int rm, int byte) {
    reg &= 31;
    rm &= 31;
    RCC_xop(S, op, w, reg, 0, rm, byte);
    RCC_BYTE(0xc0 | (reg & 7) << 3 | (rm & 7));
}

/* Register and memory; imm: size of the immediate that will follow. */
static void RCC_xrm(RCC_State *S, int op, int w, int reg, const RCC_Mem *m, int imm, int byte) {
    int d = (int)m->disp, mod, b = m->base;
    reg &= 31;
    if (b == RCC_RIP) {
        RCC_xop(S, op, w, reg, 0, 0, byte);
        RCC_BYTE((reg & 7) << 3 | 5);
        RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), m->rel, m->sym, m->disp - 4 - imm);
        RCC_code32(S, 0);
        return;
    }
    RCC_xop(S, op, w, reg, m->idx >= 0 ? m->idx : 0, b, byte);
    mod = !d && (b & 7) != 5 ? 0 : d == (int8_t)d ? 1 : 2;
    if (m->idx >= 0 || (b & 7) == 4) {
        RCC_BYTE(mod << 6 | (reg & 7) << 3 | 4);
        RCC_BYTE(m->sc << 6 | (m->idx >= 0 ? m->idx & 7 : 4) << 3 | (b & 7));
    } else {
        RCC_BYTE(mod << 6 | (reg & 7) << 3 | (b & 7));
    }
    if (mod == 1) RCC_BYTE(d);
    if (mod == 2) RCC_code32(S, (uint32_t)d);
}

static RCC_Mem RCC_xmem(int base, int64_t disp) {
    RCC_Mem m;
    m.base = base;
    m.idx = -1;
    m.sc = m.sym = 0;
    m.disp = disp;
    m.rel = RCC_R_PC32;
    return m;
}

static RCC_Mem RCC_xsym(int sym, int64_t disp) {
    RCC_Mem m = RCC_xmem(RCC_RIP, disp);
    m.sym = sym;
    return m;
}

/* Loads an immediate without changing the flags. */
static void RCC_xmovi(RCC_State *S, int r, int64_t v) {
    if (v == (int64_t)(uint32_t)v) { RCC_xop(S, 0xb8 + (r & 7), 0, 0, 0, r, 0); RCC_code32(S, (uint32_t)v); }
    else if (v == (int32_t)v) { RCC_xrr(S, 0xc7, 1, 0, r, 0); RCC_code32(S, (uint32_t)v); }
    else { RCC_xop(S, 0xb8 + (r & 7), 1, 0, 0, r, 0); RCC_wr(S->cp, (uint64_t)v, 8); S->cp += 8; }
}

static void RCC_ximm(RCC_State *S, int r, int64_t v) {
    if (v) RCC_xmovi(S, r, v);
    else RCC_xrr(S, 0x31, 0, r, r, 0);
}

static int RCC_x64slot(RCC_State *S, const RCC_Ins *l) {
    RCC_SlotI *s = &S->f->slot[l->a];
    return s->off + (s->fixed ? 16 : 0); /* above the saved rbp and return address */
}

static void RCC_x64mov(RCC_State *S, int ty, int dst, int src) {
    RCC_Mem m;
    if (dst == src) return;
    if (ty == RCC_LD) { /* always in memory */
        m = RCC_xmem(RCC_RBP, src);
        RCC_xrm(S, 0xdb, 0, 5, &m, 0, 0);
        m.disp = dst;
        RCC_xrm(S, 0xdb, 0, 7, &m, 0, 0);
        return;
    }
    if (ty == RCC_V128) {
        if (src < 0) { m = RCC_xmem(RCC_RBP, src); src = dst < 0 ? RCC_X1 : dst; RCC_xrm(S, 0x0f28, 0, src, &m, 0, 0); }
        if (dst < 0) { m = RCC_xmem(RCC_RBP, dst); RCC_xrm(S, 0x0f29, 0, src, &m, 0, 0); }
        else if (dst != src) RCC_xrr(S, 0x0f28, 0, dst, src, 0);
        return;
    }
    if (src < 0 && dst < 0) {
        m = RCC_xmem(RCC_RBP, src);
        RCC_xrm(S, 0x8b, 1, RCC_RCX, &m, 0, 0);
        m.disp = dst;
        RCC_xrm(S, 0x89, 1, RCC_RCX, &m, 0, 0);
    } else if (src < 0) {
        m = RCC_xmem(RCC_RBP, src);
        if (dst >= 32) RCC_xrm(S, ty == RCC_F32 ? 0xf30f10 : 0xf20f10, 0, dst, &m, 0, 0);
        else RCC_xrm(S, 0x8b, ty == RCC_I64, dst, &m, 0, 0);
    } else if (dst < 0) {
        m = RCC_xmem(RCC_RBP, dst);
        if (src >= 32) RCC_xrm(S, ty == RCC_F32 ? 0xf30f11 : 0xf20f11, 0, src, &m, 0, 0);
        else RCC_xrm(S, 0x89, ty == RCC_I64, src, &m, 0, 0);
    } else if (dst >= 32 && src >= 32) {
        RCC_xrr(S, 0x0f28, 0, dst, src, 0);
    } else if (dst >= 32) {
        RCC_xrr(S, 0x660f6e, ty == RCC_F64, dst, src, 0);
    } else if (src >= 32) {
        RCC_xrr(S, 0x660f7e, ty == RCC_F64, src, dst, 0);
    } else {
        RCC_xrr(S, 0x89, ty == RCC_I64, src, dst, 0);
    }
}

static void RCC_x64leaf(RCC_State *S, int dst, int v) {
    RCC_Ins *i = RCC_I(v);
    RCC_Mem m;
    if (i->op == RCC_FCONST) {
        if (i->ty == RCC_LD) {
            m = RCC_xsym(i->a, 0);
            RCC_xrm(S, 0xdb, 0, 5, &m, 0, 0);
            m = RCC_xmem(RCC_RBP, dst);
            RCC_xrm(S, 0xdb, 0, 7, &m, 0, 0);
            return;
        }
        if (i->ty == RCC_V128) {
            int r = dst < 0 ? RCC_X1 : dst;
            if (!i->a && !i->imm) RCC_xrr(S, 0x0f57, 0, r, r, 0);
            else if (!i->a && i->imm == -1) RCC_xrr(S, 0x660f76, 0, r, r, 0);
            else { m = RCC_xsym(RCC_fcsym(S, i), 0); RCC_xrm(S, 0x0f28, 0, r, &m, 0, 0); }
            RCC_x64mov(S, RCC_V128, dst, r);
            return;
        }
        if (dst < 0) {
            RCC_ximm(S, RCC_RCX, i->imm);
            RCC_x64mov(S, RCC_I64, dst, RCC_RCX);
        } else if (dst < 32) {
            RCC_ximm(S, dst, i->imm);
        } else if (!i->imm) {
            RCC_xrr(S, 0x0f57, 0, dst, dst, 0);
        } else {
            m = RCC_xsym(RCC_fcsym(S, i), 0);
            RCC_xrm(S, i->ty == RCC_F32 ? 0xf30f10 : 0xf20f10, 0, dst, &m, 0, 0);
        }
        return;
    }
    if (dst < 0 && i->op == RCC_ICONST && i->imm == (int32_t)i->imm) {
        m = RCC_xmem(RCC_RBP, dst);
        RCC_xrm(S, 0xc7, i->ty == RCC_I64, 0, &m, 4, 0);
        RCC_code32(S, (uint32_t)i->imm);
        return;
    }
    if (dst < 0) {
        RCC_x64leaf(S, RCC_RCX, v);
        RCC_x64mov(S, RCC_I64, dst, RCC_RCX);
        return;
    }
    switch (i->op) {
    case RCC_ICONST: RCC_ximm(S, dst, i->ty == RCC_I32 ? (int64_t)(uint32_t)i->imm : i->imm); return;
    case RCC_SLOT: m = RCC_xmem(RCC_RBP, RCC_x64slot(S, i) + i->imm); break;
    case RCC_OUTARG: m = RCC_xmem(RCC_RSP, i->imm); break;
    default:
        m = RCC_xsym(i->a, i->imm);
        if (RCC_viagot(S, i->a)) {
            m.disp = 0;
            m.rel = RCC_R_GOTPCX;
            RCC_xrm(S, 0x8b, 1, dst, &m, 0, 0);
            if (!i->imm) return;
            m = RCC_xmem(dst, i->imm);
        }
    }
    RCC_xrm(S, 0x8d, 1, dst, &m, 0, 0);
}

/* The memory operand of a LOAD, STORE or LEA. s1 and s2 may be overwritten. */
static RCC_Mem RCC_x64addr(RCC_State *S, const RCC_Ins *i, int s1, int s2) {
    RCC_Ins *a = RCC_I(i->a);
    RCC_Mem m;
    int64_t d = i->imm;
    if (a->op == RCC_SLOT) m = RCC_xmem(RCC_RBP, RCC_x64slot(S, a) + a->imm + d);
    else if (a->op == RCC_OUTARG) m = RCC_xmem(RCC_RSP, a->imm + d);
    else if (a->op == RCC_ADDR && !i->b && !RCC_viagot(S, a->a)) m = RCC_xsym(a->a, a->imm + d);
    else m = RCC_xmem(RCC_src(S, i->a, s1), d);
    if (m.disp != (int32_t)m.disp) {
        RCC_ximm(S, s2, m.disp);
        RCC_xrr(S, 0x01, 1, m.base, s2, 0);
        RCC_xrr(S, 0x89, 1, s2, s1, 0);
        m.base = s1;
        m.disp = 0;
    }
    if (i->b) {
        m.idx = RCC_src(S, i->b, s2);
        m.sc = i->sc;
    }
    return m;
}

/* An operand that may stay in memory: returns 1 and sets *m if it does. */
static int RCC_x64rm(RCC_State *S, int v, RCC_Mem *m, int s) {
    RCC_Ins *i = RCC_I(v);
    if (i->fl & RCC_FOLDED && i->op == RCC_LOAD) { *m = RCC_x64addr(S, i, s, s); return 1; }
    if (i->op == RCC_FCONST && (i->imm || i->a) && i->ty != RCC_LD) { *m = RCC_xsym(RCC_fcsym(S, i), 0); return 1; }
    if (!RCC_isleaf(i->op) && S->loc[v] < 0) { *m = RCC_xmem(RCC_RBP, S->loc[v]); return 1; }
    return 0;
}

static int RCC_isimm(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    return i->op == RCC_ICONST && i->imm == (int32_t)i->imm;
}

/* op with a register destination and any kind of source. */
static void RCC_x64alu(RCC_State *S, int op, int w, int rd, int v, int s) {
    RCC_Mem m;
    if (RCC_x64rm(S, v, &m, s)) RCC_xrm(S, op, w, rd, &m, 0, 0);
    else RCC_xrr(S, op, w, rd, RCC_src(S, v, s), 0);
}

/* group-1 operation n (add 0, or 1, and 4, sub 5, xor 6, cmp 7) */
static void RCC_x64alui(RCC_State *S, int n, int w, int rd, int64_t k) {
    if (n == 0 && k == 128) { n = 5; k = -128; }
    if (k == (int8_t)k) { RCC_xrr(S, 0x83, w, n, rd, 0); RCC_BYTE(k); }
    else { RCC_xrr(S, 0x81, w, n, rd, 0); RCC_code32(S, (uint32_t)k); }
}

static void RCC_fld(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    RCC_Mem m = i->op == RCC_FCONST ? RCC_xsym(i->a, 0) : RCC_xmem(RCC_RBP, S->loc[v]);
    RCC_xrm(S, 0xdb, 0, 5, &m, 0, 0);
}

static void RCC_fstp(RCC_State *S, int v) {
    RCC_Mem m = RCC_xmem(RCC_RBP, S->loc[v]);
    RCC_xrm(S, 0xdb, 0, 7, &m, 0, 0);
}

static RCC_Mem RCC_x64tmp(RCC_State *S) {
    if (!S->ldtmp) S->ldtmp = RCC_framealloc(S, 16, 16);
    return RCC_xmem(RCC_RBP, S->ldtmp);
}

/* Compares, and returns the x86 condition code. For floats, *p says how the
   parity (unordered) flag matters: 1 = must be clear, 2 = also true if set. */
static int RCC_x64cmp(RCC_State *S, const RCC_Ins *i, int *p) {
    static const uint8_t cc[] = {4, 5, 0xc, 0xd, 0xe, 0xf, 2, 3, 6, 7, 4, 5, 7, 3, 7, 3};
    int op = i->op, a = i->a, b = i->b, w = i->mt == RCC_I64;
    *p = 0;
    if (op >= RCC_FEQ) {
        if (op == RCC_FLT || op == RCC_FLE) { a = i->b; b = i->a; }
        if (op == RCC_FEQ) *p = 1;
        if (op == RCC_FNE) *p = 2;
        if (i->mt == RCC_LD) {
            RCC_fld(S, b);
            RCC_fld(S, a);
            RCC_BYTE(0xdf); RCC_BYTE(0xe9); /* fucomip */
            RCC_BYTE(0xdd); RCC_BYTE(0xd8); /* fstp st(0) */
        } else {
            a = RCC_src(S, a, RCC_X0);
            RCC_x64alu(S, i->mt == RCC_F64 ? 0x660f2e : 0x0f2e, 0, a, b, RCC_I(b)->op == RCC_LOAD ? RCC_RCX : RCC_X1);
        }
        return cc[op - RCC_EQ];
    }
    if (RCC_isimm(S, b)) {
        RCC_Mem m;
        int64_t k = RCC_I(b)->imm;
        if (RCC_x64rm(S, a, &m, RCC_RAX)) {
            if (k == (int8_t)k) { RCC_xrm(S, 0x83, w, 7, &m, 1, 0); RCC_BYTE(k); }
            else { RCC_xrm(S, 0x81, w, 7, &m, 4, 0); RCC_code32(S, (uint32_t)k); }
        } else {
            a = RCC_src(S, a, RCC_RAX);
            if (!k) RCC_xrr(S, 0x85, w, a, a, 0);
            else RCC_x64alui(S, 7, w, a, k);
        }
    } else {
        RCC_x64alu(S, 0x3b, w, RCC_src(S, a, RCC_RAX), b, RCC_RCX);
    }
    return cc[op - RCC_EQ];
}

static void RCC_x64jmp(RCC_State *S, int b, int next) {
    int d = S->opt ? S->f->blk[b].label : -1;
    if (b == next) return;
    if (d >= 0 && (d -= RCC_here(S) + 2) >= -128) { RCC_BYTE(0xeb); RCC_BYTE(d); return; } /* a short jump backwards */
    RCC_BYTE(0xe9);
    RCC_code32(S, 0);
    RCC_fixup(S, RCC_here(S) - 4, b, 0);
}

static void RCC_x64jcc(RCC_State *S, int cc, int b) {
    int d = S->opt ? S->f->blk[b].label : -1;
    if (d >= 0 && (d -= RCC_here(S) + 2) >= -128) { RCC_BYTE(0x70 | cc); RCC_BYTE(d); return; }
    RCC_BYTE(0x0f);
    RCC_BYTE(0x80 | cc);
    RCC_code32(S, 0);
    RCC_fixup(S, RCC_here(S) - 4, b, 0);
}

static void RCC_x64br(RCC_State *S, RCC_Ins *i, int t, int e, int next) {
    RCC_Ins *c = RCC_I(i->a);
    int cc = 5, p = 0;
    if (c->fl & RCC_FOLDED) {
        cc = RCC_x64cmp(S, c, &p);
    } else {
        int r = RCC_src(S, i->a, RCC_RAX);
        RCC_xrr(S, 0x85, c->ty == RCC_I64, r, r, 0);
    }
    if (p == 1) { RCC_x64jcc(S, 5, e); RCC_x64jcc(S, 10, e); RCC_x64jmp(S, t, next); return; }
    if (p == 2) RCC_x64jcc(S, 10, t);
    if (t == next && !p) { RCC_x64jcc(S, cc ^ 1, e); return; }
    RCC_x64jcc(S, cc, t);
    RCC_x64jmp(S, e, next);
}

static uint64_t RCC_x64clobbers(RCC_State *S, RCC_Ins *i) {
    switch (i->op) {
    case RCC_CALL: return ~S->A->callee;
    case RCC_DIVS: case RCC_DIVU: case RCC_REMS: case RCC_REMU: return 1 << RCC_RDX;
    case RCC_ATOM: return i->imm == RCC_AT_CAS ? 1 << RCC_RDX : 0;
    default: return 0;
    }
}

static void RCC_x64epilogue(RCC_State *S, int tail) {
    int r;
    RCC_Mem m;
    for (r = 0; r < 64; r++)
        if (S->usedcallee >> r & 1) {
            m = RCC_xmem(RCC_RBP, S->calleeoff[r]);
            if (r < 32) RCC_xrm(S, 0x8b, 1, r, &m, 0, 0);
            else RCC_xrm(S, 0x0f28, 0, r, &m, 0, 0);
        }
    if (!S->noframe) RCC_BYTE(0xc9); /* leave */
    if (tail) { RCC_BYTE(0xff); RCC_BYTE(0xe0); } /* jmp rax */
    else RCC_BYTE(0xc3);
}

/* Allocates the rest of the frame of an optimized function, and sees whether
   it needs one at all. */
static void RCC_x64frame(RCC_State *S) {
    RCC_Func *f = S->f;
    int b, v, r, bp = f->hascall || f->hasalloca || f->variadic;
    if (S->os == RCC_WINDOWS && f->hasalloca) { /* that room is there already */
        int at = 0;
        for (r = 63; r >= 0; r--) if (S->usedcallee >> r & 1) S->calleeoff[r] = -(at += r < 32 ? 8 : 16);
    } else for (r = 0; r < 64; r++) if (S->usedcallee >> r & 1) S->calleeoff[r] = RCC_framealloc(S, r < 32 ? 8 : 16, r < 32 ? 8 : 16);
    if (f->variadic && S->os == RCC_LINUX) S->regsave = RCC_framealloc(S, 176, 16);
    for (v = 1; v < f->nslot; v++) bp |= f->slot[v].used && f->slot[v].fixed;
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *i = &f->ins[v];
            if ((i->op >= RCC_I2F && i->op <= RCC_F2F && (i->ty == RCC_LD || RCC_I(i->a)->ty == RCC_LD || i->op == RCC_F2U)) ||
                ((i->op == RCC_MCOPY || i->op == RCC_MZERO) && i->imm > 128)) RCC_x64tmp(S);
            bp |= i->op == RCC_VAREGS;
        }
    S->framesize = RCC_ALIGN(S->frame + (int)f->outsize, 16);
    S->noframe = !bp && !S->framesize;
}

static void RCC_x64prologue(RCC_State *S) {
    int r, i;
    RCC_Mem m;
    S->noframe = 0;
    if (S->opt) RCC_x64frame(S);
    if (S->noframe) return;
    RCC_BYTE(0x55);
    RCC_xrr(S, 0x89, 1, RCC_RSP, RCC_RBP, 0);
    S->prologue_at = RCC_here(S);
    if (S->opt) {
        if (S->framesize) RCC_x64alui(S, 5, 1, RCC_RSP, S->framesize);
    } else {
        RCC_xrr(S, 0x81, 1, 5, RCC_RSP, 0); /* sub rsp, size */
        RCC_code32(S, 0);
    }
    if (S->os == RCC_WINDOWS && S->frame + S->f->outsize > 3000) {
        /* touch every new page in order: rax counts down from the frame size */
        static const uint8_t probe[] = {0x48, 0x8d, 0x45, 0x00,             /* lea rax, [rbp] */
                                        0x48, 0x2d, 0x00, 0x10, 0x00, 0x00, /* sub rax, 4096 */
                                        0x48, 0x85, 0x20,                   /* test [rax], rsp */
                                        0x48, 0x39, 0xe0,                   /* cmp rax, rsp */
                                        0x77, 0xf2};                        /* ja -14 */
        memcpy(S->cp, probe, sizeof probe);
        S->cp += sizeof probe;
    }
    for (r = 0; r < 64; r++)
        if (S->usedcallee >> r & 1) {
            m = RCC_xmem(RCC_RBP, S->calleeoff[r]);
            if (r < 32) RCC_xrm(S, 0x89, 1, r, &m, 0, 0);
            else RCC_xrm(S, 0x0f29, 0, r, &m, 0, 0);
        }
    if (!S->f->variadic) return;
    if (S->os == RCC_WINDOWS) { /* the caller left room for the registers */
        static const uint8_t regs[] = {RCC_RCX, RCC_RDX, 8, 9};
        for (i = 0; i < 4; i++) { m = RCC_xmem(RCC_RBP, 16 + 8 * i); RCC_xrm(S, 0x89, 1, regs[i], &m, 0, 0); }
    } else if (S->os == RCC_LINUX) {
        static const uint8_t regs[] = {RCC_RDI, RCC_RSI, RCC_RDX, RCC_RCX, 8, 9};
        if (!S->opt) S->regsave = RCC_framealloc(S, 176, 16);
        for (i = 0; i < 6; i++) { m = RCC_xmem(RCC_RBP, S->regsave + 8 * i); RCC_xrm(S, 0x89, 1, regs[i], &m, 0, 0); }
        RCC_xrr(S, 0x84, 0, RCC_RAX, RCC_RAX, 0);
        RCC_BYTE(0x74); /* je: skip the vector registers if none are used */
        r = RCC_here(S);
        RCC_BYTE(0);
        for (i = 0; i < 8; i++) { m = RCC_xmem(RCC_RBP, S->regsave + 48 + 16 * i); RCC_xrm(S, 0x0f29, 0, 32 + i, &m, 0, 0); }
        S->sec[RCC_TEXT].d.p[r] = (char)(RCC_here(S) - r - 1);
    }
}

static void RCC_x64finish(RCC_State *S) {
    int i;
    char *text = S->sec[RCC_TEXT].d.p;
    if (!S->opt) RCC_wr(text + S->prologue_at + 3, (uint64_t)RCC_ALIGN(S->frame + (int)S->f->outsize, 16), 4);
    for (i = 0; i < S->nfix; i += 3) {
        int at = S->fix[i], to = S->f->blk[S->fix[i + 1]].label;
        /* kind 0: relative to the next instruction; otherwise to a jump table */
        RCC_wr(text + at, (uint64_t)(int64_t)(to - (S->fix[i + 2] ? S->fix[i + 2] : at + 4)), 4);
    }
}

static void RCC_x64call(RCC_State *S, int v) {
    RCC_Func *f = S->f;
    RCC_Ins *i = RCC_I(v), *c = RCC_I(i->a);
    RCC_Mv mv[100];
    int n = 0, k, nf = 0, direct = c->op == RCC_ADDR && !c->imm;
    RCC_Arg *g = &f->arg[i->b];
    for (k = 0; k < i->c; k++) {
        RCC_addmv(S, mv, &n, g[k].reg, g[k].v);
        if (g[k].reg >= 32) nf++;
    }
    if (!direct) RCC_addmv(S, mv, &n, 10, i->a); /* the callee goes through r10 */
    RCC_pmove(S, mv, n);
    RCC_room(S, 512);
    i = RCC_I(v);
    if (i->fl & RCC_VARIADIC && S->os != RCC_WINDOWS) RCC_ximm(S, RCC_RAX, nf);
    if (direct) {
        RCC_BYTE(0xe8);
        RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_PLT32, c->a, -4);
        RCC_code32(S, 0);
    } else {
        RCC_xrr(S, 0xff, 0, 2, 10, 0);
    }
    if (i->imm) { /* a struct result comes back in registers */
        int base = f->slot[i->imm - 1].off;
        for (g += i->c; g->reg != -1; g++) {
            RCC_Mem m = RCC_xmem(RCC_RBP, base + g->off);
            int mt = g->ty;
            if (g->reg == -2) RCC_xrm(S, 0xdb, 0, 7, &m, 0, 0); /* fstp */
            else if (g->reg >= 32) RCC_xrm(S, mt == RCC_F32 ? 0xf30f11 : mt == RCC_F64 ? 0xf20f11 : 0x0f11, 0, g->reg, &m, 0, 0);
            else RCC_xrm(S, 0x89, 1, g->reg, &m, 0, 0);
        }
    } else if (i->ty == RCC_LD) {
        if (S->loc[v] != RCC_NOLOC) RCC_fstp(S, v);
        else { RCC_BYTE(0xdd); RCC_BYTE(0xd8); }
    } else if (i->ty && S->loc[v] != RCC_NOLOC) {
        RCC_x64mov(S, i->ty, S->loc[v], RCC_isfp(i->ty) ? 32 : RCC_RAX);
    }
}

static void RCC_x64convert(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v), *a = RCC_I(i->a);
    int w = a->ty == RCC_I64, d, r, t;
    RCC_Mem m;
    switch (i->op) {
    case RCC_I2F: case RCC_U2F:
        if (i->ty == RCC_LD) {
            m = RCC_x64tmp(S);
            r = RCC_src(S, i->a, RCC_RAX);
            RCC_xrm(S, 0x89, w, r, &m, 0, 0);
            if (w) RCC_xrm(S, 0xdf, 0, 5, &m, 0, 0);
            else RCC_xrm(S, 0xdb, 0, 0, &m, 0, 0);
            if (i->op == RCC_U2F) { /* add 2^64 if it looked negative */
                RCC_xrr(S, 0x85, 1, r, r, 0);
                RCC_BYTE(0x79); RCC_BYTE(0);
                t = RCC_here(S);
                RCC_xrm(S, 0xc7, 0, 0, &m, 4, 0);
                RCC_code32(S, 0x5f800000);
                RCC_xrm(S, 0xd8, 0, 0, &m, 0, 0);
                S->cp[t - RCC_here(S) - 1] = (char)(RCC_here(S) - t);
            }
            RCC_fstp(S, v);
            return;
        }
        d = RCC_dst(S, v, RCC_X0);
        t = i->ty == RCC_F32 ? 0xf30f2a : 0xf20f2a;
        r = RCC_src(S, i->a, RCC_RAX);
        RCC_xrr(S, 0x0f57, 0, d, d, 0);
        if (i->op == RCC_I2F) {
            RCC_xop(S, t, w, d & 31, 0, r, 0);
            RCC_BYTE(0xc0 | (d & 7) << 3 | (r & 7));
        } else {
            int j1, j2;
            RCC_xrr(S, 0x85, 1, r, r, 0);
            RCC_BYTE(0x78); RCC_BYTE(0); /* js */
            j1 = RCC_here(S);
            RCC_xrr(S, t, 1, d, r, 0);
            RCC_BYTE(0xeb); RCC_BYTE(0);
            j2 = RCC_here(S);
            S->sec[RCC_TEXT].d.p[j1 - 1] = (char)(j2 - j1);
            RCC_xrr(S, 0x89, 1, r, RCC_RCX, 0); /* halve, rounding to odd */
            if (r != RCC_RAX) RCC_xrr(S, 0x89, 1, r, RCC_RAX, 0);
            RCC_xrr(S, 0xd1, 1, 5, RCC_RCX, 0);
            RCC_x64alui(S, 4, 0, RCC_RAX, 1);
            RCC_xrr(S, 0x09, 1, RCC_RAX, RCC_RCX, 0);
            RCC_xrr(S, t, 1, d, RCC_RCX, 0);
            RCC_xrr(S, i->ty == RCC_F32 ? 0xf30f58 : 0xf20f58, 0, d, d, 0);
            S->sec[RCC_TEXT].d.p[j2 - 1] = (char)(RCC_here(S) - j2);
        }
        RCC_done(S, v, d);
        return;
    case RCC_F2I: case RCC_F2U:
        w = i->ty == RCC_I64;
        d = RCC_dst(S, v, RCC_RAX);
        if (a->ty == RCC_LD) {
            m = RCC_x64tmp(S);
            if (i->op == RCC_F2U) { /* subtract 2^63 first if it is that large */
                RCC_fld(S, i->a);
                RCC_xrm(S, 0xc7, 0, 0, &m, 4, 0);
                RCC_code32(S, 0x5f000000);
                RCC_xrm(S, 0xd9, 0, 0, &m, 0, 0);                    /* fld 2^63 */
                RCC_xrr(S, 0x31, 0, RCC_RAX, RCC_RAX, 0);
                RCC_BYTE(0xdb); RCC_BYTE(0xf1);                      /* fcomi st0, st1 */
                RCC_BYTE(0x77); RCC_BYTE(7);                         /* ja: smaller, skip */
                RCC_BYTE(0xdc); RCC_BYTE(0xe9);                      /* fsub st1, st0 */
                RCC_BYTE(0xb8); RCC_code32(S, 1);                    /* mov eax, 1 */
                RCC_BYTE(0xdd); RCC_BYTE(0xd8);
                RCC_xrr(S, 0xc1, 1, 4, RCC_RAX, 0); RCC_BYTE(63);
            } else {
                RCC_fld(S, i->a);
            }
            RCC_xrm(S, 0xd9, 0, 7, &m, 0, 0); /* fnstcw */
            RCC_xrm(S, 0x0fb7, 0, RCC_RCX, &m, 0, 0);
            RCC_x64alui(S, 1, 0, RCC_RCX, 0xc00); /* truncate */
            m.disp += 2;
            RCC_BYTE(0x66);
            RCC_xrm(S, 0x89, 0, RCC_RCX, &m, 0, 0);
            RCC_xrm(S, 0xd9, 0, 5, &m, 0, 0); /* fldcw */
            m.disp += 6;
            RCC_xrm(S, 0xdf, 0, 7, &m, 0, 0); /* fistp m64 */
            m.disp -= 8;
            RCC_xrm(S, 0xd9, 0, 5, &m, 0, 0);
            m.disp += 8;
            if (i->op == RCC_F2U) { RCC_xrm(S, 0x33, 1, RCC_RAX, &m, 0, 0); d = RCC_RAX; }
            else RCC_xrm(S, 0x8b, w, d, &m, 0, 0);
            if (S->loc[v] != d) RCC_x64mov(S, i->ty, S->loc[v], d);
            return;
        }
        t = a->ty == RCC_F32 ? 0xf30f2c : 0xf20f2c;
        r = RCC_src(S, i->a, RCC_X0);
        if (i->op == RCC_F2U) { /* try signed; if that overflows, use x - 2^63 */
            RCC_xrr(S, t, 1, RCC_RCX, r, 0);
            RCC_xrr(S, 0x89, 1, RCC_RCX, RCC_RAX, 0);
            RCC_xrr(S, 0xc1, 1, 7, RCC_RCX, 0); RCC_BYTE(63); /* mask: was it out of range? */
            RCC_xrr(S, 0x0f28, 0, RCC_X1, r, 0);
            {
                RCC_Ins c;
                memset(&c, 0, sizeof c);
                c.op = RCC_FCONST;
                c.ty = a->ty;
                c.imm = a->ty == RCC_F32 ? 0x5f000000 : 0x43e0000000000000;
                m = RCC_xsym(RCC_fcsym(S, &c), 0);
                RCC_xrm(S, a->ty == RCC_F32 ? 0xf30f5c : 0xf20f5c, 0, RCC_X1, &m, 0, 0);
            }
            /* result = signed | (signed(x - 2^63) & mask) */
            m = RCC_x64tmp(S);
            RCC_xrm(S, 0x89, 1, RCC_RAX, &m, 0, 0);
            RCC_xrr(S, t, 1, RCC_RAX, RCC_X1, 0);
            RCC_xrr(S, 0x21, 1, RCC_RCX, RCC_RAX, 0);
            RCC_xrm(S, 0x0b, 1, RCC_RAX, &m, 0, 0);
            RCC_done(S, v, RCC_RAX);
            return;
        }
        RCC_xrr(S, t, w, d, r, 0);
        RCC_done(S, v, d);
        return;
    default: /* F2F */
        if (a->ty == RCC_LD) {
            m = RCC_x64tmp(S);
            RCC_fld(S, i->a);
            RCC_xrm(S, i->ty == RCC_F32 ? 0xd9 : 0xdd, 0, 3, &m, 0, 0);
            d = RCC_dst(S, v, RCC_X0);
            RCC_xrm(S, i->ty == RCC_F32 ? 0xf30f10 : 0xf20f10, 0, d, &m, 0, 0);
            RCC_done(S, v, d);
        } else if (i->ty == RCC_LD) {
            m = RCC_x64tmp(S);
            r = RCC_src(S, i->a, RCC_X0);
            RCC_xrm(S, a->ty == RCC_F32 ? 0xf30f11 : 0xf20f11, 0, r, &m, 0, 0);
            RCC_xrm(S, a->ty == RCC_F32 ? 0xd9 : 0xdd, 0, 0, &m, 0, 0);
            RCC_fstp(S, v);
        } else {
            d = RCC_dst(S, v, RCC_X0);
            r = RCC_src(S, i->a, RCC_X1);
            if (r != d) RCC_xrr(S, 0x0f57, 0, d, d, 0); /* break the false dependency */
            RCC_xrr(S, a->ty == RCC_F32 ? 0xf30f5a : 0xf20f5a, 0, d, r, 0);
            RCC_done(S, v, d);
        }
    }
}

static void RCC_x64block(RCC_State *S, RCC_Ins *i) {
    RCC_Mv mv[2];
    RCC_Mem d, s;
    int n = 0, copy = i->op == RCC_MCOPY;
    int64_t o = 0, size = i->imm;
    if (!size) return;
    if (size > (copy ? 128 : 256)) {
        RCC_Mem t = RCC_x64tmp(S); /* rsi and rdi are not scratch: keep them */
        RCC_xrm(S, 0x89, 1, RCC_RDI, &t, 0, 0);
        t.disp += 8;
        RCC_xrm(S, 0x89, 1, RCC_RSI, &t, 0, 0);
        RCC_addmv(S, mv, &n, RCC_RDI, i->a);
        if (copy) RCC_addmv(S, mv, &n, RCC_RSI, i->b);
        RCC_pmove(S, mv, n);
        if (!copy) RCC_ximm(S, RCC_RAX, 0);
        RCC_ximm(S, RCC_RCX, size);
        RCC_BYTE(0xf3);
        RCC_BYTE(copy ? 0xa4 : 0xaa); /* rep movsb, rep stosb */
        RCC_xrm(S, 0x8b, 1, RCC_RSI, &t, 0, 0);
        t.disp -= 8;
        RCC_xrm(S, 0x8b, 1, RCC_RDI, &t, 0, 0);
        return;
    }
    d = RCC_xmem(RCC_src(S, i->a, RCC_RAX), 0);
    s = d;
    if (copy) s = RCC_xmem(RCC_src(S, i->b, RCC_RCX), 0);
    else RCC_xrr(S, 0x0f57, 0, RCC_X0, RCC_X0, 0);
    if (size < 16) { /* only for zeroing: copies this small are loads and stores */
        int k;
        for (k = 8; k; k /= 2)
            for (; size - o >= k; o += k) {
                d.disp = o;
                if (k == 2) RCC_BYTE(0x66);
                RCC_xrm(S, k == 1 ? 0xc6 : 0xc7, k == 8, 0, &d, k > 4 ? 4 : k, 0);
                RCC_wr(S->cp, 0, 4);
                S->cp += k > 4 ? 4 : k;
            }
        return;
    }
    for (;; o += 16) {
        if (o + 16 > size) o = size - 16; /* the last piece may overlap */
        s.disp = d.disp = o;
        if (copy) RCC_xrm(S, 0x0f10, 0, RCC_X0, &s, 0, 0);
        RCC_xrm(S, 0x0f11, 0, RCC_X0, &d, 0, 0);
        if (o + 16 >= size) break;
    }
}

/* Puts the value v in register r. */
static int RCC_x64to(RCC_State *S, int v, int r) {
    int s = RCC_src(S, v, r);
    if (s != r) RCC_x64mov(S, RCC_I(v)->ty, r, s);
    return r;
}

/* The last byte of the opcode for a vector operation, or 0. */
static int RCC_x64vop(int k, int mt) {
    static const uint8_t ops[][6] = { /* lanes of I8, I16, I32, I64, F32, F64 */
        {0xfc, 0xfd, 0xfe, 0xd4, 0x58, 0x58}, {0xf8, 0xf9, 0xfa, 0xfb, 0x5c, 0x5c}, {0, 0xd5, 0, 0, 0x59, 0x59}, {0, 0, 0, 0, 0x5e, 0x5e}, /* ADD to DIV */
        {0, 0, 0, 0xdb}, {0, 0, 0, 0xeb}, {0, 0, 0, 0xef}, {0, 0, 0, 0xdf}, /* AND to ANDN */
        {0x74, 0x75, 0x76, 0, 0xc2, 0xc2}, {0x64, 0x65, 0x66, 0, 0xc2, 0xc2}, {0, 0, 0, 0, 0xc2, 0xc2}, {0, 0, 0, 0xf4}, /* EQ, GT, GE, MULU */
        {0, 0xf1, 0xf2, 0xf3}, {0, 0xd1, 0xd2, 0xd3}, {0, 0xe1, 0xe2}, {0, 0, 0, 0x73}, {0, 0, 0, 0x73}, /* SHL to BSHR */
        {0x6e, 0x6e, 0x6e, 0x6e, 0x6e, 0x6e}, {0, 0, 0, 0, 0x70, 0x70}, {0, 0, 0, 0, 0, 0x6c}, {0, 0, 0x70}, {0, 0, 0xc6}, /* SPLAT to SHUF2 */
        {0, 0x63}, {0, 0, 0x5b, 0, 0x5b}, {0, 0, 0, 0, 0x51, 0x51}, {0xd7, 0, 0, 0, 0x50, 0x50}}; /* PACK to MASK */
    return ops[k][mt >= RCC_F32 ? mt - 4 : mt / 2];
}

/* op with an xmm destination, any source, and a byte that follows unless it is negative */
static void RCC_x64vop1(RCC_State *S, int op, int d, int v, int s, int byte) {
    RCC_Mem m;
    if (RCC_x64rm(S, v, &m, s)) RCC_xrm(S, op, 0, d, &m, byte >= 0, 0); /* values in memory are aligned */
    else RCC_xrr(S, op, 0, d, RCC_src(S, v, s), 0);
    if (byte >= 0) RCC_BYTE(byte);
}

static void RCC_x64vec(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    int k = i->sc, mt = i->mt, op = 0x0f00 | RCC_x64vop(k, mt), x = i->a, y = i->b, d = RCC_dst(S, v, RCC_X0), n = (int)i->imm, r;
    if (mt != RCC_F32 && !(k == RCC_V_SHUF2 || (k == RCC_V_CVT && mt == RCC_I32))) op |= 0x660000;
    switch (k) {
    case RCC_V_SPLAT:
        if (RCC_isfp(RCC_I(x)->ty)) RCC_x64to(S, x, d);
        else RCC_xrr(S, op, mt == RCC_I64, d, RCC_src(S, x, RCC_RAX), 0);
        if (mt == RCC_I64 || mt == RCC_F64) { RCC_xrr(S, 0x660f6c, 0, d, d, 0); break; }
        if (mt == RCC_I8) RCC_xrr(S, 0x660f60, 0, d, d, 0);
        if (mt <= RCC_I16) { RCC_xrr(S, 0xf20f70, 0, d, d, 0); RCC_BYTE(0); }
        RCC_xrr(S, 0x660f70, 0, d, d, 0);
        RCC_BYTE(0);
        break;
    case RCC_V_LANE:
        r = RCC_src(S, x, RCC_X0);
        if (!n) { RCC_x64mov(S, RCC_V128, d, r); break; }
        RCC_xrr(S, 0x660f70, 0, d, r, 0);
        RCC_BYTE(mt == RCC_F64 ? 0xee : n);
        break;
    case RCC_V_INS:
        if (!n && RCC_isveck(RCC_I(x), 0)) { RCC_xrr(S, 0xf30f7e, 0, d, RCC_src(S, y, RCC_X1), 0); break; } /* clears the rest */
        if (!RCC_isleaf(RCC_I(y)->op) && S->loc[y] == d) d = RCC_X0;
        RCC_x64to(S, x, d);
        RCC_xrr(S, n ? 0x660f6c : 0xf20f10, 0, d, RCC_src(S, y, RCC_X1), 0);
        break;
    case RCC_V_SHUF: case RCC_V_CVT: case RCC_V_SQRT:
        if (k == RCC_V_CVT && mt == RCC_F32) op = 0xf30f5b; /* truncates */
        RCC_x64vop1(S, op, d, x, RCC_X0, k == RCC_V_SHUF ? n : -1);
        break;
    case RCC_V_BSHL: case RCC_V_BSHR:
        RCC_x64to(S, x, d);
        RCC_xrr(S, op, 0, k == RCC_V_BSHL ? 7 : 3, d, 0);
        RCC_BYTE(n);
        break;
    case RCC_V_SHL: case RCC_V_SHR: case RCC_V_SAR:
        RCC_x64to(S, x, d);
        if (RCC_I(y)->op == RCC_ICONST) {
            RCC_xrr(S, mt == RCC_I16 ? 0x660f71 : mt == RCC_I32 ? 0x660f72 : 0x660f73, 0, k == RCC_V_SHL ? 6 : k == RCC_V_SHR ? 2 : 4, d, 0);
            RCC_BYTE(RCC_I(y)->imm & 63);
        } else {
            RCC_xrr(S, 0x660f6e, 0, RCC_X1, RCC_src(S, y, RCC_RAX), 0);
            RCC_xrr(S, op, 0, d, RCC_X1, 0);
        }
        break;
    case RCC_V_MASK:
        d = RCC_dst(S, v, RCC_RAX);
        RCC_xrr(S, op, 0, d, RCC_src(S, x, RCC_X0), 0);
        break;
    default:
        if (RCC_isfp(mt) && (k == RCC_V_GT || k == RCC_V_GE)) { r = x; x = y; y = r; } /* there is only "less" */
        if (!RCC_isleaf(RCC_I(y)->op) && S->loc[y] == d && y != x) {
            if (k == RCC_V_ADD || k == RCC_V_MUL || (k >= RCC_V_AND && k <= RCC_V_XOR) || k == RCC_V_EQ || k == RCC_V_MULU) { r = x; x = y; y = r; }
            else d = RCC_X0;
        }
        RCC_x64to(S, x, d);
        /* comparisons: 0 equal, 1 less, 2 less or equal */
        RCC_x64vop1(S, op, d, y, RCC_X1, k == RCC_V_SHUF2 ? n : RCC_isfp(mt) && k >= RCC_V_EQ ? k - RCC_V_EQ : -1);
    }
    RCC_done(S, v, d);
}

static void RCC_x64ins(RCC_State *S, int v, int next) {
    static const uint8_t grp[] = {0, 5, 0, 4, 1, 6}; /* ADD SUB MUL AND OR XOR */
    RCC_Func *f = S->f;
    RCC_Ins *i = RCC_I(v), *b = RCC_I(i->b);
    int op = i->op, w = i->ty == RCC_I64, d, r, t, p;
    RCC_Blk *k = &f->blk[S->cur];
    RCC_Mem m;
    switch (op) {
    case RCC_COPY:
        if (RCC_isleaf(RCC_I(i->a)->op)) { RCC_x64leaf(S, S->loc[v], i->a); return; }
        RCC_x64mov(S, i->ty, S->loc[v], S->loc[i->a]);
        return;
    case RCC_ADD: case RCC_SUB: case RCC_AND: case RCC_OR: case RCC_XOR: case RCC_MUL:
        d = RCC_dst(S, v, RCC_RAX);
        r = RCC_isleaf(RCC_I(i->a)->op) || RCC_I(i->a)->fl & RCC_FOLDED ? -1 : S->loc[i->a];
        if (op == RCC_MUL) {
            if (RCC_isimm(S, i->b)) {
                int64_t c = b->imm;
                if ((c == 3 || c == 5 || c == 9) && !(RCC_I(i->a)->fl & RCC_FOLDED)) {
                    m = RCC_xmem(RCC_src(S, i->a, RCC_RAX), 0);
                    m.idx = m.base;
                    m.sc = c == 3 ? 1 : c == 5 ? 2 : 3;
                    RCC_xrm(S, 0x8d, w, d, &m, 0, 0);
                } else {
                    if (RCC_x64rm(S, i->a, &m, RCC_RCX)) RCC_xrm(S, c == (int8_t)c ? 0x6b : 0x69, w, d, &m, c == (int8_t)c ? 1 : 4, 0);
                    else RCC_xrr(S, c == (int8_t)c ? 0x6b : 0x69, w, d, RCC_src(S, i->a, RCC_RCX), 0);
                    if (c == (int8_t)c) RCC_BYTE(c);
                    else RCC_code32(S, (uint32_t)c);
                }
                RCC_done(S, v, d);
                return;
            }
        } else if (op == RCC_ADD && r >= 0 && r != d) { /* three operands: use lea */
            if (RCC_isimm(S, i->b)) {
                m = RCC_xmem(r, b->imm);
                RCC_xrm(S, 0x8d, w, d, &m, 0, 0);
                RCC_done(S, v, d);
                return;
            }
            if (!RCC_isleaf(b->op) && !(b->fl & RCC_FOLDED) && S->loc[i->b] >= 0 && S->loc[i->b] != d) {
                m = RCC_xmem(r, 0);
                m.idx = S->loc[i->b];
                RCC_xrm(S, 0x8d, w, d, &m, 0, 0);
                RCC_done(S, v, d);
                return;
            }
        }
        if (RCC_isimm(S, i->b)) {
            RCC_Ins *a = RCC_I(i->a);
            if (RCC_isleaf(a->op)) RCC_x64leaf(S, d, i->a);
            else RCC_x64mov(S, i->ty, d, S->loc[i->a]);
            if (op == RCC_AND && b->imm == 0xff) RCC_xrr(S, 0x0fb6, 0, d, d, 1);
            else RCC_x64alui(S, grp[op - RCC_ADD], w, d, b->imm);
            RCC_done(S, v, d);
            return;
        }
        {
            int x = i->a, y = i->b;
            t = RCC_isleaf(b->op) || b->fl & RCC_FOLDED ? -1 : S->loc[y];
            if (t == d && r != d) { /* the result register holds the second operand */
                if (op == RCC_SUB) { RCC_xrr(S, 0xf7, w, 3, d, 0); op = RCC_ADD; } /* -b + a */
                x = i->b;
                y = i->a;
            }
            /* a folded load must not lose its base register to the result */
            if (RCC_I(y)->fl & RCC_FOLDED && (S->loc[RCC_I(y)->a] == d || S->loc[RCC_I(y)->b] == d)) d = RCC_RAX;
            if (RCC_isleaf(RCC_I(x)->op)) RCC_x64leaf(S, d, x);
            else RCC_x64mov(S, i->ty, d, S->loc[x]);
            RCC_x64alu(S, op == RCC_MUL ? 0x0faf : grp[op - RCC_ADD] << 3 | 3, w, d, y, RCC_RCX);
        }
        RCC_done(S, v, d);
        return;
    case RCC_SHL: case RCC_SHR: case RCC_SAR:
        t = op == RCC_SHL ? 4 : op == RCC_SHR ? 5 : 7;
        d = RCC_dst(S, v, RCC_RAX);
        if (b->op == RCC_ICONST) {
            r = (int)b->imm & (w ? 63 : 31);
            if (op == RCC_SHL && r <= 3 && !RCC_isleaf(RCC_I(i->a)->op) && S->loc[i->a] >= 0 && S->loc[i->a] != d) {
                if (r == 1) { m = RCC_xmem(S->loc[i->a], 0); m.idx = m.base; RCC_xrm(S, 0x8d, w, d, &m, 0, 0); RCC_done(S, v, d); return; }
            }
            RCC_x64mov(S, i->ty, d, RCC_src(S, i->a, d));
            if (r == 1) RCC_xrr(S, 0xd1, w, t, d, 0);
            else { RCC_xrr(S, 0xc1, w, t, d, 0); RCC_BYTE(r); }
        } else {
            if (S->loc[i->b] != RCC_RCX) RCC_x64mov(S, RCC_I32, RCC_RCX, S->loc[i->b]);
            RCC_x64mov(S, i->ty, d, RCC_src(S, i->a, d));
            RCC_xrr(S, 0xd3, w, t, d, 0);
        }
        RCC_done(S, v, d);
        return;
    case RCC_DIVS: case RCC_DIVU: case RCC_REMS: case RCC_REMU: {
        int sgn = op == RCC_DIVS || op == RCC_REMS, mem = 0;
        if (RCC_isleaf(b->op) || S->loc[i->b] == RCC_RDX) { r = RCC_RCX; if (RCC_isleaf(b->op)) RCC_x64leaf(S, r, i->b); else RCC_x64mov(S, i->ty, r, RCC_RDX); }
        else { r = S->loc[i->b]; mem = r < 0; m = RCC_xmem(RCC_RBP, r); }
        RCC_x64mov(S, i->ty, RCC_RAX, RCC_src(S, i->a, RCC_RAX));
        if (sgn) { if (w) RCC_BYTE(0x48); RCC_BYTE(0x99); } /* cdq, cqo */
        else RCC_xrr(S, 0x31, 0, RCC_RDX, RCC_RDX, 0);
        if (mem) RCC_xrm(S, 0xf7, w, sgn ? 7 : 6, &m, 0, 0);
        else RCC_xrr(S, 0xf7, w, sgn ? 7 : 6, r, 0);
        r = op == RCC_DIVS || op == RCC_DIVU ? RCC_RAX : RCC_RDX;
        RCC_x64mov(S, i->ty, S->loc[v], r);
        return;
    }
    case RCC_NEG: case RCC_NOT:
        d = RCC_dst(S, v, RCC_RAX);
        RCC_x64mov(S, i->ty, d, RCC_src(S, i->a, d));
        RCC_xrr(S, 0xf7, w, op == RCC_NEG ? 3 : 2, d, 0);
        RCC_done(S, v, d);
        return;
    case RCC_FADD: case RCC_FSUB: case RCC_FMUL: case RCC_FDIV: {
        static const uint8_t x87[] = {0xc1, 0xe9, 0xc9, 0xf9}, sse[] = {0x58, 0x5c, 0x59, 0x5e};
        if (i->ty == RCC_LD) {
            RCC_fld(S, i->a);
            RCC_fld(S, i->b);
            RCC_BYTE(0xde);
            RCC_BYTE(x87[op - RCC_FADD]);
            RCC_fstp(S, v);
            return;
        }
        t = (i->ty == RCC_F32 ? 0xf30f00 : 0xf20f00) | sse[op - RCC_FADD];
        d = RCC_dst(S, v, RCC_X0);
        p = i->a;
        r = i->b;
        if (!RCC_isleaf(b->op) && !(b->fl & RCC_FOLDED) && S->loc[r] == d && (RCC_isleaf(RCC_I(p)->op) || S->loc[p] != d)) {
            if (op == RCC_FADD || op == RCC_FMUL) { p = i->b; r = i->a; }
            else { RCC_x64mov(S, i->ty, RCC_X1, d); RCC_x64mov(S, i->ty, d, RCC_src(S, p, d)); RCC_xrr(S, t, 0, d, RCC_X1, 0); RCC_done(S, v, d); return; }
        }
        RCC_x64mov(S, i->ty, d, RCC_src(S, p, d));
        RCC_x64alu(S, t, 0, d, r, RCC_I(r)->op == RCC_LOAD && RCC_I(r)->fl & RCC_FOLDED ? RCC_RCX : RCC_X1);
        RCC_done(S, v, d);
        return;
    }
    case RCC_FNEG:
        if (i->ty == RCC_LD) { RCC_fld(S, i->a); RCC_BYTE(0xd9); RCC_BYTE(0xe0); RCC_fstp(S, v); return; }
        d = RCC_dst(S, v, RCC_X0);
        r = RCC_src(S, i->a, d);
        RCC_xrr(S, 0x660f76, 0, RCC_X1, RCC_X1, 0); /* all ones, shifted into the sign bit */
        RCC_xrr(S, i->ty == RCC_F32 ? 0x660f72 : 0x660f73, 0, 6, RCC_X1, 0);
        RCC_BYTE(i->ty == RCC_F32 ? 31 : 63);
        RCC_x64mov(S, i->ty, d, r);
        RCC_xrr(S, 0x0f57, 0, d, RCC_X1, 0);
        RCC_done(S, v, d);
        return;
    case RCC_FSQRT:
        d = RCC_dst(S, v, RCC_X0);
        RCC_xrr(S, i->ty == RCC_F32 ? 0xf30f51 : 0xf20f51, 0, d, RCC_src(S, i->a, d), 0);
        RCC_done(S, v, d);
        return;
    case RCC_SX8: case RCC_ZX8: case RCC_SX16: case RCC_ZX16: case RCC_SX32: case RCC_ZX32: case RCC_TRUNC: {
        static const int ops[] = {0x0fbe, 0x0fb6, 0x0fbf, 0x0fb7, 0x63, 0x8b, 0};
        d = RCC_dst(S, v, RCC_RAX);
        if (op == RCC_TRUNC) { r = RCC_src(S, i->a, d); RCC_x64mov(S, RCC_I32, S->loc[v], r); return; }
        r = RCC_src(S, i->a, d);
        RCC_xrr(S, ops[op - RCC_SX8], op == RCC_SX32, d, r, op <= RCC_ZX8);
        RCC_done(S, v, d);
        return;
    }
    case RCC_I2F: case RCC_U2F: case RCC_F2I: case RCC_F2U: case RCC_F2F: RCC_x64convert(S, v); return;
    case RCC_VEC: if (RCC_EXT_VECTORS) RCC_x64vec(S, v); return;
    case RCC_BITCAST:
        t = RCC_I(i->a)->ty;
        r = RCC_src(S, i->a, RCC_isfp(t) ? RCC_X0 : RCC_RAX);
        d = RCC_dst(S, v, RCC_isfp(i->ty) ? RCC_X0 : RCC_RAX);
        RCC_x64mov(S, t == RCC_F64 || t == RCC_I64 ? RCC_F64 : RCC_F32, d, r);
        RCC_done(S, v, d);
        return;
    case RCC_LEA:
        d = RCC_dst(S, v, RCC_RAX);
        m = RCC_x64addr(S, i, RCC_RAX, RCC_RCX);
        if (m.idx >= 0 && !m.sc && !m.disp && (m.base == d || m.idx == d)) RCC_xrr(S, 0x01, w, m.base == d ? m.idx : m.base, d, 0);
        else RCC_xrm(S, 0x8d, w, d, &m, 0, 0);
        RCC_done(S, v, d);
        return;
    case RCC_SELECT: {
        RCC_Ins *c = RCC_I(i->a);
        int cc = 5;
        p = 0;
        if (c->fl & RCC_FOLDED) cc = RCC_x64cmp(S, c, &p);
        else { r = RCC_src(S, i->a, RCC_RAX); RCC_xrr(S, 0x85, c->ty == RCC_I64, r, r, 0); }
        /* flags must survive the moves below, so constants avoid xor */
        d = S->loc[v] >= 0 && (RCC_isleaf(b->op) || S->loc[i->b] != S->loc[v]) ? S->loc[v] : RCC_RAX;
        r = i->c;
        if (RCC_isleaf(RCC_I(r)->op)) {
            if (RCC_I(r)->op == RCC_ICONST) RCC_xmovi(S, d, RCC_I(r)->imm);
            else RCC_x64leaf(S, d, r);
        } else {
            RCC_x64mov(S, i->ty, d, S->loc[r]);
        }
        r = RCC_RCX;
        if (!RCC_isleaf(b->op)) r = RCC_src(S, i->b, RCC_RCX);
        else if (b->op == RCC_ICONST) RCC_xmovi(S, r, b->imm);
        else RCC_x64leaf(S, r, i->b);
        RCC_xrr(S, 0x0f40 | cc, w, d, r, 0);
        RCC_done(S, v, d);
        return;
    }
    case RCC_CLZ: case RCC_CTZ:
        t = RCC_I(i->a)->ty == RCC_I64;
        d = RCC_dst(S, v, RCC_RAX);
        RCC_xrr(S, op == RCC_CLZ ? 0x0fbd : 0x0fbc, t, d, RCC_src(S, i->a, RCC_RCX), 0);
        if (op == RCC_CLZ) RCC_x64alui(S, 6, 0, d, t ? 63 : 31);
        RCC_done(S, v, d);
        return;
    case RCC_BSWAP:
        d = RCC_dst(S, v, RCC_RAX);
        RCC_x64mov(S, i->ty, d, RCC_src(S, i->a, d));
        RCC_xop(S, 0x0fc8 + (d & 7), w, 0, 0, d, 0);
        RCC_done(S, v, d);
        return;
    case RCC_TLSADDR: {
        int sym = RCC_I(i->a)->a;
        static const uint8_t fs0[] = {0x64, 0x48, 0x8b, 0x04, 0x25, 0, 0, 0, 0}; /* mov rax, fs:0 */
        static const uint8_t gs58[] = {0x65, 0x48, 0x8b, 0x04, 0x25, 0x58, 0, 0, 0, 0x48, 0x8b, 0x04, 0xc8, 0x48, 0x05}; /* mov rax, gs:88; mov rax, [rax+rcx*8]; add rax, imm32 */
        if (S->os == RCC_WINDOWS) {
            m = RCC_xsym(RCC_libsym(S, "_tls_index"), 0);
            RCC_xrm(S, 0x8b, 0, RCC_RCX, &m, 0, 0);
            memcpy(S->cp, gs58, sizeof gs58);
            S->cp += sizeof gs58;
            RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_SECREL, sym, 0);
            RCC_code32(S, 0);
            if (RCC_I(i->a)->imm) RCC_x64alui(S, 0, 1, RCC_RAX, RCC_I(i->a)->imm);
            RCC_done(S, v, RCC_RAX);
            return;
        }
        memcpy(S->cp, fs0, sizeof fs0);
        S->cp += sizeof fs0;
        m = RCC_xsym(sym, 0);
        m.rel = RCC_R_GOTTPOFF;
        if (S->pic || S->lsym[sym].sec == RCC_SEC_UNDEF) {
            RCC_xrm(S, 0x03, 1, RCC_RAX, &m, 0, 0);
        } else {
            RCC_xrr(S, 0x81, 1, 0, RCC_RAX, 0);
            RCC_addrel(S, RCC_TEXT, (uint64_t)RCC_here(S), RCC_R_TPOFF32, sym, 0);
            RCC_code32(S, 0);
        }
        if (RCC_I(i->a)->imm) RCC_x64alui(S, 0, 1, RCC_RAX, RCC_I(i->a)->imm);
        RCC_done(S, v, RCC_RAX);
        return;
    }
    case RCC_LABELADDR:
        d = RCC_dst(S, v, RCC_RAX);
        RCC_xop(S, 0x8d, 1, d, 0, 0, 0);
        RCC_BYTE((d & 7) << 3 | 5);
        RCC_code32(S, 0);
        RCC_fixup(S, RCC_here(S) - 4, (int)i->imm, 0);
        RCC_done(S, v, d);
        return;
    case RCC_VAREGS:
        d = RCC_dst(S, v, RCC_RAX);
        m = RCC_xmem(RCC_RBP, i->imm == 0 ? 16 + f->vaoff_stk : i->imm == 1 ? S->regsave : 0);
        RCC_xrm(S, 0x8d, 1, d, &m, 0, 0);
        RCC_done(S, v, d);
        return;
    case RCC_LOAD: {
        static const int ops[] = {0, 0x0fbe, 0x0fb6, 0x0fbf, 0x0fb7, 0x8b, 0x8b, 0x8b, 0xf30f10, 0xf20f10, 0xdb, 0x0f10};
        m = RCC_x64addr(S, i, RCC_RAX, RCC_RCX);
        if (i->ty == RCC_LD) { RCC_xrm(S, 0xdb, 0, 5, &m, 0, 0); RCC_fstp(S, v); return; }
        d = S->loc[v] == RCC_NOLOC || S->loc[v] < 0 ? (RCC_isfp(i->ty) ? RCC_X0 : RCC_RAX) : S->loc[v];
        if (w && i->mt == RCC_I32) RCC_xrm(S, 0x63, 1, d, &m, 0, 0); /* movsxd */
        else RCC_xrm(S, ops[i->mt], i->mt == RCC_I64, d, &m, 0, 0);
        if (S->loc[v] != RCC_NOLOC) RCC_done(S, v, d);
        return;
    }
    case RCC_STORE: {
        RCC_Ins *c = RCC_I(i->c);
        m = RCC_x64addr(S, i, RCC_RAX, RCC_RCX);
        if (i->mt == RCC_LD) { RCC_fld(S, i->c); RCC_xrm(S, 0xdb, 0, 7, &m, 0, 0); return; }
        t = i->mt;
        if ((c->op == RCC_ICONST && (t != RCC_I64 || c->imm == (int32_t)c->imm)) || (c->op == RCC_FCONST && t != RCC_V128 && (t == RCC_F32 || !c->imm))) {
            p = t <= RCC_U8 ? 1 : t <= RCC_U16 ? 2 : 4;
            if (p == 2) RCC_BYTE(0x66);
            RCC_xrm(S, p == 1 ? 0xc6 : 0xc7, t == RCC_I64 || t == RCC_F64, 0, &m, p, 0);
            RCC_wr(S->cp, (uint64_t)c->imm, 4);
            S->cp += p;
            return;
        }
        r = RCC_isleaf(c->op) ? -1 : S->loc[i->c];
        if (r < 0) {
            r = RCC_isfp(c->ty) ? RCC_X0 : m.base == RCC_RAX || m.idx == RCC_RAX ? RCC_RCX : RCC_RAX;
            if (r == RCC_RCX && (m.base == RCC_RCX || m.idx == RCC_RCX)) { /* both are taken */
                RCC_xrm(S, 0x8d, 1, RCC_RAX, &m, 0, 0);
                m = RCC_xmem(RCC_RAX, 0);
            }
            RCC_src(S, i->c, r);
        }
        if (t == RCC_I16 || t == RCC_U16) RCC_BYTE(0x66);
        RCC_xrm(S, t == RCC_F32 ? 0xf30f11 : t == RCC_F64 ? 0xf20f11 : t == RCC_V128 ? 0x0f11 : t <= RCC_U8 ? 0x88 : 0x89, t == RCC_I64, r, &m, 0, t <= RCC_U8);
        return;
    }
    case RCC_PARAM:
        if (S->loc[v] != RCC_NOLOC && !S->opt) RCC_x64mov(S, i->ty, S->loc[v], (int)i->imm);
        return;
    case RCC_MCOPY: case RCC_MZERO: RCC_x64block(S, i); return;
    case RCC_CALL: RCC_x64call(S, v); return;
    case RCC_ALLOCA:
        r = RCC_src(S, i->a, RCC_RAX);
        m = RCC_xmem(r, 15);
        RCC_xrm(S, 0x8d, 1, RCC_RAX, &m, 0, 0);
        RCC_x64alui(S, 4, 1, RCC_RAX, -16);
        if (S->os == RCC_WINDOWS) { /* move down one page at a time */
            static const uint8_t probe[] = {0x48, 0x3d, 0x00, 0x10, 0x00, 0x00,       /* cmp rax, 4096 */
                                            0x72, 0x13,                               /* jb out */
                                            0x48, 0x81, 0xec, 0x00, 0x10, 0x00, 0x00, /* sub rsp, 4096 */
                                            0x48, 0x85, 0x24, 0x24,                   /* test [rsp], rsp */
                                            0x48, 0x2d, 0x00, 0x10, 0x00, 0x00,       /* sub rax, 4096 */
                                            0xeb, 0xe5};                              /* jmp back */
            memcpy(S->cp, probe, sizeof probe);
            S->cp += sizeof probe;
        }
        RCC_xrr(S, 0x29, 1, RCC_RAX, RCC_RSP, 0);
        d = RCC_dst(S, v, RCC_RAX);
        m = RCC_xmem(RCC_RSP, f->outsize ? RCC_ALIGN(f->outsize, (int64_t)16) : 0);
        RCC_xrm(S, 0x8d, 1, d, &m, 0, 0);
        RCC_done(S, v, d);
        return;
    case RCC_GETSP:
        d = RCC_dst(S, v, RCC_RAX);
        RCC_xrr(S, 0x89, 1, RCC_RSP, d, 0);
        RCC_done(S, v, d);
        return;
    case RCC_SETSP: RCC_xrr(S, 0x89, 1, RCC_src(S, i->a, RCC_RAX), RCC_RSP, 0); return;
    case RCC_TRAP: if (i->imm) RCC_BYTE(0xcc); else { RCC_BYTE(0x0f); RCC_BYTE(0x0b); } return;
    case RCC_ATOM:
        p = i->mt <= RCC_U8;
        m = RCC_xmem(RCC_x64to(S, i->a, RCC_RCX), 0);
        if (i->imm == RCC_AT_CAS) { RCC_x64to(S, i->c, RCC_RAX); r = RCC_src(S, i->b, RCC_RDX); }
        else r = RCC_x64to(S, i->b, RCC_RAX);
        if (i->imm != RCC_AT_XCHG) RCC_BYTE(0xf0);
        if (i->mt == RCC_I16 || i->mt == RCC_U16) RCC_BYTE(0x66);
        RCC_xrm(S, (i->imm == RCC_AT_CAS ? 0x0fb0 : i->imm == RCC_AT_ADD ? 0x0fc0 : 0x86) + !p, i->mt == RCC_I64, r, &m, 0, p);
        if (S->loc[v] != RCC_NOLOC) RCC_done(S, v, RCC_RAX);
        return;
    case RCC_FENCE: if (!i->imm) { RCC_BYTE(0x0f); RCC_BYTE(0xae); RCC_BYTE(0xf0); } else if (i->imm == 2) { RCC_BYTE(0xf3); RCC_BYTE(0x90); } return;
    case RCC_RET: {
        RCC_Mv mv[4];
        int n = 0;
        if (i->fl & RCC_NORET) return;
        for (t = i->c - 1; t >= 0; t--) { /* backwards: the last one loaded is st(0) */
            RCC_Arg *g = &f->arg[i->b + t];
            if (g->reg == -2) RCC_fld(S, g->v);
            else RCC_addmv(S, mv, &n, g->reg, g->v);
        }
        RCC_pmove(S, mv, n);
        RCC_x64epilogue(S, i->fl & RCC_TAIL);
        return;
    }
    case RCC_IGOTO: RCC_xrr(S, 0xff, 0, 4, RCC_src(S, i->a, RCC_RAX), 0); return;
    }
    if (RCC_iscmp(op)) {
        int cc = RCC_x64cmp(S, i, &p);
        d = RCC_dst(S, v, RCC_RAX);
        RCC_xrr(S, 0x0f90 | cc, 0, 0, RCC_RAX, 0);
        if (p) { /* combine with the parity flag */
            RCC_xrr(S, p == 1 ? 0x0f9b : 0x0f9a, 0, 0, RCC_RCX, 0);
            RCC_xrr(S, p == 1 ? 0x20 : 0x08, 0, RCC_RCX, RCC_RAX, 0);
        }
        RCC_xrr(S, 0x0fb6, 0, d, RCC_RAX, 0);
        RCC_done(S, v, d);
        return;
    }
    if (op == RCC_JMP || op == RCC_INVOKE) {
        RCC_x64jmp(S, k->succ[0], next);
    } else if (op == RCC_BR) {
        RCC_x64br(S, i, k->succ[0], k->succ[1], next);
    } else if (op == RCC_SWITCH) {
        int tab;
        r = RCC_src(S, i->a, RCC_RCX);
        RCC_xrr(S, 0x89, 0, r, RCC_RCX, 0);  /* zero-extends */
        RCC_BYTE(0x48); RCC_BYTE(0x8d); RCC_BYTE(0x05); RCC_code32(S, 0); /* lea rax, [rip + table] */
        t = RCC_here(S);
        m = RCC_xmem(RCC_RAX, 0);
        m.idx = RCC_RCX;
        m.sc = 2;
        RCC_xrm(S, 0x63, 1, RCC_RCX, &m, 0, 0);
        RCC_xrr(S, 0x01, 1, RCC_RCX, RCC_RAX, 0);
        RCC_xrr(S, 0xff, 0, 4, RCC_RAX, 0);
        while (RCC_here(S) & 3) RCC_BYTE(0xcc);
        tab = RCC_here(S);
        RCC_wr(S->cp + (t - tab) - 4, (uint64_t)(tab - t), 4);
        for (r = 0; r < k->ntab; r++) {
            RCC_room(S, 512);
            RCC_fixup(S, RCC_here(S), f->pool[k->tab + r], tab);
            RCC_code32(S, 0);
        }
    }
}

static const uint8_t RCC_x64iord[] = {2, 6, 7, 8, 9, 10, 11, 3, 12, 13, 14, 15, 255};
static const uint8_t RCC_x64ford[] = {32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 255};
static const uint8_t RCC_x64winiord[] = {2, 8, 9, 10, 11, 6, 7, 3, 12, 13, 14, 15, 255};
static const uint8_t RCC_x64winford[] = {32, 33, 34, 35, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 255};

/* Can operand k (0: a, 1: b) of i, a load, become a memory operand? Swaps the
   operands if that makes it possible. */
static int RCC_x64fold(RCC_State *S, RCC_Ins *i, int k) {
    int op = i->op, n;
    if (RCC_isimm(S, i->b)) return !k && (op == RCC_MUL || (op >= RCC_EQ && op <= RCC_GTU));
    if (op >= RCC_FLT && op <= RCC_FGE) return k == (op >= RCC_FGT) && i->mt != RCC_LD;
    if (i->ty == RCC_LD || i->mt == RCC_LD) return 0;
    if ((op >= RCC_EQ && op <= RCC_FNE) || op == RCC_ADD || op == RCC_MUL || op == RCC_AND || op == RCC_OR || op == RCC_XOR || op == RCC_FADD || op == RCC_FMUL) {
        if (k) return 1;
        n = i->a; i->a = i->b; i->b = n;
        if (op >= RCC_EQ && op <= RCC_GTU) i->op = (uint8_t)RCC_swapcmp(op);
        return 1;
    }
    return k && (op == RCC_SUB || op == RCC_FSUB || op == RCC_FDIV);
}

static int RCC_x64okaddr(int idx, int sc, int64_t disp, int size) { (void)idx; (void)sc; (void)disp; (void)size; return 1; }

#define RCC_X64FNS RCC_x64clobbers, RCC_x64fold, RCC_x64okaddr, RCC_x64mov, RCC_x64leaf, RCC_x64ins, RCC_x64prologue, RCC_x64finish, RCC_x64vop
static const RCC_Arch RCC_x64sysv = {RCC_x64iord, RCC_x64ford, 0xf008, 0, RCC_X64FNS, {0, 1}, {47, 46}};
static const RCC_Arch RCC_x64win = {RCC_x64winiord, RCC_x64winford, 0x0000ffc00000f0c8, 0x0000ffc000000000, RCC_X64FNS, {0, 1}, {36, 37}};
