/* Types, layout, and the calling-convention rules for passing them. */

static int RCC_isint(const RCC_Type *t) { return t->kind >= RCC_BOOL && t->kind <= RCC_ULLONG; }
static int RCC_isflo(const RCC_Type *t) { return t->kind >= RCC_FLOAT && t->kind <= RCC_LDOUBLE; }
static int RCC_isarith(const RCC_Type *t) { return t->kind >= RCC_BOOL && t->kind <= RCC_LDOUBLE; }
static int RCC_isscalar(const RCC_Type *t) { return t->kind >= RCC_BOOL && t->kind <= RCC_PTR; }
static int RCC_isrec(const RCC_Type *t) { return t->kind >= RCC_STRUCT; }

static int RCC_isunsigned(RCC_State *S, const RCC_Type *t) {
    switch (t->kind) {
    case RCC_BOOL: case RCC_UCHAR: case RCC_USHORT: case RCC_UINT: case RCC_ULONG: case RCC_ULLONG: case RCC_PTR:
        return 1;
    case RCC_CHAR: return S->unsigned_char;
    default: return 0;
    }
}

static int64_t RCC_sizeof(RCC_State *S, const RCC_Type *t) {
    static const uint8_t sz[] = {1, 1, 1, 1, 1, 2, 2, 4, 4, 0, 0, 8, 8, 4, 8};
    switch (t->kind) {
    case RCC_LONG: case RCC_ULONG: return S->longsize;
    case RCC_LDOUBLE: return S->ldsize;
    case RCC_PTR: return 8;
    case RCC_ARRAY: return t->len < 0 ? 0 : t->len * RCC_sizeof(S, t->base);
    case RCC_FUNC: return 1;
    case RCC_STRUCT: case RCC_UNION: return t->rec->size;
    default: return sz[t->kind];
    }
}

static int RCC_alignof(RCC_State *S, const RCC_Type *t) {
    if (t->align) return t->align;
    if (t->kind == RCC_ARRAY) return RCC_alignof(S, t->base);
    if (RCC_isrec(t)) return t->rec->align;
    return (int)RCC_sizeof(S, t);
}

static int RCC_complete(const RCC_Type *t) {
    if (t->kind == RCC_ARRAY) return (t->len >= 0 || t->vla) && RCC_complete(t->base);
    if (RCC_isrec(t)) return t->rec->complete;
    return t->kind != RCC_VOID && t->kind != RCC_FUNC;
}

static RCC_Type *RCC_newtype(RCC_State *S, int kind, RCC_Type *base) {
    RCC_Type *t = RCC_alloc(S, &S->perm, sizeof *t);
    t->kind = (uint8_t)kind;
    t->base = base;
    t->uq = t;
    return t;
}

static RCC_Type *RCC_ptrto(RCC_State *S, RCC_Type *t) {
    if (!t->ptr) t->ptr = RCC_newtype(S, RCC_PTR, t);
    return t->ptr;
}

static RCC_Type *RCC_arrayof(RCC_State *S, RCC_Type *t, int64_t len) {
    RCC_Type *a = RCC_newtype(S, RCC_ARRAY, t);
    a->len = len;
    return a;
}

static RCC_Type *RCC_qualify(RCC_State *S, RCC_Type *t, int q) {
    RCC_Type *n;
    if ((t->quals | q) == t->quals) return t;
    if (t->kind == RCC_ARRAY) { /* qualifiers apply to the element type */
        n = RCC_newtype(S, RCC_ARRAY, NULL);
        *n = *t;
        n->uq = n;
        n->ptr = NULL;
        n->base = RCC_qualify(S, t->base, q);
        return n;
    }
    n = RCC_newtype(S, t->kind, NULL);
    *n = *t;
    n->ptr = NULL;
    n->quals |= (uint8_t)q;
    if (q & RCC_ATOMIC && RCC_complete(t)) { /* one instruction needs them aligned */
        int64_t z = RCC_sizeof(S, t);
        if (z <= 16 && !(z & (z - 1)) && z > RCC_alignof(S, t)) n->align = (int)z;
    }
    return n;
}

static int RCC_quals(const RCC_Type *t) {
    while (t->kind == RCC_ARRAY) t = t->base;
    return t->quals;
}

static int RCC_same(const RCC_Type *a, const RCC_Type *b, int q);

