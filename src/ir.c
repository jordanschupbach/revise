/* IR construction and local simplification.

   A value is the index of the instruction that computes it. Constants and the
   addresses of symbols and stack slots are "leaves": they belong to no block,
   and the code generator folds them into their users.

   Operands: LOAD a=base b=index(or 0) imm=displacement. STORE likewise, with
   c=value. LEA is the same address as a value. MCOPY a=dst b=src imm=size.
   MZERO a=dst imm=size. CALL a=callee b=first arg record c=count; imm=slot that
   receives a struct result + 1, whose pieces are the arg records after the
   arguments, up to one with reg -1. RET b,c=result records. PHI b=pool index
   c=count, in predecessor order. SWITCH a=index, BR a=condition, IGOTO a=address;
   successors are in the block. SELECT a=condition b,c=values. FCONST imm=bits,
   but LD: a=symbol of the bytes, V128: a=the same, or 0: imm twice. */

#define RCC_I(v) (&S->f->ins[v])

static int RCC_newins(RCC_State *S, const RCC_Ins *t) {
    RCC_Func *f = S->f;
    RCC_GROW(S, f->ins, f->nins, f->cins);
    f->ins[f->nins] = *t;
    return f->nins++;
}

static int RCC_leaf(RCC_State *S, int op, int ty, int a, int64_t imm) {
    uint32_t h = ((uint32_t)imm * 31u + (uint32_t)(imm >> 32) + (uint32_t)a * 131u + (uint32_t)op * 7u + (uint32_t)ty) * 2654435769u >> 24;
    int v = S->leaftab[h];
    RCC_Ins t;
    if (v && v < S->f->nins) {
        RCC_Ins *i = RCC_I(v);
        if (i->op == op && i->ty == ty && i->a == a && i->imm == imm) return v;
    }
    memset(&t, 0, sizeof t);
    t.op = (uint8_t)op;
    t.ty = (uint8_t)ty;
    t.a = a;
    t.imm = imm;
    return S->leaftab[h] = RCC_newins(S, &t);
}

static int RCC_ldconst(RCC_State *S, long double f);

/* Floating-point zero. A long double constant always lives in memory. */
static int RCC_fzero(RCC_State *S, int ty) { return RCC_leaf(S, RCC_FCONST, ty, ty == RCC_LD ? RCC_ldconst(S, 0) : 0, 0); }

static int RCC_iconst(RCC_State *S, int ty, int64_t v) {
    return RCC_leaf(S, RCC_ICONST, ty, 0, ty == RCC_I32 ? (int32_t)v : v);
}

static int RCC_isleaf(int op) { return op >= RCC_ICONST && op <= RCC_OUTARG; }
static int RCC_isfp(int ty) { return ty >= RCC_F32; }
static int RCC_iscmp(int op) { return op >= RCC_EQ && op <= RCC_FGE; }

static int RCC_newblk(RCC_State *S) {
    RCC_Func *f = S->f;
    RCC_GROW(S, f->blk, f->nblk, f->cblk);
    memset(&f->blk[f->nblk], 0, sizeof *f->blk);
    return f->nblk++;
}

/* Appends block b to the layout and makes it current. */
static void RCC_start(RCC_State *S, int b) {
    S->f->blk[S->f->tail].next = b;
    S->f->tail = S->cur = b;
}

static void RCC_append(RCC_State *S, int b, int v) {
    RCC_Blk *k = &S->f->blk[b];
    if (k->last) RCC_I(k->last)->next = v;
    else k->first = v;
    k->last = v;
    RCC_I(v)->bb = b;
}

static void RCC_use(RCC_State *S, int v) { if (v) RCC_I(v)->uses++; }

/* Appends an instruction to the current block without simplifying it. Code
   after a jump goes to a fresh block that nothing refers to. */
static int RCC_raw(RCC_State *S, const RCC_Ins *t) {
    int v = RCC_newins(S, t);
    RCC_I(v)->next = RCC_I(v)->uses = 0;
    if (!S->cur) RCC_start(S, RCC_newblk(S));
    RCC_append(S, S->cur, v);
    RCC_use(S, t->a);
    if (t->op != RCC_CALL && t->op != RCC_RET && t->op != RCC_PHI) {
        RCC_use(S, t->b);
        RCC_use(S, t->c);
    }
    return v;
}

