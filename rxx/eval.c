/* Constant evaluation: an interpreter for the IR.

   Expressions and constexpr functions are compiled as usual, and the result is
   run here before any optimization. A pointer is a 64-bit number whose top 14
   bits are a mark that no ordinary value has, followed by the number of the
   object (18 bits) and the offset in it (32 bits, biased). Addresses can
   therefore be stored, compared and added to like other numbers, and are found
   again in the result. Objects are symbols of the program, or stack slots. */


typedef struct RCC_CFrame {
    struct RCC_CFrame *up;
    RCC_Func *f;
    RCC_Val *v;     /* the value of each instruction */
    char *mem;
    int base;       /* number of the first slot's object */
} RCC_CFrame;


#define RCC_PTAG ((uint64_t)0x1ffd << 50)
#define RCC_PBIAS 0x20000000
#define RCC_PSYM 0x20000 /* objects from here on are link symbols */
#define RCC_PHEAP 0x18000 /* ... and between them, those that "new" has made */
static int RCC_xisaddr(int64_t v) { return (uint64_t)v >> 50 == 0x1ffd; }
static int RCC_xpobj(int64_t v) { return (int)((uint64_t)v >> 31 & 0x7ffff); }
static int64_t RCC_xpoff(int64_t v) { return (int64_t)((uint64_t)v & 0x7fffffffu) - RCC_PBIAS; }
static int64_t RCC_xmkaddr(int obj, int64_t off) { return (int64_t)(RCC_PTAG | (uint64_t)obj << 31 | ((uint64_t)(off + RCC_PBIAS) & 0x7fffffffu)); }

static void RCC_xcfail(RCC_State *S, const char *why) {
    if (!S->x->why) S->x->why = why;
    longjmp(*S->x->cerr, 1);
}

static int64_t RCC_xsymadr(RCC_State *S, int sym, int64_t off) {
    if (sym > 0x7ffff - RCC_PSYM) RCC_error(S, S->tok.loc, "too many symbols for constant expressions");
    return RCC_xmkaddr(RCC_PSYM + sym, off);
}

/* ---- memory ---- */

static int RCC_xconstvarok(RCC_State *S, RCC_Decl *d) { /* does d have a value that is known here? */
    if (d->kind == RCC_D_LOCAL) return d->cbuf != NULL;
    if (d->kind != RCC_D_VAR || d->tls || !(d->cexpr || d->ty->ref || (RCC_xcv(d->ty) & 3) == RCC_CONST)) return 0;
    if (!d->cstate && d->btok) {
        if (d->cexpr || d->ty->ref || (S->x->c.sc && RCC_xcv(d->ty) & RCC_CONST)) RCC_xstaticvar(S, d);
    }
    return d->cstate == 2 && d->cbuf;
}

/* Is p the address of something that is only known by a reference to it? */
static int RCC_xisunk(RCC_State *S, int64_t p) { return RCC_xisaddr(p) && RCC_xpobj(p) < S->x->nobj && S->x->obj[RCC_xpobj(p)].ok == 2; }

/* The n bytes at address p. wr: they will be changed. */
static char *RCC_xcmem(RCC_State *S, int64_t p, int64_t n, int wr) {
    struct RCC_XState *x = S->x;
    int64_t off, size;
    int o;
    char *m;
    if (!RCC_xisaddr(p)) RCC_xcfail(S, "invalid pointer");
    o = RCC_xpobj(p);
    off = RCC_xpoff(p);
    if (o >= RCC_PSYM) {
        RCC_LSym *y = &S->lsym[o - RCC_PSYM];
        RCC_Decl *d = y->decl;
        if (d) {
            if (d->kind == RCC_D_FUNC) RCC_xcfail(S, "a function is not data");
            if (d->sp >= RCC_SP_THUNK) RCC_xcfail(S, "a virtual call is not constant");
            size = d->ty->ref ? 8 : RCC_sizeof(S, d->ty);
            if (d->cstate == 1 || (d->temp && d->cstate == 3)) {
                if (!d->cmem) d->cmem = RCC_alloc(S, &S->perm, (size_t)size + 8);
                m = d->cmem;
            } else {
                if (wr) RCC_xcfail(S, "a variable is modified");
                if (!RCC_xconstvarok(S, d)) RCC_xcfail(S, RCC_fmt(S, "the value of '%s' is not constant", d->name ? d->name->name : "variable"));
                m = d->cbuf;
            }
        } else {
            if (y->sec <= 0 || wr) RCC_xcfail(S, "unknown object");
            size = (int64_t)(S->sec[y->sec].d.n - y->val);
            m = S->sec[y->sec].d.p + y->val;
        }
    } else if (o >= RCC_PHEAP) {
        o -= RCC_PHEAP;
        if (o >= x->nheap || !x->heap[o].p) RCC_xcfail(S, "a pointer to memory that was freed");
        size = x->heap[o].size;
        m = x->heap[o].p;
    } else {
        if (o >= x->nobj) RCC_xcfail(S, "a pointer to an object that no longer exists");
        size = x->obj[o].size;
        m = x->obj[o].p;
        if (x->obj[o].ok) RCC_xcfail(S, "the value of a local variable is not constant");
    }
    if (off < 0 || off + n > size) RCC_xcfail(S, "access outside of an object");
    return m + off;
}

/* The entry of a vtable at address p. */
static int RCC_xvtload(RCC_State *S, int64_t p, RCC_Val *v) {
    RCC_Decl *d;
    RCC_VTab *t;
    int64_t off = RCC_xpoff(p);
    if (!RCC_xisaddr(p) || RCC_xpobj(p) < RCC_PSYM) return 0;
    d = S->lsym[RCC_xpobj(p) - RCC_PSYM].decl;
    if (!d || (d->sp != RCC_SP_VTABLE && d->sp != RCC_SP_CVTABLE && d->sp != RCC_SP_VTT)) return 0;
    t = d->sp == RCC_SP_VTT ? RCC_xbuildvtt(S, d->ns->cls) : d->sp == RCC_SP_VTABLE ? RCC_xbuildvt(S, d->ns->cls, 0, d->ns->cls) : RCC_xbuildvt(S, d->ns->cls, d->val, RCC_xclsof(d->alt->ty));
    if (off < 0 || off & 7 || off / 8 >= t->n) RCC_xcfail(S, "access outside of an object");
    if (t->e[off / 8].kind == RCC_VE_NUM) v->i = t->e[off / 8].v;
    else if (t->e[off / 8].kind == RCC_VE_FN) v->i = RCC_xsymadr(S, RCC_link(S, RCC_xventfn(S, &t->e[off / 8])), 0);
    else if (t->e[off / 8].kind == RCC_VE_RTTI) v->i = RCC_xsymadr(S, RCC_link(S, RCC_xtypeinfo(S, d->ns->cls->ty, 0)), 0);
    else v->i = RCC_xsymadr(S, RCC_link(S, t->e[off / 8].d), t->e[off / 8].v);
    return 1;
}

static int64_t RCC_xcalloc(RCC_State *S, int64_t size) {
    struct RCC_XState *x = S->x;
    RCC_Obj *o;
    if (size < 0 || size > 1 << 26 || x->nheap >= RCC_PSYM - RCC_PHEAP) RCC_xcfail(S, "too much memory is allocated");
    RCC_GROW(S, x->heap, x->nheap, x->cheap);
    o = &x->heap[x->nheap];
    o->size = size;
    o->p = RCC_xrealloc(S, NULL, (size_t)o->size + 1);
    memset(o->p, 0, (size_t)o->size);
    return RCC_xmkaddr(RCC_PHEAP + x->nheap++, 0);
}

static void RCC_xcrelease(RCC_State *S, int64_t p) {
    RCC_Obj *o;
    if (!RCC_xisaddr(p) || RCC_xpobj(p) < RCC_PHEAP || RCC_xpobj(p) >= RCC_PSYM || RCC_xpoff(p)) RCC_xcfail(S, "'delete' of something that is not from 'new'");
    RCC_xcmem(S, p, 0, 1);
    o = &S->x->heap[RCC_xpobj(p) - RCC_PHEAP];
    free(o->p);
    o->p = NULL;
}

/* operator new and delete. */
static int RCC_xcheap(RCC_State *S, const RCC_Decl *d, const RCC_Val *a, RCC_Val *r) {
    struct RCC_XState *x = S->x;
    const RCC_Field *p = d->ty->params;
    if (d->sc != x->glob || !p) return 0;
    if (d->name == x->y_new || d->name == x->y_newa) {
        if (p->next && p->next->ty == S->t_voidp) { r->i = a[1].i; return 1; } /* placement */
        if (S->std < 2020) RCC_xcfail(S, "'new' needs -std=c++20 or later");
        r->i = RCC_xcalloc(S, a[0].i);
        return 1;
    }
    if (d->name != x->y_delete && d->name != x->y_deletea) return 0;
    if (!a[0].i || (p->next && p->next->ty == S->t_voidp)) return 1;
    RCC_xcrelease(S, a[0].i);
    return 1;
}

