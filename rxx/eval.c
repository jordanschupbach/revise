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
#define RCC_PBIAS 0x40000000
#define RCC_PSYM 0x20000 /* objects from here on are link symbols */
static int RCC_xisaddr(int64_t v) { return (uint64_t)v >> 50 == 0x1ffd; }
static int RCC_xpobj(int64_t v) { return (int)((uint64_t)v >> 32 & 0x3ffff); }
static int64_t RCC_xpoff(int64_t v) { return (int64_t)((uint64_t)v & 0xffffffffu) - RCC_PBIAS; }
static int64_t RCC_xmkaddr(int obj, int64_t off) { return (int64_t)(RCC_PTAG | (uint64_t)obj << 32 | (uint64_t)(uint32_t)(off + RCC_PBIAS)); }

static void RCC_xcfail(RCC_State *S, const char *why) {
    if (!S->x->why) S->x->why = why;
    longjmp(*S->x->cerr, 1);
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
    } else {
        if (o >= x->nobj) RCC_xcfail(S, "a pointer to an object that no longer exists");
        size = x->obj[o].size;
        m = x->obj[o].p;
        if (x->obj[o].ok) RCC_xcfail(S, "the value of a local variable is not constant");
    }
    if (off < 0 || off + n > size) RCC_xcfail(S, "access outside of an object");
    return m + off;
}

static RCC_Val RCC_xldval(RCC_State *S, int mt, int64_t p) {
    static const uint8_t size[] = {0, 1, 1, 2, 2, 4, 4, 8, 4, 8, 16};
    RCC_Val v;
    const char *m = RCC_xcmem(S, p, mt == RCC_LD ? S->ldsize : size[mt], 0);
    int8_t a; uint8_t b; int16_t c; uint16_t d; int32_t e;
    memset(&v, 0, sizeof v);
    switch (mt) {
    case RCC_I8: memcpy(&a, m, 1); v.i = a; break;
    case RCC_U8: memcpy(&b, m, 1); v.i = b; break;
    case RCC_I16: memcpy(&c, m, 2); v.i = c; break;
    case RCC_U16: memcpy(&d, m, 2); v.i = d; break;
    case RCC_I32: case RCC_U32: memcpy(&e, m, 4); v.i = e; break;
    case RCC_I64: case RCC_F64: memcpy(&v.i, m, 8); break;
    case RCC_F32: memcpy(&v.f, m, 4); break;
    case RCC_LD: memcpy(&v.l, m, sizeof v.l < 16 ? sizeof v.l : 16); break;
    }
    return v;
}

static void RCC_xstval(RCC_State *S, int mt, int64_t p, RCC_Val v) {
    static const uint8_t size[] = {0, 1, 1, 2, 2, 4, 4, 8, 4, 8, 16};
    char *m = RCC_xcmem(S, p, size[mt], 1);
    int32_t e = (int32_t)v.i;
    int16_t c = (int16_t)v.i;
    char a = (char)v.i;
    switch (size[mt]) {
    case 1: *m = a; break;
    case 2: memcpy(m, &c, 2); break;
    case 4: if (mt == RCC_F32) memcpy(m, &v.f, 4); else memcpy(m, &e, 4); break;
    case 8: memcpy(m, &v.i, 8); break;
    default: memset(m, 0, 16); memcpy(m, &v.l, sizeof v.l < 10 ? sizeof v.l : 10); break;
    }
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
        else if (i->a) { memcpy(&r.l, S->sec[S->lsym[i->a].sec].d.p + S->lsym[i->a].val, sizeof r.l < 10 ? sizeof r.l : 10); }
        else r.l = 0;
        return r;
    case RCC_ADDR: memset(&r, 0, sizeof r); r.i = RCC_xmkaddr(RCC_PSYM + i->a, i->imm); return r;
    case RCC_SLOT: memset(&r, 0, sizeof r); r.i = RCC_xmkaddr(k->base + i->a, i->imm); return r;
    case RCC_OUTARG: memset(&r, 0, sizeof r); r.i = RCC_xmkaddr(k->base, i->imm); return r;
    }
    return k->v[v];
}