static int RCC_op(RCC_State *S, int op, int ty, int a, int b, int64_t imm) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = (uint8_t)op;
    t.ty = (uint8_t)ty;
    t.a = a;
    t.b = b;
    t.imm = imm;
    return RCC_raw(S, &t);
}

static void RCC_jmp(RCC_State *S, int b) {
    RCC_op(S, RCC_JMP, 0, 0, 0, 0);
    S->f->blk[S->cur].succ[0] = b;
    S->cur = 0;
}

static void RCC_br(RCC_State *S, int v, int t, int e) {
    if (t == e) { RCC_jmp(S, t); return; }
    if (RCC_I(v)->op == RCC_ICONST) { RCC_jmp(S, RCC_I(v)->imm ? t : e); return; }
    RCC_op(S, RCC_BR, 0, v, 0, 0);
    S->f->blk[S->cur].succ[0] = t;
    S->f->blk[S->cur].succ[1] = e;
    S->cur = 0;
}

static int RCC_poolget(RCC_State *S, int n) {
    RCC_Func *f = S->f;
    int at = f->npool;
    while (f->npool + n >= f->cpool) f->pool = RCC_grow(S, f->pool, &f->cpool, sizeof *f->pool);
    f->npool += n;
    return at;
}

static RCC_Arg *RCC_newarg(RCC_State *S, int v, int reg, int ty, int off) {
    RCC_Func *f = S->f;
    RCC_Arg *a;
    RCC_GROW(S, f->arg, f->narg, f->carg);
    a = &f->arg[f->narg++];
    a->v = v;
    a->reg = (int16_t)reg;
    a->ty = (uint8_t)ty;
    a->off = off;
    return a;
}

static int RCC_newslot(RCC_State *S, int64_t size, int align) {
    RCC_Func *f = S->f;
    RCC_GROW(S, f->slot, f->nslot, f->cslot);
    memset(&f->slot[f->nslot], 0, sizeof *f->slot);
    f->slot[f->nslot].size = size;
    f->slot[f->nslot].align = align;
    return f->nslot++;
}

static int RCC_slotaddr(RCC_State *S, int slot) {
    RCC_SlotI *s = &S->f->slot[slot];
    if (!s->leaf) {
        RCC_Ins t;
        int v;
        memset(&t, 0, sizeof t);
        t.op = RCC_SLOT;
        t.ty = RCC_I64;
        t.a = slot;
        v = RCC_newins(S, &t);
        S->f->slot[slot].leaf = v;
        return v;
    }
    return s->leaf;
}

/* ---- simplification ---- */

static int RCC_log2(uint64_t v) {
    int n = 0;
    if (!v || v & (v - 1)) return -1;
    while (v >>= 1) n++;
    return n;
}

static int64_t RCC_fold(int op, int ty, int64_t x, int64_t y, int *ok) {
    uint64_t a = (uint64_t)x, b = (uint64_t)y;
    int w = ty == RCC_I32, m = w ? 31 : 63;
    if (w) { a = (uint32_t)a; b = (uint32_t)b; }
    *ok = 1;
    switch (op) {
    case RCC_ADD: a += b; break;
    case RCC_SUB: a -= b; break;
    case RCC_MUL: a *= b; break;
    case RCC_AND: a &= b; break;
    case RCC_OR: a |= b; break;
    case RCC_XOR: a ^= b; break;
    case RCC_SHL: a <<= b & (uint64_t)m; break;
    case RCC_SHR: a >>= b & (uint64_t)m; break;
    case RCC_SAR: a = (uint64_t)(x >> (b & (uint64_t)m)); break;
    case RCC_DIVU: if (!b) { *ok = 0; return 0; } a /= b; break;
    case RCC_REMU: if (!b) { *ok = 0; return 0; } a %= b; break;
    case RCC_DIVS: case RCC_REMS:
        if (!y) { *ok = 0; return 0; }
        if (y == -1) a = op == RCC_DIVS ? 0 - a : 0;
        else a = (uint64_t)(op == RCC_DIVS ? x / y : x % y);
        break;
    case RCC_EQ: return a == b;
    case RCC_NE: return a != b;
    case RCC_LTS: return x < y;
    case RCC_LES: return x <= y;
    case RCC_GTS: return x > y;
    case RCC_GES: return x >= y;
    case RCC_LTU: return a < b;
    case RCC_LEU: return a <= b;
    case RCC_GTU: return a > b;
    case RCC_GEU: return a >= b;
    default: *ok = 0; return 0;
    }
    return w ? (int32_t)(uint32_t)a : (int64_t)a;
}