/* The library functions that long double needs on systems where no processor has it. */
static int RCC_xsoftld(const char *n, const RCC_Val *a, RCC_Val *r) {
    static const char full[][16] = {"__addtf3", "__subtf3", "__multf3", "__divtf3", "__eqtf2", "__netf2", "__lttf2", "__letf2", "__gttf2", "__getf2", "__floatsitf", "__floatunsitf",
        "__floatditf", "__floatunditf", "__extendsftf2", "__extenddftf2", "__trunctfsf2", "__trunctfdf2", "__fixtfsi", "__fixunstfsi", "__fixtfdi", "__fixunstfdi"};
    long double x = a[0].l, y = a[1].l;
    size_t i;
    for (i = 0; i < sizeof full / sizeof *full && strcmp(n, full[i]); i++) {}
    switch (i) {
    case 0: r->l = x + y; return 1;
    case 1: r->l = x - y; return 1;
    case 2: r->l = x * y; return 1;
    case 3: if (y == 0) return 0; r->l = x / y; return 1;
    case 4: case 5: r->i = !(x == y); return 1;
    case 6: case 7: r->i = x < y ? -1 : x == y ? 0 : 1; return 1;
    case 8: case 9: r->i = x > y ? 1 : x == y ? 0 : -1; return 1;
    case 10: r->l = (long double)(int32_t)a[0].i; return 1;
    case 11: r->l = (long double)(uint32_t)a[0].i; return 1;
    case 12: r->l = (long double)a[0].i; return 1;
    case 13: r->l = (long double)(uint64_t)a[0].i; return 1;
    case 14: r->l = (long double)a[0].f; return 1;
    case 15: r->l = (long double)a[0].d; return 1;
    case 16: r->f = (float)x; return 1;
    case 17: r->d = (double)x; return 1;
    case 18: if (!(x > -2147483649.0L && x < 2147483648.0L)) return 0; r->i = (int32_t)x; return 1;
    case 19: if (!(x > -1 && x < 4294967296.0L)) return 0; r->i = (int32_t)(uint32_t)x; return 1;
    case 20: if (!(x >= -9223372036854775808.0L && x < 9223372036854775808.0L)) return 0; r->i = (int64_t)x; return 1;
    case 21: if (!(x > -1 && x < 18446744073709551616.0L)) return 0; r->i = (int64_t)(uint64_t)x; return 1;
    }
    return 0;
}

/* The long double at b, which is in the format of the target: the opposite of RCC_ldbytes. */
static long double RCC_xldvalue(RCC_State *S, const uint8_t *b) {
    uint64_t lo = RCC_rd((const char *)b, 8), hi = RCC_rd((const char *)b + 8, S->arch == RCC_X64 ? 2 : 8);
    int top = (int)(S->arch == RCC_X64 ? hi : hi >> 48), e = (top & 0x7fff) - 16383;
    long double f, two64 = 18446744073709551616.0L, zero = 0;
    if (S->arch == RCC_X64) { f = (long double)lo / 9223372036854775808.0L; hi = lo << 1; lo = 0; }
    else { hi &= ((uint64_t)1 << 48) - 1; f = 1 + ((long double)hi + (long double)lo / two64) / 281474976710656.0L; }
    if (e == 16384) f = hi | lo ? zero / zero : 1 / zero;
    else if (e == -16383) f = 0;
    else {
        for (; e >= 64; e -= 64) f *= two64;
        for (; e <= -64; e += 64) f /= two64;
        for (; e > 0; e--) f *= 2;
        for (; e < 0; e++) f /= 2;
    }
    return top & 0x8000 ? -f : f;
}

static RCC_Val RCC_xldval(RCC_State *S, int mt, int64_t p) {
    static const uint8_t size[] = {0, 1, 1, 2, 2, 4, 4, 8, 4, 8, 16, 16};
    RCC_Val v;
    const char *m;
    int8_t a; uint8_t b; int16_t c; uint16_t d; int32_t e;
    memset(&v, 0, sizeof v);
    if (mt == RCC_I64 && RCC_xvtload(S, p, &v)) return v;
    m = RCC_xcmem(S, p, mt == RCC_LD ? S->ldsize : size[mt], 0);
    switch (mt) {
    case RCC_I8: memcpy(&a, m, 1); v.i = a; break;
    case RCC_U8: memcpy(&b, m, 1); v.i = b; break;
    case RCC_I16: memcpy(&c, m, 2); v.i = c; break;
    case RCC_U16: memcpy(&d, m, 2); v.i = d; break;
    case RCC_I32: case RCC_U32: memcpy(&e, m, 4); v.i = e; break;
    case RCC_I64: case RCC_F64: memcpy(&v.i, m, 8); break;
    case RCC_F32: memcpy(&v.f, m, 4); break;
    case RCC_LD: v.l = RCC_xldvalue(S, (const uint8_t *)m); break;
    case RCC_V128: memcpy(v.v, m, 16); break;
    }
    return v;
}

static void RCC_xstval(RCC_State *S, int mt, int64_t p, RCC_Val v) {
    static const uint8_t size[] = {0, 1, 1, 2, 2, 4, 4, 8, 4, 8, 16, 16};
    char *m = RCC_xcmem(S, p, size[mt], 1);
    int32_t e = (int32_t)v.i;
    int16_t c = (int16_t)v.i;
    char a = (char)v.i;
    switch (size[mt]) {
    case 1: *m = a; break;
    case 2: memcpy(m, &c, 2); break;
    case 4: if (mt == RCC_F32) memcpy(m, &v.f, 4); else memcpy(m, &e, 4); break;
    case 8: memcpy(m, &v.i, 8); break;
    default: if (mt == RCC_V128) memcpy(m, v.v, 16); else RCC_ldbytes(S, v.l, (uint8_t *)m); break;
    }
}

/* ---- overflow ---- */

/* Is the result of op on values of type ty out of range? how: 1 unsigned, 2 signed, 3 signed before C++20. */
static int RCC_xwraps(int op, int ty, int64_t x, int64_t y, int how) {
    int bits = ty == RCC_I32 ? 32 : 64;
    int64_t max = ty == RCC_I32 ? INT32_MAX : INT64_MAX, min = -max - 1;
    if (ty == RCC_I32) x = (int32_t)x, y = (int32_t)y;
    if (op == RCC_SHL || op == RCC_SHR || op == RCC_SAR) {
        if (y < 0 || y >= bits) return 1;
        return how == 3 && op == RCC_SHL && (x < 0 || (y && (uint64_t)x >> (bits - y)));
    }
    if (how == 1) return 0;
    switch (op) {
    case RCC_ADD: return y > 0 ? x > max - y : x < min - y;
    case RCC_SUB: return y > 0 ? x < min + y : x > max + y;
    case RCC_MUL:
        if (!x || !y) return 0;
        if (x == -1) return y == min;
        if (y == -1) return x == min;
        return x > 0 ? y > max / x || y < min / x : y > 0 ? x < min / y : x < max / y;
    case RCC_DIVS: case RCC_REMS: return y == -1 && x == min;
    case RCC_NEG: return x == min;
    }
    return 0;
}

/* How RCC_xwraps() should look at op with a result of type t; 0: not at all. */
static int RCC_xhowwraps(RCC_State *S, int op, const RCC_Type *t) {
    if (!(op == RCC_ADD || op == RCC_SUB || op == RCC_MUL || op == RCC_DIVS || op == RCC_REMS || op == RCC_NEG || op == RCC_SHL || op == RCC_SHR || op == RCC_SAR) || !RCC_xisint(t) || t->bits) return 0;
    return RCC_isunsigned(S, t) ? 1 : S->std < 2020 ? 3 : 2;
}

static int RCC_xoverflows(RCC_State *S, int op, const RCC_Type *t, int64_t x, int64_t y) {
    int how = RCC_xhowwraps(S, op, t);
    return how && RCC_xwraps(op, RCC_irty(S, t), x, y, how);
}

static int RCC_xcheckedbin(RCC_State *S, const RCC_Node *n, int op, int ty, int a, int b) {
    RCC_Ins t;
    int how = RCC_xhowwraps(S, op, n->ty);
    if (!how || (how == 1 && op < RCC_SHL)) return RCC_bin(S, op, ty, a, b);
    memset(&t, 0, sizeof t);
    t.op = (uint8_t)op;
    t.ty = (uint8_t)ty;
    t.a = a;
    t.b = b;
    t.fl = (uint8_t)how;
    return RCC_raw(S, &t);
}

/* ---- running a function ---- */

static RCC_Val RCC_xcval(RCC_State *S, RCC_CFrame *k, int v) {
    RCC_Ins *i = &k->f->ins[v];
    RCC_Val r;
    switch (i->op) {
    case RCC_ICONST: memset(&r, 0, sizeof r); r.i = i->imm; return r;
    case RCC_FCONST:
        memset(&r, 0, sizeof r);
        if (i->ty == RCC_F32) { union { float f; int32_t i; } a; a.i = (int32_t)i->imm; r.f = a.f; }
        else if (i->ty == RCC_F64) r.i = i->imm;
        else if (i->a) r.l = RCC_xldvalue(S, (const uint8_t *)S->sec[S->lsym[i->a].sec].d.p + S->lsym[i->a].val);
        else r.l = 0;
        return r;
    case RCC_ADDR: memset(&r, 0, sizeof r); r.i = RCC_xsymadr(S, i->a, i->imm); return r;
    case RCC_SLOT: memset(&r, 0, sizeof r); r.i = RCC_xmkaddr(k->base + i->a, i->imm); return r;
    case RCC_OUTARG: memset(&r, 0, sizeof r); r.i = RCC_xmkaddr(k->base, i->imm); return r;
    }
    return k->v[v];
}