/* C23: do these definitions of the same tag say the same? */
static int RCC_samerec(RCC_Rec *a, RCC_Rec *b, int inside) {
    RCC_Field *x = a->fields, *y = b->fields;
    if (a->tag != b->tag || !(a->tag || inside)) return 0;
    if (a->busy || !a->complete || !b->complete) return 1;
    if (a->size != b->size || a->align != b->align) return 0;
    a->busy = 1;
    while (x && y && x->name == y->name && x->bitw == y->bitw && x->off == y->off &&
           (RCC_isrec(x->ty) && x->ty->kind == y->ty->kind && x->ty->quals == y->ty->quals ? x->ty->rec == y->ty->rec || RCC_samerec(x->ty->rec, y->ty->rec, 1) : RCC_same(x->ty, y->ty, 1))) { x = x->next; y = y->next; }
    a->busy = 0;
    return !x && !y;
}

/* Compatible types, ignoring top-level qualifiers unless q is set. */
static int RCC_same(const RCC_Type *a, const RCC_Type *b, int q) {
    RCC_Field *x, *y;
    if (a == b) return 1;
    if (a->kind != b->kind || (q && a->quals != b->quals)) return 0;
    switch (a->kind) {
    case RCC_PTR: return a->isenum == b->isenum && RCC_same(a->base, b->base, 1);
    case RCC_ARRAY: return RCC_same(a->base, b->base, q) && (a->len == b->len || a->len < 0 || b->len < 0);
    case RCC_STRUCT: case RCC_UNION: return a->rec == b->rec || (a->rec->open && RCC_samerec(a->rec, b->rec, 0));
    case RCC_FUNC:
        if (!RCC_same(a->base, b->base, 0)) return 0;
        if (a->oldstyle || b->oldstyle) return 1;
        for (x = a->params, y = b->params; x && y; x = x->next, y = y->next)
            if (!RCC_same(x->ty, y->ty, 0)) return 0;
        return !x && !y && a->variadic == b->variadic;
    default: return a->bits == b->bits;
    }
}

static RCC_Type *RCC_bitint(RCC_State *S, int64_t bits, int uns, uint32_t loc) {
    RCC_Type *t;
    if (bits < 2 - uns || bits > 64) RCC_error(S, loc, "_BitInt has a width from %d to 64", 2 - uns);
    t = RCC_newtype(S, (bits <= 8 ? RCC_SCHAR : bits <= 16 ? RCC_SHORT : bits <= 32 ? RCC_INT : RCC_LLONG) + uns, NULL);
    t->bits = (uint8_t)bits;
    return t;
}

/* The ordinary type that arithmetic on a _BitInt is done in. */
static RCC_Type *RCC_bitbase(RCC_State *S, const RCC_Type *t) { return &S->types[(t->bits > 32 ? RCC_LLONG : RCC_INT) + RCC_isunsigned(S, t)]; }

/* The IR type used to load, store and pass a scalar. */
static int RCC_memty(RCC_State *S, const RCC_Type *t) {
    int u = RCC_isunsigned(S, t);
    if (t->kind == RCC_FLOAT) return RCC_F32;
    if (t->kind == RCC_DOUBLE || (t->kind == RCC_LDOUBLE && S->ld64)) return RCC_F64;
    if (t->kind == RCC_LDOUBLE) return RCC_LD;
    switch (RCC_sizeof(S, t)) {
    case 1: return u ? RCC_U8 : RCC_I8;
    case 2: return u ? RCC_U16 : RCC_I16;
    case 4: return RCC_I32;
    default: return RCC_I64;
    }
}

static int RCC_irty(RCC_State *S, const RCC_Type *t) { return RCC_valty(RCC_memty(S, t)); }

static RCC_Field *RCC_member(RCC_Rec *r, const RCC_Sym *name, int64_t *off) {
    RCC_Field *f, *g;
    for (f = r->fields; f; f = f->next) {
        if (f->name == name) { *off += f->off; return f; }
        if (!f->name && RCC_isrec(f->ty) && (g = RCC_member(f->ty->rec, name, off)) != NULL) { *off += f->off; return g; }
    }
    return NULL;
}