static int64_t RCC_foldun(int op, int64_t x) {
    switch (op) {
    case RCC_NEG: return (int64_t)(0 - (uint64_t)x);
    case RCC_NOT: return ~x;
    case RCC_SX8: return (int8_t)x;
    case RCC_ZX8: return (uint8_t)x;
    case RCC_SX16: return (int16_t)x;
    case RCC_ZX16: return (uint16_t)x;
    case RCC_ZX32: return (uint32_t)x;
    default: return (int32_t)x; /* SX32, TRUNC */
    }
}

/* Swapped operands: a<b becomes b>a. */
static int RCC_swapcmp(int op) {
    static const uint8_t t[] = {RCC_EQ, RCC_NE, RCC_GTS, RCC_LES, RCC_GES, RCC_LTS, RCC_GTU, RCC_LEU, RCC_GEU, RCC_LTU,
                                RCC_FEQ, RCC_FNE, RCC_FGT, RCC_FGE, RCC_FLT, RCC_FLE};
    return t[op - RCC_EQ];
}
/* Integer comparisons come in pairs of opposites. */
static int RCC_invcmp(int op) { return ((op - RCC_EQ) ^ 1) + RCC_EQ; }

/* An upper bound on the number of low bits of v that can be non-zero. */
static int RCC_zbits(RCC_State *S, int v) {
    RCC_Ins *i = RCC_I(v);
    int w = i->ty == RCC_I64 ? 64 : 32, n;
    if (RCC_iscmp(i->op)) return 1;
    switch (i->op) {
    case RCC_ZX8: return 8;
    case RCC_ZX16: return 16;
    case RCC_ZX32: return 32;
    case RCC_LOAD: return i->mt == RCC_U8 ? 8 : i->mt == RCC_U16 ? 16 : i->mt == RCC_U32 ? 32 : w;
    case RCC_ICONST: if (i->imm < 0) return w; for (n = 0; i->imm >> n; n++) {} return n;
    case RCC_AND:
        if (RCC_I(i->b)->op != RCC_ICONST || RCC_I(i->b)->imm < 0) return w;
        for (n = 0; RCC_I(i->b)->imm >> n; n++) {}
        return n;
    case RCC_SHR:
        if (RCC_I(i->b)->op != RCC_ICONST) return w;
        return w - (int)(RCC_I(i->b)->imm & (w - 1));
    default: return w;
    }
}

/* Simplifies *t. Returns an equivalent existing value, or 0 after possibly
   rewriting *t into something cheaper. */
static int RCC_un(RCC_State *S, int op, int ty, int a);

/* A value with the same low n bits as v, without what only sets other bits. */
static int RCC_lowbits(RCC_State *S, int v, int n) {
    for (;;) {
        const RCC_Ins *i = RCC_I(v), *b = RCC_I(i->b);
        int k, side;
        uint64_t m = ~(uint64_t)0 >> (64 - n);
        if (i->op == RCC_ZX32 || i->op == RCC_SX32 || i->op == RCC_TRUNC || ((i->op == RCC_ZX16 || i->op == RCC_SX16) && n <= 16) || ((i->op == RCC_ZX8 || i->op == RCC_SX8) && n <= 8)) { v = i->a; continue; }
        if (i->op == RCC_AND && b->op == RCC_ICONST && ((uint64_t)b->imm & m) == m) { v = i->a; continue; }
        if (i->op != RCC_OR) return v;
        for (k = 0; k < 2; k++) { /* is one side zero there? */
            const RCC_Ins *q = RCC_I(side = k ? i->a : i->b);
            const RCC_Ins *c = q->op == RCC_SHL || q->op == RCC_AND ? RCC_I(q->b) : q;
            if (c->op != RCC_ICONST) continue;
            if (q->op == RCC_SHL ? c->imm >= n : (q->op == RCC_AND || q == c) && !((uint64_t)c->imm & m)) break;
        }
        if (k == 2) return v;
        v = side == i->a ? i->b : i->a;
    }
}