/* The IR of d, if it may be evaluated. */
static RCC_Func *RCC_xcfn(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *p = d->prim ? d->prim : d;
    if (d->cfn) return d->cfn;
    if (d->sp == RCC_SP_RUNTIME) RCC_xcfail(S, d->name && !strcmp(d->name->name, "__cxa_allocate_exception") ? "an exception is thrown" : RCC_fmt(S, "%s is called", d->name ? d->name->name : "a runtime function"));
    if (d->sp == RCC_SP_THUNK) p = d->alt->prim ? d->alt->prim : d->alt;
    if (d->autoret) RCC_xneedret(S, d);
    RCC_xattachoml(S, p);
    if (!p->cexpr && !p->implicit && !p->dflt && !p->lam && d->sp != RCC_SP_INVOKER) RCC_xcfail(S, RCC_fmt(S, "'%s' is not constexpr", RCC_xdeclstr(S, p)));
    if (!RCC_xfindbody(S, p)) RCC_xcfail(S, RCC_fmt(S, "'%s' is not defined", RCC_xdeclstr(S, p)));
    if (d->prim && d->sp != RCC_SP_THUNK) { d->elems = p->elems; d->nelem = p->nelem; if (d->variant == 2) d->parms->next->next = p->parms->next; else d->parms = p->parms; d->ns = p->ns; }
    { RCC_Func *f; int n = S->x->nelt; S->x->evalc = 1; f = RCC_xcompile(S, d); d->cfn = f; d->eltwise = n != S->x->nelt; return f; }
}

static int RCC_xclibcall(RCC_State *S, const char *n, const RCC_Val *a, RCC_Val *r) { /* functions of the C library that are known */
    int64_t c = a[2].i, k;
    char *p, *q;
    if (!strcmp(n, "memcpy") || !strcmp(n, "memmove")) {
        if (c) { p = RCC_xcmem(S, a[0].i, c, 1); q = RCC_xcmem(S, a[1].i, c, 0); memmove(p, q, (size_t)c); }
        r->i = a[0].i;
    } else if (!strcmp(n, "memset")) {
        if (c) memset(RCC_xcmem(S, a[0].i, c, 1), (int)a[1].i, (size_t)c);
        r->i = a[0].i;
    } else if (!strcmp(n, "memcmp")) {
        r->i = 0;
        for (k = 0; k < c && !r->i; k++) r->i = (int)(uint8_t)*RCC_xcmem(S, a[0].i + k, 1, 0) - (int)(uint8_t)*RCC_xcmem(S, a[1].i + k, 1, 0);
    } else if (!strcmp(n, "strlen")) {
        for (k = 0; *RCC_xcmem(S, a[0].i + k, 1, 0); k++) {}
        r->i = k;
    } else if (!strcmp(n, "strcmp")) {
        for (k = 0;; k++) {
            uint8_t x = (uint8_t)*RCC_xcmem(S, a[0].i + k, 1, 0), y = (uint8_t)*RCC_xcmem(S, a[1].i + k, 1, 0);
            r->i = (int)x - (int)y;
            if (x != y || !x) break;
        }
    } else if (!strcmp(n, "memchr")) {
        r->i = 0;
        for (k = 0; k < c; k++) if (*RCC_xcmem(S, a[0].i + k, 1, 0) == (char)a[1].i) { r->i = a[0].i + k; break; }
    } else return 0;
    return 1;
}


/* ---- the runtime library ---- */

/* Where the parts of class b of an object of class l are, looking in its part c
   at off. pub: only by way of public bases. Returns how many there are. */
static int RCC_xparts(const RCC_Cls *l, const RCC_Cls *c, int64_t off, const RCC_Cls *b, int pub, int64_t *v, int n) {
    int i;
    if (c == b) {
        for (i = 0; i < n && v[i] != off; i++) {}
        if (i == n && n < 32) v[n++] = off;
        return n;
    }
    for (i = 0; i < c->nbase; i++) {
        const RCC_Cls *d = RCC_xclsof(c->base[i].ty);
        if (!pub || !c->base[i].acc) n = RCC_xparts(l, d, c->base[i].virt ? RCC_xvbof(l, d) : off + c->base[i].off, b, pub, v, n);
    }
    return n;
}

static int RCC_xamong(const int64_t *v, int n, int64_t off) { while (n--) if (v[n] == off) return 1; return 0; }

static RCC_Type *RCC_xtiof(RCC_State *S, int64_t p) { /* the type that a std::type_info describes */
    const RCC_Decl *d = RCC_xisaddr(p) && RCC_xpobj(p) >= RCC_PSYM ? S->lsym[RCC_xpobj(p) - RCC_PSYM].decl : NULL;
    if (!d || d->sp != RCC_SP_TYPEINFO) RCC_xcfail(S, "an unknown type is asked for");
    return d->under;
}

static int64_t RCC_xcdyncast(RCC_State *S, int64_t p, const RCC_Cls *from, const RCC_Cls *to) {
    int64_t vt, off, v[32], w[32], r = 0;
    RCC_Val t;
    const RCC_Cls *l;
    int i, n, hit = 0;
    vt = RCC_xldval(S, RCC_I64, p).i;
    if (!RCC_xvtload(S, vt - 16, &t)) RCC_xcfail(S, "the type of an object is not known");
    off = -t.i;
    l = S->lsym[RCC_xpobj(vt) - RCC_PSYM].decl->ns->cls;
    n = RCC_xparts(l, l, 0, to, 0, v, 0);
    for (i = 0; i < n; i++) if (RCC_xamong(w, RCC_xparts(l, to, v[i], from, 1, w, 0), off)) { hit++; r = v[i]; }
    if (!hit && n == 1 && RCC_xamong(w, RCC_xparts(l, l, 0, from, 1, w, 0), off) && RCC_xparts(l, l, 0, to, 1, w, 0)) { hit = 1; r = v[0]; }
    return hit == 1 ? p - off + r : 0;
}

/* Does a handler for the type h take the exception e? Then e->adj is what it gets. */
static int RCC_xtakes(RCC_State *S, RCC_Exc *e, RCC_Type *h) {
    RCC_Type *t = e->ty, *a, *b;
    int64_t v[32];
    RCC_Path w;
    int ptr = RCC_xisptr(t);
    e->adj = ptr ? RCC_xldval(S, RCC_I64, e->p).i : e->p;
    if (!h || t == h) return 1;
    if (RCC_xisclass(t) && RCC_xisclass(h)) {
        const RCC_Cls *c = RCC_xclsof(t);
        if (RCC_xparts(c, c, 0, RCC_xclsof(h), 0, v, 0) != 1 || !RCC_xparts(c, c, 0, RCC_xclsof(h), 1, v, 0)) return 0;
        e->adj += v[0];
        return 1;
    }
    if (!RCC_xisptr(h)) return 0;
    if (t->xk == RCC_XK_NULLPTR) { e->adj = 0; return 1; }
    if (!ptr) return 0;
    a = t->base;
    b = h->base;
    if (RCC_xqualconv(S, a, b)) return 1;
    if (RCC_xcv(a) & ~RCC_xcv(b)) return 0;
    if (b->kind == RCC_VOID) return a->kind != RCC_FUNC;
    if (!RCC_xisclass(a) || !RCC_xisclass(b) || RCC_xbase(S, a, b, &w) != 1 || !RCC_xpublic(RCC_xclsof(a), RCC_xclsof(b))) return 0;
    if (w.virt) RCC_xcfail(S, "a pointer to a virtual base is caught");
    if (e->adj) e->adj += w.off;
    return 1;
}

static RCC_Exc *RCC_xnewexc(RCC_State *S, int64_t p) {
    static const RCC_Exc none = {0};
    struct RCC_XState *x = S->x;
    RCC_Exc *e = RCC_alloc(S, &S->tmp, sizeof *e);
    *e = none;
    e->of = e;
    e->p = p;
    e->id = x->excs ? x->excs->id + 1 : 1;
    e->next = x->excs;
    return x->excs = e;
}

/* The exception with this number, or the first one whose object is at p. */
static RCC_Exc *RCC_xexc(RCC_State *S, int64_t id, int64_t p) {
    RCC_Exc *e = S->x->excs;
    while (e && (id ? e->id != id : e->of != e || e->p != p)) e = e->next;
    if (!e) RCC_xcfail(S, "an unknown exception is used");
    return e;
}

static void RCC_xcunref(RCC_State *S, RCC_Exc *e, int out) {
    RCC_Val regs[64];
    RCC_CRet ret;
    int i;
    if (--e->refs) return;
    if (e->dtor) {
        memset(regs, 0, sizeof regs);
        for (i = 0; i < 64; i++) regs[i].i = e->p; /* the only argument, wherever it goes */
        RCC_xcall1(S, RCC_xcfn(S, S->lsym[RCC_xpobj(e->dtor) - RCC_PSYM].decl), regs, out, 0, &ret);
    }
    RCC_xcrelease(S, e->p);
}