static void RCC_layout(RCC_State *S, RCC_Type *t, int packed, int align) {
    RCC_Rec *r = t->rec;
    RCC_Field *f;
    int64_t off = r->size, max = off; /* bytes; a class in C++ starts with its bases */
    int64_t bit = 0;            /* bit position, for bit-fields */
    int msunit = 0, isun = t->kind == RCC_UNION;
    if (!r->align) r->align = 1;
    for (f = r->fields; f; f = f->next) {
        int64_t sz = RCC_sizeof(S, f->ty);
        int al = RCC_alignof(S, f->ty);
        if (packed && !f->ty->align) al = 1;
        if (S->pack && al > S->pack) al = S->pack;
        if (isun) { off = 0; bit = 0; msunit = 0; }
        if (f->bitw >= 0 && S->ms_bitfields) {
            if (!f->bitw) { msunit = 0; continue; }
            if (msunit != sz || bit + f->bitw > sz * 8) {
                off = RCC_ALIGN(off, (int64_t)al);
                f->off = off;
                off += sz;
                bit = 0;
                msunit = (int)sz;
            } else {
                f->off = off - sz;
            }
            f->bitpos = (int)bit;
            bit += f->bitw;
        } else if (f->bitw >= 0) {
            bit += off * 8;
            if (!f->bitw) {
                bit = RCC_ALIGN(bit, sz * 8);
            } else {
                if (!packed && bit / (sz * 8) != (bit + f->bitw - 1) / (sz * 8)) bit = RCC_ALIGN(bit, (int64_t)al * 8);
                f->off = bit / (sz * 8) * sz;
                f->bitpos = (int)(bit - f->off * 8);
                while (f->bitpos + f->bitw > sz * 8) { f->off++; f->bitpos -= 8; } /* packed */
                bit += f->bitw;
                if (!f->name) al = 1;
            }
            off = bit / 8;
            bit %= 8;
            if (!f->bitw) al = 1;
        } else {
            if (bit && !S->ms_bitfields) { off++; bit = 0; }
            if (S->ms_bitfields) { bit = 0; msunit = 0; }
            RCC_EXT_OVERLAP(S, t, f, off, sz)
            off = RCC_ALIGN(off, (int64_t)al);
            off = RCC_EXT_PLACE(S, t, f, off, al);
            f->off = off;
            off += sz;
        }
        if (al > r->align) r->align = al;
        if (off + (bit && !S->ms_bitfields) > max) max = off + (bit && !S->ms_bitfields);
    }
    if (align > r->align) r->align = align;
    RCC_EXT_LAID(S, t, max)
    r->size = RCC_ALIGN(max, (int64_t)r->align);
    r->complete = 1;
}

/* ---- calling conventions ---- */

typedef struct {
    int n;                                /* register pieces */
    struct { int reg, ty, off; } p[4];
    int stack;                            /* stack offset, or -1 */
    int ref;                              /* passed as a pointer to a copy */
} RCC_Pass;
typedef struct { int gp, fp, stk; } RCC_PassState;

/* Classifies one eightbyte of a struct for System V: 0 none, 1 SSE, 2 integer,
   3 memory. */
static int RCC_sysv_class(RCC_State *S, const RCC_Type *t, int64_t base, int64_t lo) {
    RCC_Field *f;
    int64_t i, sz = RCC_sizeof(S, t);
    int c = 0, k;
    if (base >= lo + 8 || base + sz <= lo) return 0;
    if (RCC_EXT_VECTY(S, t)) return 1;
    if (t->kind == RCC_ARRAY) {
        for (i = 0; i < t->len; i++) {
            k = RCC_sysv_class(S, t->base, base + i * RCC_sizeof(S, t->base), lo);
            if (k > c) c = k;
        }
        return c;
    }
    if (RCC_isrec(t)) {
        for (f = t->rec->fields; f; f = f->next) {
            if (f->bitw >= 0) {
                int64_t b = (base + f->off) * 8 + f->bitpos;
                k = f->bitw && b < (lo + 8) * 8 && b + f->bitw > lo * 8 ? 2 : 0;
            } else {
                k = RCC_sysv_class(S, f->ty, base + f->off, lo);
            }
            if (k > c) c = k;
        }
        return c;
    }
    if (base % RCC_alignof(S, t) || t->kind == RCC_LDOUBLE) return 3;
    return RCC_isflo(t) ? 1 : 2;
}

/* The number of floating-point numbers or vectors in t if there is nothing else in it, and they all
   have the same type; or -1. AArch64 calls this a homogeneous aggregate. */
static int RCC_hfa(RCC_State *S, const RCC_Type *t, int *ty) {
    RCC_Field *f;
    int n = 0, k = RCC_EXT_VECTY(S, t);
    if (k || RCC_isflo(t)) {
        if (!k) k = RCC_memty(S, t);
        if (*ty && *ty != k) return -1;
        *ty = k;
        return 1;
    }
    if (t->kind == RCC_ARRAY) {
        k = RCC_hfa(S, t->base, ty);
        return k < 0 || t->len < 0 || t->len > 4 ? -1 : k * (int)t->len;
    }
    if (!RCC_isrec(t)) return -1;
    for (f = t->rec->fields; f; f = f->next) {
        if (f->bitw >= 0 || (k = RCC_hfa(S, f->ty, ty)) < 0) return -1;
        n = t->kind == RCC_UNION ? (k > n ? k : n) : n + k;
    }
    return n;
}