static int RCC_vecsimplify(RCC_State *S, RCC_Ins *t);

static int RCC_simplify(RCC_State *S, RCC_Ins *t) {
    int op = t->op, ty = t->ty, ok, n;
    RCC_Ins *a, *b, *c;
    int64_t k;
    if (op == RCC_BITCAST) {
        a = RCC_I(t->a);
        if (a->op == RCC_ICONST && !a->imm) return RCC_fzero(S, ty);
        return a->op == RCC_BITCAST && RCC_I(a->a)->ty == ty ? a->a : 0;
    }
    if (RCC_EXT_VECTORS && op == RCC_VEC) return RCC_vecsimplify(S, t);
    if (op < RCC_ADD || op > RCC_TRUNC || (op >= RCC_FADD && op <= RCC_FSQRT)) return 0;
    a = RCC_I(t->a);
    if (S->opt && (op == RCC_TRUNC || op == RCC_ZX8 || op == RCC_ZX16 || op == RCC_SX8 || op == RCC_SX16) && a->op != RCC_ICONST) {
        n = RCC_lowbits(S, t->a, op == RCC_TRUNC ? 32 : op == RCC_ZX8 || op == RCC_SX8 ? 8 : 16);
        if (n != t->a && op == RCC_TRUNC && RCC_I(n)->ty == RCC_I32) return n;
        if (n != t->a && op != RCC_TRUNC && RCC_I(n)->ty == RCC_I64) n = RCC_un(S, RCC_TRUNC, RCC_I32, n);
        t->a = n;
        a = RCC_I(n);
    }
    if (op == RCC_NEG || op == RCC_NOT || op >= RCC_SX8) {
        if (a->op == RCC_ICONST) return RCC_iconst(S, ty, RCC_foldun(op, a->imm));
        if (op == RCC_ZX8 && RCC_zbits(S, t->a) <= 8) return t->a;
        if (op == RCC_ZX16 && RCC_zbits(S, t->a) <= 16) return t->a;
        if (op == RCC_SX16 && (RCC_zbits(S, t->a) <= 15 || a->op == RCC_SX8)) return t->a;
        if (op == RCC_SX8 && RCC_zbits(S, t->a) <= 7) return t->a;
        if ((op == RCC_SX8 || op == RCC_SX16) && a->op == RCC_LOAD && a->mt == (op == RCC_SX8 ? RCC_I8 : RCC_I16)) return t->a;
        if (op == a->op && (op == RCC_NEG || op == RCC_NOT)) return a->a;
        if (op == RCC_TRUNC && (a->op == RCC_SX32 || a->op == RCC_ZX32)) return a->a;
        return 0;
    }
    if (op >= RCC_FEQ && op <= RCC_FGE) return 0;
    b = RCC_I(t->b);
    if (a->op == RCC_ICONST && b->op == RCC_ICONST) {
        k = RCC_fold(op, RCC_iscmp(op) ? t->mt : ty, a->imm, b->imm, &ok);
        if (ok) return RCC_iconst(S, ty, k);
        return 0;
    }
    /* constants (then leaves) go to the right */
    if ((op == RCC_ADD || op == RCC_MUL || op == RCC_AND || op == RCC_OR || op == RCC_XOR || RCC_iscmp(op)) &&
        (a->op == RCC_ICONST)) {
        n = t->a; t->a = t->b; t->b = n;
        if (RCC_iscmp(op)) t->op = (uint8_t)(op = RCC_swapcmp(op));
        a = RCC_I(t->a);
        b = RCC_I(t->b);
    }
    if (t->a == t->b) {
        if (op == RCC_SUB || op == RCC_XOR) return RCC_iconst(S, ty, 0);
        if (op == RCC_AND || op == RCC_OR) return t->a;
        if (op == RCC_EQ || op == RCC_LES || op == RCC_GES || op == RCC_LEU || op == RCC_GEU) return RCC_iconst(S, ty, 1);
        if (RCC_iscmp(op)) return RCC_iconst(S, ty, 0);
    }
    if (b->op != RCC_ICONST) return 0;
    k = b->imm;
    if (op == RCC_SUB) { /* a - k becomes a + -k */
        t->op = (uint8_t)(op = RCC_ADD);
        k = (int64_t)(0 - (uint64_t)k);
        n = RCC_iconst(S, ty, k);
        t->b = n;
        a = RCC_I(t->a);
        k = RCC_I(n)->imm;
    }
    switch (op) {
    case RCC_ADD:
        if (!k) return t->a;
        if (a->op == RCC_ADDR || a->op == RCC_SLOT || a->op == RCC_OUTARG)
            if (a->imm + k == (int32_t)(a->imm + k)) return RCC_leaf(S, a->op, a->ty, a->a, a->imm + k);
        /* fall through */
    case RCC_AND: case RCC_OR: case RCC_XOR: case RCC_MUL:
        if (op == RCC_MUL) {
            if (!k) return t->b;
            if (k == 1) return t->a;
        }
        if (op == RCC_AND) {
            if (!k) return t->b;
            if (k == -1) return t->a;
            n = RCC_zbits(S, t->a);
            if (n < 63 && ((k + 1) & k) == 0 && k >= ((int64_t)1 << n) - 1) return t->a;
        }
        if ((op == RCC_OR || op == RCC_XOR) && !k) return t->a;
        if (a->op == op && (c = RCC_I(a->b))->op == RCC_ICONST) { /* (x op k1) op k2 */
            k = RCC_fold(op, ty, c->imm, k, &ok);
            t->a = a->a;
            n = RCC_iconst(S, ty, k);
            t->b = n;
            return RCC_simplify(S, t);
        }
        if (op == RCC_MUL && (n = RCC_log2((uint64_t)k)) > 0) {
            t->op = RCC_SHL;
            n = RCC_iconst(S, RCC_I32, n);
            t->b = n;
            return RCC_simplify(S, t);
        }
        break;
    case RCC_SHL: case RCC_SHR: case RCC_SAR:
        k &= ty == RCC_I32 ? 31 : 63;
        if (!k) return t->a;
        if (op == RCC_SHR && k == 32 && a->op == RCC_OR && RCC_I(a->b)->op == RCC_SHL && RCC_I(RCC_I(a->b)->b)->op == RCC_ICONST && RCC_I(RCC_I(a->b)->b)->imm == 32 &&
            RCC_zbits(S, a->a) <= 32 && RCC_zbits(S, RCC_I(a->b)->a) <= 32) return RCC_I(a->b)->a; /* the upper half of a pair */
        if (a->op == op && (c = RCC_I(a->b))->op == RCC_ICONST && c->imm > 0 && c->imm + k < (ty == RCC_I32 ? 32 : 64)) {
            t->a = a->a;
            n = RCC_iconst(S, RCC_I32, c->imm + k);
            t->b = n;
        }
        break;
    case RCC_DIVU: case RCC_REMU:
        n = RCC_log2(ty == RCC_I32 ? (uint32_t)k : (uint64_t)k);
        if (n < 0) break;
        if (op == RCC_REMU) { t->op = RCC_AND; n = RCC_iconst(S, ty, k - 1); t->b = n; }
        else { t->op = RCC_SHR; n = RCC_iconst(S, RCC_I32, n); t->b = n; }
        return RCC_simplify(S, t);
    case RCC_DIVS: if (k == 1) return t->a; break;
    case RCC_EQ: case RCC_NE:
        if (!k && a->op >= RCC_EQ && a->op <= RCC_GTU) { /* !(x < y), or (x < y) != 0 */
            if (op == RCC_NE) return t->a;
            t->op = (uint8_t)RCC_invcmp(a->op);
            t->mt = a->mt;
            t->b = a->b;
            t->a = a->a;
        } else if (!k && RCC_iscmp(a->op) && op == RCC_NE) {
            return t->a;
        } else if (!k && (a->op == RCC_ZX32 || a->op == RCC_SX32)) {
            t->mt = RCC_I32;
            t->a = a->a;
            n = RCC_iconst(S, RCC_I32, 0);
            t->b = n;
        }
        break;
    case RCC_LTU: if (!k) return RCC_iconst(S, ty, 0); break;
    case RCC_GEU: if (!k) return RCC_iconst(S, ty, 1); break;
    case RCC_GTU: if (!k) t->op = RCC_NE; break;
    case RCC_LEU: if (!k) t->op = RCC_EQ; break;
    }
    return 0;
}