/* The functions of the C++ runtime that are known. */
static int RCC_xcruntime(RCC_State *S, const char *n, const RCC_Val *a, RCC_Val *r, int out) {
    static const char *const names[] = {"__dynamic_cast", "__cxa_allocate_exception", "__cxa_throw", "__cxa_rethrow", "_Unwind_Resume", "__cxa_begin_catch", "__cxa_get_exception_ptr",
        "__cxa_end_catch", "__cxa_free_exception", "_ZSt19uncaught_exceptionsv", "_ZSt17current_exceptionv", "_ZSt17rethrow_exceptionNSt15__exception_ptr13exception_ptrE", "__rxx_eh_ref", "__cxa_bad_cast", "__cxa_bad_typeid", "__cxa_throw_bad_array_new_length"};
    struct RCC_XState *x = S->x;
    RCC_Exc *e;
    int i;
    for (i = 0; i < (int)(sizeof names / sizeof *names) && strcmp(n, names[i]); i++) {}
    if (i && S->std < 2026) return 0;
    switch (i) {
    case 0: r->i = RCC_xcdyncast(S, a[0].i, RCC_xclsof(RCC_xtiof(S, a[1].i)), RCC_xclsof(RCC_xtiof(S, a[2].i))); return 1;
    case 1: r->i = RCC_xnewexc(S, RCC_xcalloc(S, a[0].i))->p; return 1;
    case 2:
        e = RCC_xexc(S, 0, a[0].i);
        e->ty = RCC_xtiof(S, a[1].i);
        e->dtor = a[2].i;
        e->refs = 1;
        break;
    case 3:
        if ((e = x->handled) == NULL) RCC_xcfail(S, "there is no exception to throw again");
        e->caught = -e->caught;
        break;
    case 4: x->thrown = RCC_xexc(S, a[0].i, 0); return 1;
    case 5:
        e = RCC_xexc(S, a[0].i, 0);
        e->caught = (e->caught < 0 ? -e->caught : e->caught) + 1;
        if (x->handled != e) { e->up = x->handled; x->handled = e; }
        x->uncaught--;
        r->i = e->adj;
        return 1;
    case 6: r->i = RCC_xexc(S, a[0].i, 0)->adj; return 1;
    case 7:
        if ((e = x->handled) == NULL) RCC_xcfail(S, "there is no exception");
        i = e->caught;
        e->caught += i < 0 ? 1 : -1;
        if (e->caught) return 1;
        x->handled = e->up;
        if (i > 0) RCC_xcunref(S, e->of, out); /* not when it was thrown again */
        return 1;
    case 8: RCC_xcrelease(S, a[0].i); return 1;
    case 9: r->i = x->uncaught; return 1;
    case 10: /* the result is in memory */
        if (x->handled) x->handled->of->refs++;
        r->i = x->handled ? x->handled->of->p : 0;
        RCC_xstval(S, RCC_I64, a[0].i, *r);
        r->i = a[0].i;
        return 1;
    case 11: {
        RCC_Exc *of = RCC_xexc(S, 0, RCC_xldval(S, RCC_I64, a[0].i).i);
        e = RCC_xnewexc(S, of->p);
        e->of = of;
        e->ty = of->ty;
        of->refs++;
        break;
    }
    case 12:
        e = RCC_xexc(S, 0, a[0].i);
        if (a[1].i > 0) e->refs++;
        else RCC_xcunref(S, e, out);
        return 1;
    case 13: case 14: case 15: { /* an object with nothing but a vtable */
        RCC_Look l;
        RCC_Cls *c;
        RCC_Val vt;
        if (!x->std || !RCC_xlookin(S, x->std, RCC_intern(S, names[i] + (i == 15 ? 12 : 6)), &l) || !l.tag || !RCC_xcomplete(S, l.tag->ty)) return 0;
        c = RCC_xclsof(l.tag->ty);
        e = RCC_xnewexc(S, RCC_xcalloc(S, RCC_sizeof(S, c->ty)));
        memset(&vt, 0, sizeof vt);
        vt.i = RCC_xsymadr(S, RCC_link(S, RCC_xvtable(S, c)), 16);
        RCC_xstval(S, RCC_I64, e->p, vt);
        e->ty = c->ty;
        e->refs = 1;
        break;
    }
    default: return 0;
    }
    x->thrown = e;
    x->uncaught++;
    return 1;
}

/* An exception leaves the call at v, in block b of f. Returns the block of the
   landing pad, or 0 if the function has none for it. */
static int RCC_xcunwind(RCC_State *S, const RCC_Func *f, int b, int v, RCC_Val *regs) {
    struct RCC_XState *x = S->x;
    const struct RCC_Eh *eh = f->decl->eh;
    int i, j, t;
    if (!eh) return 0;
    if (f->ins[v].next && f->ins[f->ins[v].next].op == RCC_INVOKE) {
        for (i = 0; i < eh->npad && eh->pad[i].blk != f->blk[b].succ[1]; i++) {}
        if (i < eh->npad) for (j = 0; j < eh->pad[i].n; j++) {
            t = eh->pad[i].act[j];
            if (t && !RCC_xtakes(S, x->thrown, x->ety[t - 1].t)) continue;
            memset(regs, 0, 3 * sizeof *regs);
            regs[0].i = x->thrown->id;
            regs[S->arch == RCC_X64 ? 2 : 1].i = t;
            x->thrown = NULL;
            return eh->pad[i].blk;
        }
    }
    if (eh->nothrow) RCC_xcfail(S, "an exception leaves a function that is noexcept");
    return 0;
}