static void RCC_piece(RCC_Pass *p, int reg, int ty, int off) {
    p->p[p->n].reg = reg;
    p->p[p->n].ty = ty;
    p->p[p->n++].off = off;
}

static void RCC_onstack(RCC_PassState *s, RCC_Pass *p, int64_t size, int align) {
    s->stk = RCC_ALIGN(s->stk, align);
    p->stack = s->stk;
    s->stk += (int)size;
}

/* AArch64 ignores an alignment that was requested for a whole struct. */
static int RCC_argalign(RCC_State *S, const RCC_Type *t) {
    RCC_Field *f;
    int al = 1, k;
    if (S->arch == RCC_X64) return RCC_alignof(S, t);
    while (t->kind == RCC_ARRAY && !RCC_EXT_VECTY(S, t)) t = t->base;
    if (RCC_EXT_VECTY(S, t)) return RCC_alignof(S, t);
    if (!RCC_isrec(t)) return RCC_alignof(S, t);
    for (f = t->rec->fields; f; f = f->next) if ((k = RCC_argalign(S, f->ty)) > al) al = k;
    return al > 16 ? 16 : al;
}

/* Decides how one argument travels. dots: it matches "..." in the prototype. */
static void RCC_pass(RCC_State *S, const RCC_Type *t, int dots, RCC_PassState *s, RCC_Pass *p) {
    static const uint8_t sysv[] = {7, 6, 2, 1, 8, 9}, win[] = {1, 2, 8, 9};
    int64_t sz = RCC_sizeof(S, t);
    int rec = RCC_isrec(t), al = RCC_argalign(S, t), n = 0, k, i, ty = 0;
    int mt = rec ? 0 : RCC_memty(S, t);
    memset(p, 0, sizeof *p);
    p->stack = -1;
    if (rec && t->rec->byref) { p->ref = 1; rec = 0; mt = RCC_I64; sz = al = 8; dots = 0; }
    if (S->arch == RCC_X64 && S->os == RCC_WINDOWS) {
        int pos = s->gp++;
        if ((rec && sz != 1 && sz != 2 && sz != 4 && sz != 8) || mt == RCC_LD) { p->ref = 1; mt = RCC_I64; }
        else if (rec) mt = sz == 8 ? RCC_I64 : sz == 4 ? RCC_I32 : sz == 2 ? RCC_U16 : RCC_U8;
        if (pos >= 4) { p->stack = 32 + (pos - 4) * 8; s->stk = p->stack + 8; return; }
        if (RCC_isfp(mt)) {
            RCC_piece(p, 32 + pos, mt, 0);
            if (dots) RCC_piece(p, win[pos], RCC_I64, 0); /* variadic: also in the integer register */
        } else {
            RCC_piece(p, win[pos], mt, 0);
        }
        return;
    }
    if (S->arch == RCC_X64) {
        if (mt == RCC_LD) { RCC_onstack(s, p, 16, 16); return; }
        if (rec) {
            int c[2] = {0, 0}, g = 0, f = 0;
            if (!sz) return;
            if (sz == 16 && RCC_hfa(S, t, &ty) == 1 && ty == RCC_V128) {
                if (s->fp < 8) RCC_piece(p, 32 + s->fp++, ty, 0);
                else RCC_onstack(s, p, 16, 16);
                return;
            }
            for (i = 0; i * 8 < sz && sz <= 16; i++) {
                c[i] = RCC_sysv_class(S, t, 0, i * 8);
                if (c[i] == 1) f++; else if (c[i]) g++; /* nothing but padding takes no register */
            }
            if (sz > 16 || c[0] == 3 || c[1] == 3 || s->gp + g > 6 || s->fp + f > 8) {
                RCC_onstack(s, p, RCC_ALIGN(sz, (int64_t)8), al > 8 ? al : 8);
                return;
            }
            for (i = 0; i * 8 < sz; i++) {
                k = sz - i * 8 > 4 ? 1 : 0;
                if (c[i] == 1) RCC_piece(p, 32 + s->fp++, k ? RCC_F64 : RCC_F32, i * 8);
                else if (c[i]) RCC_piece(p, sysv[s->gp++], RCC_I64, i * 8);
            }
            return;
        }
        if (RCC_isfp(mt)) {
            if (s->fp < 8) RCC_piece(p, 32 + s->fp++, mt, 0);
            else RCC_onstack(s, p, 8, 8);
        } else if (s->gp < 6) {
            RCC_piece(p, sysv[s->gp++], mt, 0);
        } else {
            RCC_onstack(s, p, 8, 8);
        }
        return;
    }
    /* AArch64: AAPCS64, or Apple's variant */
    if (S->os == RCC_MACOS && dots) {
        if (rec && sz > 16) { p->ref = 1; sz = 8; al = 8; }
        RCC_onstack(s, p, RCC_ALIGN(sz, (int64_t)8), al > 8 ? al : 8);
        return;
    }
    if (rec) {
        n = RCC_hfa(S, t, &ty);
        if (n > 0 && n <= 4) {
            k = ty == RCC_F32 ? 4 : ty == RCC_F64 ? 8 : 16;
            if (s->fp + n <= 8) { for (i = 0; i < n; i++) RCC_piece(p, 32 + s->fp++, ty, i * k); return; }
            s->fp = 8;
        } else if (sz > 16) {
            p->ref = 1;
            mt = RCC_I64;
            sz = al = 8;
        } else {
            n = (int)(sz + 7) / 8;
            if (!n || (S->os == RCC_MACOS && !RCC_sysv_class(S, t, 0, 0) && !RCC_sysv_class(S, t, 0, 8))) return;
            if (al == 16 && S->os != RCC_MACOS) s->gp = RCC_ALIGN(s->gp, 2);
            if (s->gp + n <= 8) { for (i = 0; i < n; i++) RCC_piece(p, s->gp++, RCC_I64, i * 8); return; }
            s->gp = 8;
        }
        if (!p->ref) {
            if (S->os == RCC_MACOS && n > 0 && ty) RCC_onstack(s, p, sz, al);
            else RCC_onstack(s, p, RCC_ALIGN(sz, (int64_t)8), al > 8 ? 16 : 8);
            return;
        }
    }
    if (RCC_isfp(mt) ? s->fp < 8 : s->gp < 8) {
        RCC_piece(p, RCC_isfp(mt) ? 32 + s->fp++ : s->gp++, mt, 0);
        return;
    }
    if (S->os == RCC_MACOS) RCC_onstack(s, p, sz, al);
    else RCC_onstack(s, p, sz > 8 ? sz : 8, al > 8 ? al : 8);
}