static int RCC_emit(RCC_State *S, RCC_Ins *t) {
    int v = RCC_simplify(S, t);
    return v ? v : RCC_raw(S, t);
}

static int RCC_bin(RCC_State *S, int op, int ty, int a, int b) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = (uint8_t)op;
    t.ty = (uint8_t)ty;
    if (RCC_iscmp(op)) t.mt = RCC_I(a)->ty;
    t.a = a;
    t.b = b;
    return RCC_emit(S, &t);
}

static int RCC_un(RCC_State *S, int op, int ty, int a) { return RCC_bin(S, op, ty, a, 0); }

static int RCC_addk(RCC_State *S, int a, int64_t k) {
    return k ? RCC_bin(S, RCC_ADD, RCC_I64, a, RCC_iconst(S, RCC_I64, k)) : a;
}

static int RCC_valty(int mt) { return mt <= RCC_U32 ? RCC_I32 : mt; }

static int RCC_load(RCC_State *S, int mt, int a, int64_t off, int fl) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = RCC_LOAD;
    t.ty = (uint8_t)RCC_valty(mt);
    t.mt = (uint8_t)(mt == RCC_U32 ? RCC_I32 : mt);
    t.a = a;
    t.imm = off;
    t.fl = (uint8_t)fl;
    return RCC_raw(S, &t);
}