static void RCC_xcins(RCC_State *S, RCC_CFrame *k, int v) {
    RCC_Func *f = k->f;
    RCC_Ins *i = &f->ins[v];
    RCC_Val a, b, r;
    int ty = i->ty, ok, ot;
    a = i->a && i->op != RCC_CALL ? RCC_xcval(S, k, i->a) : k->v[0];
    b = i->b && i->op != RCC_CALL && i->op != RCC_RET ? RCC_xcval(S, k, i->b) : k->v[0];
    ot = i->a ? f->ins[i->a].ty : 0;
    memset(&r, 0, sizeof r);
    switch (i->op) {
    case RCC_NOP: case RCC_FENCE: return;
    case RCC_TLSADDR: /* only while the variable itself is initialized */
        if (!RCC_xisaddr(a.i) || RCC_xpobj(a.i) < RCC_PSYM || S->lsym[RCC_xpobj(a.i) - RCC_PSYM].decl->cstate != 1) RCC_xcfail(S, "a thread-local variable is used");
        r = a;
        break;
    case RCC_COPY: r = a; if (i->fl & RCC_CEVAL) r.i = 1; break;
    case RCC_NEG: case RCC_NOT: case RCC_SX8: case RCC_ZX8: case RCC_SX16: case RCC_ZX16: case RCC_SX32: case RCC_ZX32: case RCC_TRUNC:
        if (i->fl && RCC_xwraps(i->op, ty, a.i, 0, i->fl)) RCC_xcfail(S, "an integer overflows");
        r.i = RCC_foldun(i->op, a.i);
        if (ty == RCC_I32) r.i = (int32_t)r.i;
        break;
    case RCC_FADD: case RCC_FSUB: case RCC_FMUL: case RCC_FDIV: {
        long double x = ty == RCC_F32 ? a.f : ty == RCC_F64 ? a.d : a.l, y = ty == RCC_F32 ? b.f : ty == RCC_F64 ? b.d : b.l;
        if (ty == RCC_F32) { float p = a.f, q = b.f; r.f = i->op == RCC_FADD ? p + q : i->op == RCC_FSUB ? p - q : i->op == RCC_FMUL ? p * q : p / q; }
        else if (ty == RCC_F64) { double p = a.d, q = b.d; r.d = i->op == RCC_FADD ? p + q : i->op == RCC_FSUB ? p - q : i->op == RCC_FMUL ? p * q : p / q; }
        else r.l = i->op == RCC_FADD ? x + y : i->op == RCC_FSUB ? x - y : i->op == RCC_FMUL ? x * y : x / y;
        break;
    }
    case RCC_FNEG: if (ty == RCC_F32) r.f = -a.f; else if (ty == RCC_F64) r.d = -a.d; else r.l = -a.l; break;
    case RCC_FEQ: case RCC_FNE: case RCC_FLT: case RCC_FLE: case RCC_FGT: case RCC_FGE: {
        long double x = ot == RCC_F32 ? a.f : ot == RCC_F64 ? a.d : a.l, y = ot == RCC_F32 ? b.f : ot == RCC_F64 ? b.d : b.l;
        r.i = i->op == RCC_FEQ ? x == y : i->op == RCC_FNE ? x != y : i->op == RCC_FLT ? x < y : i->op == RCC_FLE ? x <= y : i->op == RCC_FGT ? x > y : x >= y;
        break;
    }
    case RCC_I2F: case RCC_U2F:
        if (i->op == RCC_I2F) { if (ty == RCC_F32) r.f = (float)a.i; else if (ty == RCC_F64) r.d = (double)a.i; else r.l = (long double)a.i; }
        else {
            uint64_t u = ot == RCC_I32 ? (uint32_t)a.i : (uint64_t)a.i;
            if (ty == RCC_F32) r.f = (float)u; else if (ty == RCC_F64) r.d = (double)u; else r.l = (long double)u;
        }
        break;
    case RCC_F2I: case RCC_F2U: {
        long double x = ot == RCC_F32 ? a.f : ot == RCC_F64 ? a.d : a.l;
        if (!(x > -9.3e18L && x < 1.85e19L)) RCC_xcfail(S, "a number does not fit");
        r.i = i->op == RCC_F2U && x >= 9.2e18L ? (int64_t)(uint64_t)x : (int64_t)x;
        if (ty == RCC_I32) r.i = (int32_t)r.i;
        break;
    }
    case RCC_F2F: {
        long double x = ot == RCC_F32 ? a.f : ot == RCC_F64 ? a.d : a.l;
        if (ty == RCC_F32) r.f = (float)x; else if (ty == RCC_F64) r.d = (double)x; else r.l = x;
        break;
    }
    case RCC_BITCAST:
        if (ot == RCC_F32) { union { float f; int32_t i; } u; u.f = a.f; r.i = u.i; }
        else if (ty == RCC_F32) { union { float f; int32_t i; } u; u.i = (int32_t)a.i; r.f = u.f; }
        else r = a;
        break;
    case RCC_LEA: r.i = (int64_t)((uint64_t)a.i + ((uint64_t)b.i << i->sc) + (uint64_t)i->imm); break;
    case RCC_SELECT: r = a.i ? b : RCC_xcval(S, k, i->c); break;
    case RCC_CLZ: { uint64_t u = ot == RCC_I32 ? (uint32_t)a.i : (uint64_t)a.i; int n = ot == RCC_I32 ? 32 : 64; while (u) { u >>= 1; n--; } r.i = n; break; }
    case RCC_CTZ: { uint64_t u = (uint64_t)a.i; int n = 0; if (!u) RCC_xcfail(S, "the argument is zero"); while (!(u & 1)) { u >>= 1; n++; } r.i = n; break; }
    case RCC_BSWAP: { uint64_t u = (uint64_t)a.i, w = 0; int n = ty == RCC_I32 ? 4 : 8; while (n--) { w = w << 8 | (u & 255); u >>= 8; } r.i = ty == RCC_I32 ? (int32_t)(uint32_t)w : (int64_t)w; break; }
    case RCC_LOAD: r = RCC_xldval(S, i->mt, (int64_t)((uint64_t)a.i + ((uint64_t)b.i << i->sc) + (uint64_t)i->imm)); break;
    case RCC_STORE: RCC_xstval(S, i->mt, (int64_t)((uint64_t)a.i + ((uint64_t)b.i << i->sc) + (uint64_t)i->imm), RCC_xcval(S, k, i->c)); return;
    case RCC_MCOPY: if (i->imm) { char *p = RCC_xcmem(S, a.i, i->imm, 1), *q = RCC_xcmem(S, b.i, i->imm, 0); memmove(p, q, (size_t)i->imm); } return;
    case RCC_MZERO: if (i->imm) memset(RCC_xcmem(S, a.i, i->imm, 1), 0, (size_t)i->imm); return;
    case RCC_CALL: {
        RCC_Val regs[64], args[8];
        RCC_CRet ret;
        RCC_Decl *d;
        RCC_Func *g;
        int64_t fn = RCC_xcval(S, k, i->a).i;
        int j, n = i->c, first = i->b, o = 0;
        if (!RCC_xisaddr(fn) || (o = RCC_xpobj(fn)) < RCC_PSYM) RCC_xcfail(S, "a call through a pointer that is not constant");
        d = S->lsym[o - RCC_PSYM].decl;
        if (d && d->kind != RCC_D_FUNC) RCC_xcfail(S, "an unknown function is called");
        for (j = 0; j < 8; j++) args[j] = k->v[0];
        for (j = 0; j < n; j++) {
            RCC_Val t = RCC_xcval(S, k, f->arg[first + j].v);
            if (f->arg[first + j].reg >= 0 && f->arg[first + j].reg < 64) regs[f->arg[first + j].reg] = t;
            if (j < 8) args[j] = t;
        }
        if (!d) {
            if (!RCC_xsoftld(S->lsym[o - RCC_PSYM].name, args, &r)) RCC_xcfail(S, "an unknown function is called");
            break;
        }
        if (d->linkc && !strcmp(d->name->name, "__rxx_meta")) {
            for (j = n; j < 6; j++) args[j] = RCC_xldval(S, RCC_I64, RCC_xmkaddr(k->base, j * 8)); /* Windows passes four in registers */
            r.i = RCC_xmeta(S, args);
            break;
        }
        if (d->linkc && d->name && !d->cexpr && RCC_xclibcall(S, d->name->name, args, &r)) { if (ty == RCC_I32) r.i = (int32_t)r.i; break; }
        if (RCC_xcheap(S, d, args, &r)) break;
        ok = k->base;
        if (!d->cfn && (d->sp == RCC_SP_RUNTIME || d->sc == S->x->std || d->linkc) && d->name && RCC_xcruntime(S, d->sp == RCC_SP_RUNTIME || d->linkc ? d->name->name : RCC_xmangle(S, d), args, &r, ok)) break;
        if (S->x->condecl && d->name && !strcmp(d->name->name, "violated#")) {
            if (S->consem != 2) RCC_xcfail(S, "a contract is violated");
            RCC_warn(S, S->x->conloc, "a contract is violated in a constant expression");
            break;
        }
        g = RCC_xcfn(S, d);
        RCC_xcall1(S, g, regs, ok, 0, &ret);
        if (S->x->thrown) return;
        i = &f->ins[v];
        if (i->imm > 0) { /* a struct in registers */
            for (j = i->b + i->c; f->arg[j].reg >= 0; j++) {
                int e;
                for (e = 0; e < ret.n && ret.reg[e] != f->arg[j].reg; e++) {}
                if (e == ret.n) RCC_xcfail(S, "a function has no result");
                RCC_xstval(S, f->arg[j].ty, RCC_xmkaddr(k->base + (int)i->imm - 1, f->arg[j].off), ret.v[e]);
            }
            return;
        }
        if (ty) { if (!ret.n) RCC_xcfail(S, "a function has no result"); r = ret.v[0]; }
        break;
    }
    case RCC_TRAP: RCC_xcfail(S, "unreachable code is reached"); return;
    default:
        if (i->fl && RCC_xwraps(i->op, ty, a.i, b.i, i->fl)) RCC_xcfail(S, i->op >= RCC_SHL && i->op <= RCC_SAR ? "a shift is out of range" : "an integer overflows");
        if (RCC_iscmp(i->op) && a.i != b.i && (RCC_xisunk(S, a.i) || RCC_xisunk(S, b.i)) && (RCC_xisaddr(a.i) || a.i) && (RCC_xisaddr(b.i) || b.i)) RCC_xcfail(S, "it is not known what a reference is bound to");
        r.i = RCC_fold(i->op, RCC_iscmp(i->op) ? i->mt : ty, a.i, b.i, &ok);
        if (!ok) RCC_xcfail(S, i->op >= RCC_DIVS && i->op <= RCC_REMU ? "division by zero" : "an operation is not constant");
        if (RCC_iscmp(i->op)) break;
        if (ty == RCC_I32) r.i = (int32_t)r.i;
    }
    k->v[v] = r;
}

static const char *RCC_xuncaught(RCC_State *S) {
    const char *t = RCC_xtystr(S, S->x->thrown->ty);
    int meta = !strcmp(t, "std::meta::exception") && S->x->mwhy;
    return RCC_fmt(S, "an exception of type '%s' is not caught%s%s", t, meta ? ": " : "", meta ? S->x->mwhy : "");
}

/* Runs f until it returns or reaches the block stop. out: the object with
   its stack arguments. */