/* How a value of type t is returned; ref means through a hidden pointer. */
static void RCC_passret(RCC_State *S, const RCC_Type *t, RCC_Pass *p) {
    RCC_PassState s = {0, 0, 0};
    int i, g = 0, f = 0, x64 = S->arch == RCC_X64, mt;
    if (!RCC_isrec(t)) {
        memset(p, 0, sizeof *p);
        p->stack = -1;
        if (t->kind == RCC_VOID) return;
        mt = RCC_memty(S, t);
        if (mt == RCC_LD && S->os == RCC_WINDOWS) { p->ref = 1; return; }
        if (mt == RCC_LD && x64) { RCC_piece(p, -2, mt, 0); return; } /* st(0) */
        RCC_piece(p, RCC_isfp(mt) ? 32 : 0, mt, 0);
        return;
    }
    if (t->rec->byref) { memset(p, 0, sizeof *p); p->stack = -1; p->ref = 1; return; }
    if (S->os == RCC_WINDOWS && RCC_EXT_VECTY(S, t) == RCC_V128) { memset(p, 0, sizeof *p); p->stack = -1; RCC_piece(p, 32, RCC_V128, 0); return; }
    mt = 0;
    if (x64 && S->os != RCC_WINDOWS && RCC_hfa(S, t, &mt) == 1 + t->cplx && mt == RCC_LD) { /* only a long double inside, or a complex one */
        memset(p, 0, sizeof *p);
        p->stack = -1;
        RCC_piece(p, -2, mt, 0);
        if (t->cplx) RCC_piece(p, -2, mt, 16);
        return;
    }
    RCC_pass(S, t, 0, &s, p);
    if (p->stack >= 0) { p->ref = 1; p->n = 0; }
    if (p->ref) { p->n = 0; return; }
    for (i = 0; i < p->n; i++) { /* argument registers become return registers */
        if (p->p[i].reg >= 32) p->p[i].reg = 32 + f++;
        else p->p[i].reg = x64 ? (g++ ? 2 : 0) : g++;
    }
}

/* The register that carries the hidden result pointer; -1 if it is simply the
   first argument. */
static int RCC_sretreg(RCC_State *S) { return S->arch == RCC_ARM64 ? 8 : -1; }