/* The IR of d, if it may be evaluated. */
static RCC_Func *RCC_xcfn(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *p = d->prim ? d->prim : d;
    if (d->cfn) return d->cfn;
    if (d->sp == RCC_SP_RUNTIME) RCC_xcfail(S, d->name && !strcmp(d->name->name, "__cxa_allocate_exception") ? "an exception is thrown" : "a runtime function is called");
    if (d->autoret) RCC_xneedret(S, d);
    RCC_xattachoml(S, p);
    if (!p->cexpr && !p->implicit && !p->dflt && !p->lam && d->sp != RCC_SP_INVOKER) RCC_xcfail(S, RCC_fmt(S, "'%s' is not constexpr", RCC_xdeclstr(S, p)));
    if (!RCC_xfindbody(S, p)) RCC_xcfail(S, RCC_fmt(S, "'%s' is not defined", RCC_xdeclstr(S, p)));
    if (d->prim) { d->elems = p->elems; d->nelem = p->nelem; if (d->variant == 2) d->parms->next->next = p->parms->next; else d->parms = p->parms; d->ns = p->ns; }
    { RCC_Func *f = RCC_xcompile(S, d); d->cfn = f; return f; }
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
    case RCC_COPY: r = a; if (i->fl & RCC_CEVAL) r.i = 1; break;
    case RCC_NEG: case RCC_NOT: case RCC_SX8: case RCC_ZX8: case RCC_SX16: case RCC_ZX16: case RCC_SX32: case RCC_ZX32: case RCC_TRUNC:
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
        if (!d || d->kind != RCC_D_FUNC) RCC_xcfail(S, "an unknown function is called");
        for (j = 0; j < 8; j++) args[j] = k->v[0];
        for (j = 0; j < n; j++) {
            RCC_Val t = RCC_xcval(S, k, f->arg[first + j].v);
            if (f->arg[first + j].reg >= 0 && f->arg[first + j].reg < 64) regs[f->arg[first + j].reg] = t;
            if (j < 8) args[j] = t;
        }
        if (d->linkc && d->name && !d->cexpr && RCC_xclibcall(S, d->name->name, args, &r)) { if (ty == RCC_I32) r.i = (int32_t)r.i; break; }
        ok = k->base;
        g = RCC_xcfn(S, d);
        RCC_xcall1(S, g, regs, ok, 0, &ret);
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
        r.i = RCC_fold(i->op, RCC_iscmp(i->op) ? i->mt : ty, a.i, b.i, &ok);
        if (!ok) RCC_xcfail(S, i->op >= RCC_DIVS && i->op <= RCC_REMU ? "division by zero" : "an operation is not constant");
        if (RCC_iscmp(i->op)) break;
        if (ty == RCC_I32) r.i = (int32_t)r.i;
    }
    k->v[v] = r;
}

/* Runs f until it returns or reaches the block stop. out: the object with
   its stack arguments. */