static void RCC_xcall1(RCC_State *S, RCC_Func *f, const RCC_Val *regs, int out, int stop, RCC_CRet *ret) {
    struct RCC_XState *x = S->x;
    RCC_CFrame k;
    RCC_Val pad[3];
    int i, b, v, mark = x->nobj;
    size_t size = 0, at;
    if (++x->cdepth > 400) RCC_xcfail(S, "functions are nested too deeply");
    for (i = 1; i < f->nslot; i++) if (!f->slot[i].fixed) size += (size_t)RCC_ALIGN(f->slot[i].size, 16);
    size += (size_t)RCC_ALIGN(f->outsize, 16) + 16;
    if (size > (size_t)1 << 28) RCC_xcfail(S, "an object is too large");
    at = (size_t)f->nins * sizeof(RCC_Val);
    k.up = x->cframe;
    k.f = f;
    k.mem = RCC_xrealloc(S, NULL, at + size + sizeof(RCC_Chunk *));
    memset(k.mem, 0, at + size);
    { /* on the list, so that it is freed if evaluation fails */
        RCC_CMem *m = RCC_xrealloc(S, NULL, sizeof *m);
        m->p = k.mem;
        m->up = x->cmem;
        x->cmem = m;
    }
    x->cframe = &k;
    k.v = (RCC_Val *)(void *)k.mem;
    k.base = mark;
    if (mark + f->nslot >= RCC_PHEAP) RCC_xcfail(S, "too many objects");
    for (i = 0; i < f->nslot; i++) {
        RCC_Obj *o;
        RCC_GROW(S, x->obj, x->nobj, x->cobj);
        o = &x->obj[x->nobj++];
        o->ok = !i ? 0 : f->slot[i].esc == 77 ? 1 : f->slot[i].esc == 78 ? 2 : 0;
        if (i && f->slot[i].fixed) {
            o->p = out ? x->obj[out].p + f->slot[i].off : NULL;
            o->size = out ? f->slot[i].size : 0;
            if (o->size < 8 && out) o->size = 8;
            continue;
        }
        o->p = k.mem + at;
        o->size = i ? f->slot[i].size : f->outsize;
        at += (size_t)RCC_ALIGN(o->size, 16);
    }
    ret->n = 0;
    for (b = f->entry; b != stop; ) {
        RCC_Blk *bk = &f->blk[b];
        int next = 0;
        if (++x->steps > x->maxsteps) RCC_xcfail(S, "evaluation takes too long");
        if (!bk->first) { if (!bk->next) RCC_xcfail(S, "a function does not end"); b = bk->next; continue; }
        for (v = bk->first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            bk = &f->blk[b];
            switch (q->op) {
            case RCC_PARAM:
                if (bk->lpad) { k.v[v] = pad[q->imm]; continue; }
                if (!regs) RCC_xcfail(S, "missing argument");
                k.v[v] = regs[q->imm];
                continue;
            case RCC_JMP: case RCC_INVOKE: next = bk->succ[0]; break;
            case RCC_BR: next = bk->succ[RCC_xcval(S, &k, q->a).i ? 0 : 1]; break;
            case RCC_SWITCH: { int64_t n = RCC_xcval(S, &k, q->a).i; if (n < 0 || n >= bk->ntab) RCC_xcfail(S, "invalid switch"); next = f->pool[bk->tab + n]; break; }
            case RCC_IGOTO: RCC_xcfail(S, "a computed goto is not constant"); break;
            case RCC_RET:
                ret->n = q->c;
                for (i = 0; i < q->c; i++) { ret->reg[i] = f->arg[q->b + i].reg; ret->v[i] = RCC_xcval(S, &k, f->arg[q->b + i].v); }
                goto done;
            default:
                x->steps++;
                RCC_xcins(S, &k, v);
                if (!x->thrown) continue;
                next = RCC_xcunwind(S, f, b, v, pad);
                if (!next && stop) RCC_xcfail(S, RCC_xuncaught(S));
                if (!next) goto done;
            }
            break;
        }
        if (!v) { next = bk->next; }
        if (!next) RCC_xcfail(S, "a function does not end");
        b = next;
    }
    if (stop) { x->cdepth--; return; } /* the caller looks at the memory */
done:
    x->cframe = k.up;
    x->nobj = mark;
    { RCC_CMem *m = x->cmem; x->cmem = m->up; free(m->p); free(m); }
    x->cdepth--;
}

typedef struct { jmp_buf jb, *old; int nobj, nheap, depth, uncaught; int64_t steps, max; RCC_CFrame *frame; RCC_CMem *mem; RCC_Soft *soft; RCC_Exc *excs, *handled; } RCC_CSave;

static void RCC_xcfreeto(RCC_State *S, RCC_CMem *to) {
    while (S->x->cmem != to) { RCC_CMem *m = S->x->cmem; S->x->cmem = m->up; free(m->p); free(m); }
}

static void RCC_xcleave(RCC_State *S, RCC_CSave *c) {
    struct RCC_XState *x = S->x;
    RCC_xcfreeto(S, c->mem);
    while (x->nheap > c->nheap) free(x->heap[--x->nheap].p);
    x->cerr = c->old;
    x->nobj = c->nobj;
    x->cdepth = c->depth;
    x->cframe = c->frame;
    x->maxsteps = c->max;
    x->excs = c->excs;
    x->handled = c->handled;
    x->thrown = NULL;
    x->uncaught = c->uncaught;
}

static void RCC_xcenter(RCC_State *S, RCC_CSave *c, int64_t steps) {
    struct RCC_XState *x = S->x;
    c->old = x->cerr;
    c->nobj = x->nobj;
    c->nheap = x->nheap;
    c->depth = x->cdepth;
    c->frame = x->cframe;
    c->mem = x->cmem;
    c->max = x->maxsteps;
    c->excs = x->excs;
    c->handled = x->handled;
    c->uncaught = x->uncaught;
    x->excs = x->handled = NULL;
    x->uncaught = 0;
    x->cerr = &c->jb;
    if (!x->nobj) x->nobj = 1; /* number 0 stays unused */
    x->maxsteps = x->steps + steps;
}

/* Has everything been deleted? */
static int RCC_xnoleak(RCC_State *S, int from) {
    int i;
    for (i = from; i < S->x->nheap; i++) if (S->x->heap[i].p) { S->x->why = "memory from 'new' is not deleted"; return 0; }
    return 1;
}

/* Runs the current function up to block stop. Returns 0 if it is not constant. */
static int RCC_xrun(RCC_State *S, int stop) {
    RCC_CSave c;
    RCC_CRet r;
    RCC_Fn *fn = S->x->fnstk;
    volatile int ok = 0;
    RCC_xcenter(S, &c, 1 << 24);
    if (!setjmp(c.jb)) { RCC_xcall1(S, S->f, NULL, 0, stop, &r); ok = RCC_xnoleak(S, c.nheap); }
    while (S->x->fnstk != fn) RCC_xpopfn(S);
    RCC_xcleave(S, &c);
    return ok;
}

/* Numbers can look like an address too, but not like one of an object that exists. */
static int RCC_xplausible(RCC_State *S, int64_t v) {
    int o = RCC_xpobj(v);
    int64_t off = RCC_xpoff(v);
    if (o < RCC_PSYM) return off > -(1 << 16) && off < 1 << 16;
    return o - RCC_PSYM < S->nlsym && off > -(1 << 24) && off < 1 << 24;
}

/* Finds the addresses in the size bytes at p. Returns 0 if one of them does
   not exist when the program runs. */
static int RCC_xscanaddr(RCC_State *S, const char *p, int64_t size, RCC_CRel **r) {
    int64_t o, v;
    RCC_CRel **pr = r, *q;
    *r = NULL;
    for (o = 0; o + 8 <= size; o += 8) {
        memcpy(&v, p + o, 8);
        if (!RCC_xisaddr(v) || !RCC_xplausible(S, v)) continue;
        if (RCC_xpobj(v) < RCC_PSYM) { if (!S->x->why) S->x->why = "it contains the address of a temporary object"; return 0; }
        q = RCC_alloc(S, &S->perm, sizeof *q);
        q->off = o;
        q->add = RCC_xpoff(v);
        q->link = RCC_xpobj(v) - RCC_PSYM;
        q->d = S->lsym[q->link].decl;
        if (q->d && q->d->tls) { if (!S->x->why) S->x->why = "it contains the address of a thread_local variable"; return 0; } /* another one in each thread */
        *pr = q;
        pr = &q->next;
    }
    return 1;
}

/* The contents of the variable d after its initializer has run. */
static char *RCC_xvarbytes(RCC_State *S, RCC_Decl *d, RCC_CRel **r, int *zero) {
    int64_t size = d->ty->ref ? 8 : RCC_sizeof(S, d->ty);
    char *m = d->cmem;
    d->cmem = NULL;
    *zero = !m;
    if (!m) { if (size > 4096) return NULL; m = RCC_alloc(S, &S->perm, (size_t)size + 8); }
    *zero = 0;
    return RCC_xscanaddr(S, m, size, r) ? m : NULL;
}

/* ---- expressions ---- */

static void RCC_xevalfn(RCC_State *S) {
    static const RCC_Decl none = {0};
    RCC_Decl *d = RCC_alloc(S, &S->tmp, sizeof *d);
    *d = none;
    d->kind = RCC_D_FUNC;
    d->ty = RCC_xfunc(S, RCC_VOID_T(S), NULL, 0, 0, 0);
    S->curfn = d;
    S->f = RCC_newfunc(S, d);
    S->x->fn.inceval = S->x->fn.ev = 1;
    S->x->fn.ehon = 0;
    S->f->entry = S->f->tail = S->cur = RCC_newblk(S);
}

static void RCC_xdropfn(RCC_State *S) { RCC_dropfunc(S, S->f, 0); S->f = NULL; S->cur = 0; }