static void RCC_store(RCC_State *S, int mt, int a, int64_t off, int v, int fl) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = RCC_STORE;
    t.mt = (uint8_t)mt;
    t.a = a;
    t.c = v;
    t.imm = off;
    t.fl = (uint8_t)fl;
    RCC_raw(S, &t);
}

/* ---- vectors ---- */

static int RCC_vecop(RCC_State *S, int k, int mt, int ty, int a, int b, int64_t imm) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = RCC_VEC;
    t.sc = (uint8_t)k;
    t.mt = (uint8_t)mt;
    t.ty = (uint8_t)ty;
    t.a = a;
    t.b = b;
    t.imm = imm;
    return RCC_emit(S, &t);
}

/* A constant that is the same 8 bytes twice. */
static int RCC_veck(RCC_State *S, int64_t v) { return RCC_leaf(S, RCC_FCONST, RCC_V128, 0, v); }

static int RCC_isveck(const RCC_Ins *i, int64_t v) { return i->op == RCC_FCONST && !i->a && i->imm == v; }

/* The low n bytes of v, repeated. */
static int64_t RCC_repeat(int64_t v, int n) {
    uint64_t u = (uint64_t)v;
    for (; n < 8; n *= 2) u = (u & ~(uint64_t)0 >> (64 - n * 8)) | u << n * 8;
    return (int64_t)u;
}

static int RCC_lanesize(int mt) { return mt == RCC_I8 ? 1 : mt == RCC_I16 ? 2 : mt == RCC_I32 || mt == RCC_F32 ? 4 : 8; }

/* Is every lane of v, which has n bytes, either all ones or zero? */
static int RCC_ismask(RCC_State *S, int v, int n, int depth) {
    const RCC_Ins *i = RCC_I(v);
    if (RCC_isveck(i, 0) || RCC_isveck(i, -1)) return 1;
    if (i->op != RCC_VEC || depth > 4) return 0;
    if (i->sc >= RCC_V_EQ && i->sc <= RCC_V_GE) return RCC_lanesize(i->mt) >= n;
    return i->sc >= RCC_V_AND && i->sc <= RCC_V_ANDN && RCC_ismask(S, i->a, n, depth + 1) && RCC_ismask(S, i->b, n, depth + 1);
}