static void RCC_xcall1(RCC_State *S, RCC_Func *f, const RCC_Val *regs, int out, int stop, RCC_CRet *ret) {
    struct RCC_XState *x = S->x;
    RCC_CFrame k;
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
    if (mark + f->nslot >= RCC_PSYM) RCC_xcfail(S, "too many objects");
    for (i = 0; i < f->nslot; i++) {
        RCC_Obj *o;
        RCC_GROW(S, x->obj, x->nobj, x->cobj);
        o = &x->obj[x->nobj++];
        o->ok = f->slot[i].esc == 77 && i;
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
            case RCC_PARAM: if (!regs) RCC_xcfail(S, "missing argument"); k.v[v] = regs[q->imm]; continue;
            case RCC_JMP: case RCC_INVOKE: next = bk->succ[0]; break;
            case RCC_BR: next = bk->succ[RCC_xcval(S, &k, q->a).i ? 0 : 1]; break;
            case RCC_SWITCH: { int64_t n = RCC_xcval(S, &k, q->a).i; if (n < 0 || n >= bk->ntab) RCC_xcfail(S, "invalid switch"); next = f->pool[bk->tab + n]; break; }
            case RCC_IGOTO: RCC_xcfail(S, "a computed goto is not constant"); break;
            case RCC_RET:
                ret->n = q->c;
                for (i = 0; i < q->c; i++) { ret->reg[i] = f->arg[q->b + i].reg; ret->v[i] = RCC_xcval(S, &k, f->arg[q->b + i].v); }
                goto done;
            default: x->steps++; RCC_xcins(S, &k, v); continue;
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

typedef struct { jmp_buf jb, *old; int nobj, depth; int64_t steps, max; RCC_CFrame *frame; RCC_CMem *mem; RCC_Soft *soft; } RCC_CSave;

static void RCC_xcfreeto(RCC_State *S, RCC_CMem *to) {
    while (S->x->cmem != to) { RCC_CMem *m = S->x->cmem; S->x->cmem = m->up; free(m->p); free(m); }
}

static void RCC_xcleave(RCC_State *S, RCC_CSave *c) {
    struct RCC_XState *x = S->x;
    RCC_xcfreeto(S, c->mem);
    x->cerr = c->old;
    x->nobj = c->nobj;
    x->cdepth = c->depth;
    x->cframe = c->frame;
    x->maxsteps = c->max;
}

static void RCC_xcenter(RCC_State *S, RCC_CSave *c, int64_t steps) {
    struct RCC_XState *x = S->x;
    c->old = x->cerr;
    c->nobj = x->nobj;
    c->depth = x->cdepth;
    c->frame = x->cframe;
    c->mem = x->cmem;
    c->max = x->maxsteps;
    x->cerr = &c->jb;
    if (!x->nobj) x->nobj = 1; /* number 0 stays unused */
    x->maxsteps = x->steps + steps;
}

/* Runs the current function up to block stop. Returns 0 if it is not constant. */
static int RCC_xrun(RCC_State *S, int stop) {
    RCC_CSave c;
    RCC_CRet r;
    RCC_Fn *fn = S->x->fnstk;
    volatile int ok = 0;
    RCC_xcenter(S, &c, 1 << 24);
    if (!setjmp(c.jb)) { RCC_xcall1(S, S->f, NULL, 0, stop, &r); ok = 1; }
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
    S->x->fn.inceval = 1;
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
    if (!S->cur) { S->x->why = "it never has a value"; return 0; }
    stop = RCC_newblk(S);
    RCC_jmp(S, stop);
    RCC_start(S, stop);
    RCC_xcenter(S, &c, 1 << 25);
    if (!setjmp(c.jb)) {
        int o = S->x->nobj;
        RCC_xcall1(S, S->f, NULL, 0, stop, &r);
        if (size) memcpy(b, S->x->obj[o + s].p, (size_t)size);
        ok = 1;
    }
    while (S->x->fnstk != fn) RCC_xpopfn(S);
    RCC_xcleave(S, &c);
    S->x->fn.cl = m;
    if (ok) ok = RCC_xscanaddr(S, b, size, rel);
    *buf = b;
    return ok;
}

/* Is n a constant, of type t if that is given? Then *g is its value. */
static int RCC_xconstant(RCC_State *S, RCC_Node *n, RCC_Type *t, RCC_Targ *g) {
    char *b;
    RCC_CRel *r;
    int64_t v = 0;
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
    n = RCC_xrval(S, n);
    if (t && n->ty != t && !t->ref && !(RCC_xisclass(n->ty) && t == RCC_xuq(S, n->ty))) n = RCC_xconvert(S, n, RCC_xuq(S, t), 0, "constant");
    if (!t) t = RCC_xisclass(n->ty) || n->ty->ref ? n->ty : n->ty->uq;
    if (t->dep) RCC_error(S, n->loc, "a constant depends on a template parameter");
    g->k = RCC_A_VAL;
    g->ty = t;
    if (n->op == RCC_N_CONST) { g->v = n->u.i; return 1; }
    if ((RCC_xisint(t) || t->isenum) && RCC_xconstval(S, n, &g->v)) { g->v = RCC_wrap(S, t, g->v); return 1; }
    if (t->kind == RCC_VOID) { S->x->why = "it has no value"; return 0; }
    if (!RCC_xconstbytes(S, n, t, &b, &r)) return 0;
    if (RCC_xispmf(t) && !r) { /* null or virtual: named by its declaration, like &C::f */
        int64_t w[2];
        RCC_Cls *c = RCC_xclsof(t->cls);
        int arm = S->arch == RCC_ARM64;
        memcpy(w, b, 16);
        g->k = RCC_A_ADDR;
        if (w[arm] & 1 && w[0] / 8 < c->nvf) g->d = c->vf[w[0] / 8].d;
        return 1;
    }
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

/* Parses a constant expression of integer type. */
static RCC_Node *RCC_xassigncond(RCC_State *S) { return RCC_xassign(S); }

static int64_t RCC_xconstexpr(RCC_State *S) {
    RCC_Targ g;
    RCC_Node *n;
    uint32_t loc = S->tok.loc;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xassigncond(S);
    if (RCC_xisclass(n->ty)) n = RCC_xtoscalar(S, n, 0);
    S->x->cdep = n->ty->dep;
    if (n->ty->dep) g.v = 1; /* explicit(X), alignas(X) and so on in a template: known in each instance */
    else if (!RCC_xconstant(S, n, NULL, &g) || g.k != RCC_A_VAL) RCC_error(S, loc, "expected a constant expression%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
    RCC_xdropfn(S);
    RCC_xpopfn(S);
    return g.v;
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
        if (sz == 4) { memcpy(&f, d->cbuf, 4); l = f; } else if (sz == 8) { memcpy(&e, d->cbuf, 8); l = e; } else memcpy(&l, d->cbuf, sizeof l < 10 ? sizeof l : 10);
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
        *v = RCC_fold(n->op, w, a, b, &ok);
        if (ok && !RCC_iscmp(n->op)) *v = RCC_wrap(S, t, *v);
        return ok;
    }
    return 0;
}