/* Evaluates n, whose value is of type t; the bytes go to *buf. */
static int RCC_xconstbytes(RCC_State *S, RCC_Node *n, RCC_Type *t, char **buf, RCC_CRel **rel) {
    RCC_CSave c;
    RCC_CRet r;
    RCC_Adr a;
    RCC_Clean *m = S->x->fn.cl;
    RCC_Fn *fn = S->x->fnstk;
    int64_t size = t->ref ? 8 : RCC_sizeof(S, t);
    int s, stop;
    char *b = RCC_alloc(S, &S->perm, (size_t)size + 8);
    volatile int ok = 0;
    S->x->why = NULL;
    s = RCC_newslot(S, size + !size, 16);
    a = RCC_adr(RCC_slotaddr(S, s), 0);
    if (t->ref) RCC_store(S, RCC_I64, a.v, 0, RCC_gen(S, RCC_xaddr(S, n, t)), 0);
    else if (!RCC_xisvalue(n)) { int v = RCC_gen(S, n); if (S->cur) RCC_genstore(S, a, t->uq, v); }
    else RCC_xgeninto(S, n, a);
    if (S->cur) RCC_xpopclean(S, m);
    if (!S->cur) { S->x->why = "it never has a value"; return 0; }
    stop = RCC_newblk(S);
    RCC_jmp(S, stop);
    RCC_start(S, stop);
    RCC_xcenter(S, &c, 1 << 25);
    if (!setjmp(c.jb)) {
        int o = S->x->nobj;
        RCC_xcall1(S, S->f, NULL, 0, stop, &r);
        if (size) memcpy(b, S->x->obj[o + s].p, (size_t)size);
        ok = RCC_xnoleak(S, c.nheap);
    }
    while (S->x->fnstk != fn) RCC_xpopfn(S);
    RCC_xcleave(S, &c);
    S->x->fn.cl = m;
    if (ok) ok = RCC_xscanaddr(S, b, size, rel);
    *buf = b;
    return ok;
}

/* Readies the local variables in n for its evaluation: constants get their
   value, others cannot be read. */
static void RCC_xoutervars(RCC_State *S, const RCC_Node *n) {
    for (; n; n = n->a) {
        const RCC_Node *p;
        if (n->op == RCC_N_VAR) {
            RCC_Decl *d = n->u.d;
            RCC_Node *c = d->kind == RCC_D_LOCAL && d->cbuf && !d->vla ? RCC_xconstnode(S, d) : NULL;
            if (d->kind != RCC_D_LOCAL || d->slot <= 0 || d->slot >= S->f->nslot) return;
            if (c && d->ty->ref) RCC_store(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, RCC_gen(S, RCC_xaddr(S, c, NULL)), 0);
            else if (c) RCC_genstore(S, RCC_declref(S, d), d->ty->uq, RCC_gen(S, c));
            else S->f->slot[d->slot].esc = 77;
            return;
        }
        if (n->op != RCC_N_MEMBER && n->op != RCC_N_XDESIG) for (p = n->b; p; p = p->next) RCC_xoutervars(S, p);
        RCC_xoutervars(S, n->c);
    }
}

static int RCC_xmayeval(const RCC_Decl *d) { return d->cexpr || d->imm || (d->prim && (d->prim->cexpr || d->prim->imm)); }

/* Does the parser read code that will run? */
static int RCC_xatrun(const RCC_State *S) { return S->f && !S->x->c.uneval && !S->x->fn.inceval && !S->x->c.imm && !S->x->c.dep && S->curfn && !RCC_xmayeval(S->curfn); }

/* The value of n, the call of an immediate function. Where the call may itself
   be part of a constant expression, it is left for later. */
static RCC_Node *RCC_ximmediate(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Func *g = S->f;
    RCC_Decl *d = S->curfn;
    RCC_Type *t = n->ty;
    RCC_Node *r, *orig = n;
    int i, vc = RCC_xvc(n), ok;
    char *b;
    RCC_CRel *rel;
    if (!g || S->x->c.uneval || S->x->fn.inceval || S->x->c.imm || !d || d->imm || (d->prim && d->prim->imm) || RCC_xisdep(n)) return n;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    for (i = S->f->nslot; i < g->nslot; i++) RCC_newslot(S, g->slot[i].size, g->slot[i].align);
    RCC_xoutervars(S, n);
    if (vc) t = RCC_xref(S, t, vc);
    else if (t->kind == RCC_VOID) n = RCC_node(S, RCC_N_COMMA, t = RCC_INT_T(S), n, RCC_num(S, RCC_INT_T(S), 0));
    ok = RCC_xconstbytes(S, n, t, &b, &rel);
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    if (!ok) { /* the caller may be evaluated, too, or the call is an argument of another */
        if (!RCC_xmayeval(d) && !S->x->fn.immloc) { S->x->fn.immloc = loc; S->x->fn.immwhy = S->x->why; }
        return orig;
    }
    if (S->x->fn.immloc >= loc) S->x->fn.immloc = 0; /* that was an argument of this one */
    if (!vc && RCC_xisclass(t) && !rel) {
        int64_t k, z = RCC_sizeof(S, t);
        for (k = 0; k < z && (!b || !b[k]); k++) {}
        if (k == z) return RCC_node(S, RCC_N_XZERO, t->uq, NULL, NULL);
    }
    d = RCC_xnewdecl(S, RCC_D_VAR, RCC_intern(S, RCC_fmt(S, "_ZGR.%d", ++S->x->nstatic)), RCC_xqual(S, t, RCC_CONST));
    d->sc = S->x->abi;
    d->linkc = d->is_static = d->defined = d->cexpr = 1;
    d->cstate = 2;
    d->cbuf = b;
    d->crel = rel;
    r = RCC_xconstnode(S, d);
    if (!r) r = RCC_xprval(S, RCC_xvarnode(S, d, loc), t->uq);
    if (orig->ty->kind == RCC_VOID) r = RCC_node(S, RCC_N_CAST, orig->ty, r, NULL);
    r->loc = loc;
    return r;
}

/* The object that stands for all template arguments of type t with these bytes. */
static RCC_Decl *RCC_xparamobj(RCC_State *S, RCC_Type *t, char *b, RCC_CRel *rel) {
    RCC_Decl *d;
    RCC_Targ g;
    size_t n = (size_t)RCC_sizeof(S, t);
    t = RCC_xqual(S, t, RCC_CONST);
    for (d = S->x->pobjs; d; d = d->alt) {
        const RCC_CRel *p = d->crel, *q = rel;
        if (d->ty != t || memcmp(d->cbuf, b, n)) continue;
        for (; p && q && p->off == q->off && p->add == q->add && p->d == q->d && p->link == q->link; p = p->next, q = q->next) {}
        if (!p && !q) return d;
    }
    d = RCC_xnewdecl(S, RCC_D_VAR, NULL, t);
    d->sc = S->x->abi;
    d->linkc = d->defined = d->cexpr = d->inlvar = 1;
    d->cstate = 2;
    d->cbuf = b;
    d->crel = rel;
    d->alt = S->x->pobjs;
    S->x->pobjs = d;
    memset(&g, 0, sizeof g);
    g.k = RCC_A_ADDR;
    g.ty = t->uq;
    g.d = d;
    d->name = RCC_intern(S, RCC_xmangleobj(S, &g));
    return d;
}

/* The value of type t with the bytes b and addresses r in them. Returns 0 if it cannot be named. */
static int RCC_xfrombytes(RCC_State *S, RCC_Type *t, char *b, RCC_CRel *r, RCC_Targ *g) {
    int64_t v = 0;
    memset(g, 0, sizeof *g);
    g->k = RCC_A_VAL;
    g->ty = t;
    if (RCC_xispmf(t) && !r) { /* null or virtual: named by its declaration, like &C::f */
        int64_t w[2];
        RCC_Cls *c = RCC_xclsof(t->cls);
        int arm = S->arch == RCC_ARM64;
        memcpy(w, b, 16);
        g->k = RCC_A_ADDR;
        if (w[arm] & 1 && w[0] / 8 < c->nvf) g->d = c->vf[w[0] / 8].d;
        return 1;
    }
    if (RCC_xobjarg(t)) {
        const RCC_CRel *p;
        for (p = r; p; p = p->next) if (!p->d && p->link && S->lsym[p->link].sec > 0 && !S->lsym[p->link].decl) { S->x->why = "it holds the address of a string literal"; return 0; }
        g->k = RCC_A_ADDR; g->ty = t->uq; g->d = RCC_xparamobj(S, t, b, r); return 1; }
    if (r) {
        g->k = RCC_A_ADDR;
        g->d = r->d;
        g->v = r->add;
        if (RCC_xispmf(t)) memcpy(&g->v, b + 8, 8);
        if (!g->d) { S->x->why = "it is the address of an object without a name"; return 0; }
        return 1;
    }
    if (RCC_isflo(t)) { memcpy(&g->v, b, RCC_sizeof(S, t) < 8 ? 4 : 8); return 1; }
    { int64_t sz = RCC_sizeof(S, t); memcpy(&v, b, (size_t)(sz > 8 ? 8 : sz)); g->v = RCC_xisint(t) || t->isenum ? RCC_wrap(S, t, v) : v; }
    return 1;
}