static int RCC_vecsimplify(RCC_State *S, RCC_Ins *t) {
    RCC_Ins *a = RCC_I(t->a), *b = RCC_I(t->b);
    int k = t->sc, n;
    int64_t i = t->imm;
    switch (k) {
    case RCC_V_AND: case RCC_V_OR: case RCC_V_XOR:
        if (a->op == RCC_FCONST) { n = t->a; t->a = t->b; t->b = n; a = RCC_I(t->a); b = RCC_I(t->b); }
        if (RCC_isveck(b, k == RCC_V_AND ? -1 : 0)) return t->a;
        if (t->a == t->b) return k == RCC_V_XOR ? RCC_veck(S, 0) : t->a;
        if (k == RCC_V_XOR && a->op == RCC_VEC && a->sc == k && a->b == t->b && b->op == RCC_FCONST) return a->a;
        if (k == RCC_V_AND && b->op == RCC_VEC && b->sc == RCC_V_XOR && RCC_isveck(RCC_I(b->b), -1)) { n = t->a; t->a = t->b; t->b = n; a = b; }
        if (k == RCC_V_AND && a->op == RCC_VEC && a->sc == RCC_V_XOR && RCC_isveck(RCC_I(a->b), -1)) { t->a = a->a; t->sc = RCC_V_ANDN; }
        return 0;
    case RCC_V_ANDN:
        if (a->op == RCC_VEC && a->sc == RCC_V_XOR && RCC_isveck(RCC_I(a->b), -1)) { t->a = a->a; t->sc = RCC_V_AND; return RCC_vecsimplify(S, t); }
        return RCC_isveck(a, 0) ? t->b : 0;
    case RCC_V_EQ: /* the opposite of what is a comparison already */
        if (t->mt > RCC_I64 || !RCC_isveck(b, 0) || !RCC_ismask(S, t->a, RCC_lanesize(t->mt), 0)) return 0;
        t->sc = RCC_V_XOR;
        t->mt = RCC_I64;
        n = RCC_veck(S, -1);
        t->b = n;
        return RCC_vecsimplify(S, t);
    case RCC_V_SPLAT:
        if (a->op != RCC_ICONST && a->op != RCC_FCONST) return 0;
        return RCC_veck(S, RCC_repeat(a->imm, RCC_lanesize(t->mt)));
    case RCC_V_LANE:
        if (a->op == RCC_FCONST && !a->a) return RCC_leaf(S, RCC_FCONST, t->ty, 0, t->ty == RCC_F64 ? a->imm : (int64_t)((uint64_t)a->imm >> (i & 1) * 32 & 0xffffffff));
        if (t->mt != RCC_F64) return 0;
        for (; a->op == RCC_VEC && a->sc == RCC_V_INS; a = RCC_I(t->a)) {
            if (a->imm == i) return a->b;
            t->a = a->a;
        }
        return 0;
    case RCC_V_INS: /* what was in that lane before does not matter */
        while (a->op == RCC_VEC && a->sc == k && a->imm == i) { t->a = a->a; a = RCC_I(t->a); }
        if (b->op != RCC_VEC || b->sc != RCC_V_LANE || b->mt != RCC_F64 || b->imm != i) return 0;
        if (b->a == t->a) return b->a;
        if (a->op == RCC_VEC && a->sc == k && RCC_I(a->b)->op == RCC_VEC && RCC_I(a->b)->sc == RCC_V_LANE && RCC_I(a->b)->mt == RCC_F64 &&
            RCC_I(a->b)->a == b->a && RCC_I(a->b)->imm == a->imm) return b->a; /* put together from its own halves */
        return 0;
    }
    return 0;
}

/* ---- functions ---- */

static RCC_Func *RCC_newfunc(RCC_State *S, RCC_Decl *d) {
    RCC_Func *f = S->freefn;
    if (f) { S->freefn = NULL; }
    else {
        f = RCC_xrealloc(S, NULL, sizeof *f);
        memset(f, 0, sizeof *f);
        RCC_GROW(S, f->ins, f->nins, f->cins);
        RCC_GROW(S, f->blk, f->nblk, f->cblk);
        RCC_GROW(S, f->slot, f->nslot, f->cslot);
        RCC_GROW(S, f->pool, f->npool, f->cpool);
        RCC_GROW(S, f->arg, f->narg, f->carg);
    }
    memset(f->ins, 0, sizeof *f->ins);
    memset(f->blk, 0, sizeof *f->blk);
    f->nins = f->nblk = f->nslot = f->npool = f->narg = 1;
    f->nlab = 0;
    f->decl = d;
    f->entry = f->tail = 0;
    f->outsize = 0;
    f->hasalloca = f->hascall = f->variadic = 0;
    f->size = 0;
    f->asmloc = 0;
    memset(S->leaftab, 0, sizeof S->leaftab);
    return f;
}

static void RCC_dropfunc(RCC_State *S, RCC_Func *f, int final) {
    if (!f) return;
    if (!final && !S->freefn && f->cins < 1 << 16) { S->freefn = f; return; }
    free(f->ins); free(f->blk); free(f->slot); free(f->pool); free(f->arg); free(f->lab);
    free(f);
}