/* Is n a constant, of type t if that is given? Then *g is its value. */
static int RCC_xconstant(RCC_State *S, RCC_Node *n, RCC_Type *t, RCC_Targ *g) {
    char *b;
    RCC_CRel *r;
    if (!S->f) { /* outside of a function: evaluate in one made for it */
        int ok;
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        ok = RCC_xconstant(S, n, t, g);
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        return ok;
    }
    memset(g, 0, sizeof *g);
    if (t && RCC_xhasauto(t)) t = NULL;
    if (!t || !RCC_xisclass(t)) n = RCC_xrval(S, n);
    if (t && n->ty != t && !t->ref && !(RCC_xisclass(n->ty) && t == RCC_xuq(S, n->ty))) n = RCC_xconvert(S, n, RCC_xuq(S, t), 0, "constant");
    if (!t) t = RCC_xisclass(n->ty) || n->ty->ref ? n->ty : n->ty->uq;
    if (t->dep) RCC_error(S, n->loc, "a constant depends on a template parameter");
    g->k = RCC_A_VAL;
    g->ty = t;
    if (n->op == RCC_N_CONST) { g->v = n->u.i; return 1; }
    if ((RCC_xisint(t) || t->isenum) && RCC_xconstval(S, n, &g->v)) { g->v = RCC_wrap(S, t, g->v); return 1; }
    if (t->kind == RCC_VOID) { S->x->why = "it has no value"; return 0; }
    return RCC_xconstbytes(S, n, t, &b, &r) && RCC_xfrombytes(S, t, b, r, g);
}

/* __builtin_constant_p(n): what is known when the program runs is not, unless it is all evaluated here. */
static RCC_Node *RCC_xisknown(RCC_State *S, RCC_Node *n) {
    RCC_Func *f = S->f;
    const char *why = S->x->why;
    RCC_Soft s;
    RCC_Targ g;
    int i, v = n->op == RCC_N_CONST || n->op == RCC_N_FCONST;
    if (v) return RCC_num(S, RCC_INT_T(S), 1);
    RCC_xpushfn(S); /* in a function of its own: nothing of it may stay */
    RCC_xevalfn(S);
    if (f) for (i = S->f->nslot; i < f->nslot; i++) {
        RCC_newslot(S, f->slot[i].size, f->slot[i].align);
        if (f->slot[i].esc == 77 || f->slot[i].esc == 78) S->f->slot[i].esc = f->slot[i].esc; /* its value is not known */
    }
    if (RCC_TRY(S, s)) {
        if (f) RCC_xoutervars(S, n);
        i = RCC_xconstant(S, n, NULL, &g);
        RCC_xsoftout(S, &s, 0);
        v = i;
    } else RCC_xsoftout(S, &s, 1);
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    S->x->why = why;
    if (!v && !S->x->fn.inceval && f && !S->x->c.uneval && S->curfn && RCC_xmayeval(S->curfn)) return RCC_node(S, RCC_N_XCEVAL, RCC_INT_T(S), NULL, NULL);
    return RCC_num(S, RCC_INT_T(S), v);
}

/* Parses a constant expression of integer type. */
static RCC_Node *RCC_xassigncond(RCC_State *S) { /* a constant expression does not assign */
    RCC_Node *n = RCC_xbinexpr(S, 0);
    return S->tok.k == '?' ? RCC_xcondexpr(S, n) : n;
}

static int64_t RCC_xconstexpr(RCC_State *S) {
    RCC_Targ g;
    RCC_Node *n;
    uint32_t loc = S->tok.loc;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xassigncond(S);
    if (RCC_xisclass(n->ty)) n = RCC_xtoscalar(S, n, 0);
    S->x->cdep = n->ty->dep || RCC_xisdep(n);
    if (S->x->cdep) g.v = 1; /* explicit(X), alignas(X) and so on in a template: known in each instance */
    else if (!RCC_xconstant(S, n, NULL, &g) || g.k != RCC_A_VAL) RCC_error(S, loc, "expected a constant expression%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    return g.v;
}

/* explicit(X): X is converted to bool. */
static int RCC_xconstcond(RCC_State *S) {
    RCC_Targ g;
    RCC_Node *n;
    uint32_t loc = S->tok.loc;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xassigncond(S);
    S->x->cdep = n->ty->dep || RCC_xisdep(n);
    if (S->x->cdep) g.v = 1;
    else if (!RCC_xconstant(S, RCC_xbool(S, n), S->x->t_bool, &g)) RCC_error(S, loc, "expected a constant expression%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    return g.v != 0;
}

/* The value of the variable d, whose bytes are known, or NULL. */
static RCC_Node *RCC_xconstnode(RCC_State *S, RCC_Decl *d) {
    RCC_Type *t = d->ty;
    RCC_Node *n;
    int64_t v = 0, sz;
    if (!d->cbuf || t->kind >= RCC_ARRAY) return NULL;
    sz = t->ref ? 8 : RCC_sizeof(S, t);
    if (d->crel) {
        RCC_CRel *r = d->crel;
        n = RCC_node(S, RCC_N_TMP, t->ref ? RCC_xptr(S, t->base) : t->uq, NULL, NULL);
        if (r->d) {
            RCC_Node *q = RCC_node(S, RCC_N_VAR, r->d->ty, NULL, NULL);
            q->u.d = r->d;
            n = RCC_xoffset(S, RCC_node(S, RCC_N_ADDR, n->ty, q, NULL), r->add, n->ty);
        } else {
            if (!S->f) return NULL;
            n->u.r.val = RCC_leaf(S, RCC_ADDR, RCC_I64, r->link, r->add);
        }
        return t->ref ? RCC_xderef(S, n, t->base, 1) : n;
    }
    if (RCC_isflo(t)) {
        long double l = 0; float f; double e;
        if (sz == 4) { memcpy(&f, d->cbuf, 4); l = f; } else if (sz == 8) { memcpy(&e, d->cbuf, 8); l = e; } else l = RCC_xldvalue(S, (const uint8_t *)d->cbuf);
        return RCC_flt(S, t->uq, l);
    }
    memcpy(&v, d->cbuf, (size_t)sz);
    return RCC_num(S, t->uq, RCC_xisint(t) || t->isenum ? RCC_wrap(S, t, v) : v);
}

/* Replaces constant variables by their values. */
static RCC_Node *RCC_xconstvar(RCC_State *S, RCC_Node *n) {
    RCC_Decl *d;
    RCC_Node *r;
    if (n->op != RCC_N_VAR || n->sub2 > 1) return n;
    d = n->u.d;
    if ((d->kind != RCC_D_VAR && d->kind != RCC_D_LOCAL) || !(RCC_xisint(d->ty) || d->ty->isenum || RCC_isflo(d->ty)) || !(d->ty->quals & RCC_CONST)) return n;
    if (d->kind == RCC_D_LOCAL ? !d->cbuf : !RCC_xconstvarok(S, d)) return n;
    if (RCC_isflo(d->ty) && !d->cexpr) return n;
    r = RCC_xconstnode(S, d);
    if (!r) return n;
    r->loc = n->loc;
    return r;
}

/* The value of simple integer expressions, without running anything. */
static int RCC_xconstval(RCC_State *S, RCC_Node *n, int64_t *v) {
    int64_t a, b;
    int ok, w;
    RCC_Type *t = n->ty;
    if (n->op == RCC_N_VAR) n = RCC_xconstvar(S, n);
    if (n->op == RCC_N_CONST) { *v = n->u.i; return 1; }
    if (!(RCC_xisint(t) || t->isenum)) return 0;
    if (n->op == RCC_N_CAST) {
        if (!(RCC_xisint(n->a->ty) || n->a->ty->isenum) || !RCC_xconstval(S, n->a, &a)) return 0;
        *v = t->kind == RCC_BOOL ? a != 0 : RCC_wrap(S, t, a);
        return 1;
    }
    if (n->op == RCC_N_LNOT) { if (!RCC_xisint(n->a->ty) || !RCC_xconstval(S, n->a, &a)) return 0; *v = !a; return 1; }
    if (n->op == RCC_N_LAND || n->op == RCC_N_LOR) {
        if (!RCC_xisint(n->a->ty) || !RCC_xconstval(S, n->a, &a)) return 0;
        if (n->op == RCC_N_LAND ? !a : a != 0) { *v = a != 0; return 1; }
        if (!RCC_xisint(n->b->ty) || !RCC_xconstval(S, n->b, &b)) return 0;
        *v = b != 0;
        return 1;
    }
    if (n->op == RCC_N_COND) { if (!RCC_xisint(n->a->ty) || !RCC_xconstval(S, n->a, &a)) return 0; return RCC_xconstval(S, a ? n->b : n->c, v); }
    if (n->op >= RCC_ADD && n->op <= RCC_GTU && n->b && !(n->op >= RCC_FADD && n->op <= RCC_FSQRT) && RCC_xisint(n->a->ty) && RCC_xisint(n->b->ty)) {
        if (!RCC_xconstval(S, n->a, &a) || !RCC_xconstval(S, n->b, &b)) return 0;
        w = RCC_irty(S, RCC_iscmp(n->op) ? n->a->ty : t);
        if (!RCC_iscmp(n->op) && RCC_xoverflows(S, n->op, t, a, b)) return 0;
        *v = RCC_fold(n->op, w, a, b, &ok);
        if (ok && !RCC_iscmp(n->op)) *v = RCC_wrap(S, t, *v);
        return ok;
    }
    return 0;
}
