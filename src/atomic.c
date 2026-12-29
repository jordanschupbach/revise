/* Atomic operations: _Atomic objects, and the __atomic builtins of GCC. Objects of
   1, 2, 4 and 8 bytes are handled with RCC_ATOM instructions, others by functions
   of libatomic, or those in runtime.c. */

enum { RCC_AT_NEW = 1, RCC_AT_WEAK = 2 }; /* the result is the new value; no total order wanted */

static int RCC_atom(RCC_State *S, int op, int mt, int p, int v, int x) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = RCC_ATOM;
    t.ty = (uint8_t)(op == RCC_AT_STORE ? 0 : RCC_valty(mt));
    t.mt = (uint8_t)mt;
    t.a = p;
    t.b = v;
    t.c = x;
    t.imm = op;
    if (S->arch == RCC_X64 && (op == RCC_AT_LOAD || op == RCC_AT_STORE)) {
        if (op == RCC_AT_LOAD) return RCC_load(S, mt, p, 0, RCC_VOL);
        t.imm = RCC_AT_XCHG;
        t.ty = (uint8_t)RCC_valty(mt);
    }
    x = RCC_raw(S, &t);
    return mt < RCC_I32 && op != RCC_AT_STORE ? RCC_intext(S, x, mt) : x;
}

/* The type that carries the bits of a t, or 0 if there is none. */
static int RCC_atomty(RCC_State *S, const RCC_Type *t) {
    int64_t n = RCC_sizeof(S, t);
    return n == 1 ? RCC_U8 : n == 2 ? RCC_U16 : n == 4 ? RCC_I32 : n == 8 ? RCC_I64 : 0;
}

static int RCC_tobits(RCC_State *S, int v, const RCC_Type *t, int mt) {
    if (t->kind >= RCC_ARRAY) return RCC_load(S, mt, v, 0, 0);
    return RCC_isflo(t) ? RCC_op(S, RCC_BITCAST, mt, v, 0, 0) : RCC_intext(S, v, mt);
}

static int RCC_tmpslot(RCC_State *S, const RCC_Type *t) {
    int64_t n = RCC_sizeof(S, t);
    return RCC_slotaddr(S, RCC_newslot(S, RCC_ALIGN(n + !n, (int64_t)8), RCC_alignof(S, t) < 8 ? 8 : RCC_alignof(S, t)));
}

static int RCC_frombits(RCC_State *S, int v, const RCC_Type *t, int mt) {
    if (t->kind >= RCC_ARRAY) { int s = RCC_tmpslot(S, t); RCC_store(S, mt, s, 0, v, 0); return s; }
    return RCC_isflo(t) ? RCC_op(S, RCC_BITCAST, RCC_irty(S, t), v, 0, 0) : RCC_bitwrap(S, RCC_intext(S, v, RCC_memty(S, t)), t);
}

/* name(size, a, b, c or nothing, 5, 5 if cas): the functions for other sizes */
static int RCC_atomlib(RCC_State *S, const char *name, const RCC_Type *t, int a, int b, int c, int cas) {
    int v[6], n = 0;
    v[n++] = RCC_iconst(S, RCC_I64, RCC_sizeof(S, t));
    v[n++] = a;
    v[n++] = b;
    if (c) v[n++] = c;
    v[n++] = RCC_iconst(S, RCC_I32, 5);
    if (cas) v[n++] = RCC_iconst(S, RCC_I32, 5);
    return RCC_libcalln(S, RCC_fmt(S, "__atomic_%s", name), cas ? RCC_BOOL : RCC_VOID, v, n);
}

/* v in memory */
static int RCC_inmem(RCC_State *S, int v, const RCC_Type *t) {
    int s = RCC_tmpslot(S, t);
    if (t->kind >= RCC_ARRAY) RCC_copy(S, RCC_adr(s, 0), RCC_adr(v, 0), RCC_sizeof(S, t), 0);
    else RCC_genstore(S, RCC_adr(s, 0), t, v);
    return s;
}

/* Values are what RCC_gen returns for the unqualified type t. */
static int RCC_atomload(RCC_State *S, int p, const RCC_Type *t) {
    int mt = RCC_atomty(S, t), s;
    if (mt) return RCC_frombits(S, RCC_atom(S, RCC_AT_LOAD, mt, p, 0, 0), t, mt);
    s = RCC_tmpslot(S, t);
    if (RCC_sizeof(S, t)) RCC_atomlib(S, "load", t, p, s, 0, 0);
    return RCC_genload(S, RCC_adr(s, 0), t->uq);
}

static void RCC_atomstore(RCC_State *S, int p, const RCC_Type *t, int v, int weak) {
    int mt = RCC_atomty(S, t);
    if (!mt) { if (RCC_sizeof(S, t)) RCC_atomlib(S, "store", t, p, RCC_inmem(S, v, t), 0, 0); return; }
    v = RCC_tobits(S, v, t, mt);
    if (weak && S->arch == RCC_X64) RCC_store(S, mt, p, 0, v, RCC_VOL);
    else RCC_atom(S, RCC_AT_STORE, mt, p, v, 0);
}

/* Stores v if *p is still *x, and else sets *x. Returns whether it did. */
static int RCC_atomcas(RCC_State *S, int p, const RCC_Type *t, int x, int v) {
    int mt = RCC_atomty(S, t), old, r;
    if (!mt) return RCC_atomlib(S, "compare_exchange", t, p, x, RCC_inmem(S, v, t), 1);
    v = RCC_tobits(S, v, t, mt);
    old = RCC_load(S, mt, x, 0, 0);
    r = RCC_atom(S, RCC_AT_CAS, mt, p, v, old);
    old = RCC_bin(S, RCC_EQ, RCC_I32, r, old);
    RCC_store(S, mt, x, 0, r, 0);
    return old;
}

/* A loop that replaces *p: begins with the old value in slot x, at whose current
   value the caller computes the new one for RCC_atomagain. */
typedef struct { int p, x, loop; } RCC_AtomLoop;

static RCC_AtomLoop RCC_atomloop(RCC_State *S, int p, const RCC_Type *t) {
    RCC_AtomLoop l;
    l.p = RCC_slotaddr(S, RCC_newslot(S, 8, 8));
    RCC_store(S, RCC_I64, l.p, 0, p, 0);
    l.x = RCC_inmem(S, RCC_atomload(S, p, t), t);
    l.loop = RCC_newblk(S);
    RCC_jmp(S, l.loop);
    RCC_start(S, l.loop);
    return l;
}

/* Returns the slot with the new value. */
static int RCC_atomagain(RCC_State *S, RCC_AtomLoop *l, const RCC_Type *t, int v) {
    int n = RCC_inmem(S, v, t), end = RCC_newblk(S);
    RCC_br(S, RCC_atomcas(S, RCC_load(S, RCC_I64, l->p, 0, 0), t, l->x, RCC_genload(S, RCC_adr(n, 0), t->uq)), end, l->loop);
    RCC_start(S, end);
    return n;
}

/* a op= b, a++: n->b has the new value in terms of the node n->c. Returns the value
   of the expression; b was put into a temporary before. */
static int RCC_atomasg(RCC_State *S, RCC_Node *n, int p) {
    RCC_Type *t = n->ty->uq;
    RCC_AtomLoop l = RCC_atomloop(S, p, t);
    int v = RCC_genload(S, RCC_adr(l.x, 0), t);
    n->c->u.r.val = v;
    v = RCC_atomagain(S, &l, t, RCC_gen(S, n->b));
    return RCC_genload(S, RCC_adr(n->op == RCC_N_POSTOP ? l.x : v, 0), t);
}

static int RCC_genatomic(RCC_State *S, RCC_Node *n) {
    static const uint8_t ops[] = {RCC_AND, RCC_OR, RCC_XOR, RCC_AND};
    int op = n->sub, p, v, mt, ty;
    RCC_Type *t;
    RCC_AtomLoop l;
    if (op == RCC_AT_FENCE) { RCC_op(S, RCC_FENCE, 0, 0, 0, 0); return 0; }
    t = n->a->ty->base->uq;
    p = RCC_gen(S, n->a);
    if (op == RCC_AT_LOAD) return RCC_atomload(S, p, t);
    if (op == RCC_AT_CAS) {
        int x = RCC_gen(S, n->c);
        return RCC_atomcas(S, p, t, x, RCC_gen(S, n->b));
    }
    v = RCC_gen(S, n->b);
    if (op == RCC_AT_STORE) { RCC_atomstore(S, p, t, v, (int)n->u.i & RCC_AT_WEAK); return 0; }
    mt = RCC_atomty(S, t);
    if (op == RCC_AT_XCHG) {
        int s;
        if (mt) return RCC_frombits(S, RCC_atom(S, op, mt, p, RCC_tobits(S, v, t, mt), 0), t, mt);
        s = RCC_tmpslot(S, t);
        RCC_atomlib(S, "exchange", t, p, RCC_inmem(S, v, t), s, 0);
        return RCC_genload(S, RCC_adr(s, 0), t);
    }
    ty = RCC_valty(mt);
    if (op == RCC_AT_ADD || op == RCC_AT_SUB) {
        if (op == RCC_AT_SUB) v = RCC_un(S, RCC_NEG, ty, v);
        p = RCC_atom(S, RCC_AT_ADD, mt, p, v, 0);
        return RCC_frombits(S, n->u.i & RCC_AT_NEW ? RCC_bin(S, RCC_ADD, ty, p, v) : p, t, mt);
    }
    { int s = RCC_inmem(S, v, t);
      l = RCC_atomloop(S, p, t);
      v = RCC_bin(S, ops[op - RCC_AT_AND], ty, RCC_genload(S, RCC_adr(l.x, 0), t), RCC_genload(S, RCC_adr(s, 0), t));
      if (op == RCC_AT_NAND) v = RCC_un(S, RCC_NOT, ty, v);
      v = RCC_atomagain(S, &l, t, RCC_intext(S, v, RCC_memty(S, t))); }
    return RCC_genload(S, RCC_adr(n->u.i & RCC_AT_NEW ? v : l.x, 0), t);
}

/* ---- builtins ---- */

/* The builtin whose name follows "__atomic_", with its k arguments as values. */
static RCC_Node *RCC_atomic(RCC_State *S, const char *n, RCC_Node **a, int k, uint32_t loc) {
    static const char *const ops[] = {"load", "store", "exchange", "compare_exchange", "add", "sub", "and", "or", "xor", "nand"};
    RCC_Node *r;
    RCC_Type *t, *tv = &S->types[RCC_VOID], *tb = &S->types[RCC_BOOL], *u;
    int op = -1, i, suffix, fetch = 0;
    size_t l = strlen(n);
    r = RCC_node(S, RCC_N_ATOMIC, tv, k ? a[0] : NULL, NULL);
    r->loc = loc;
    if (!strcmp(n, "thread_fence") || !strcmp(n, "signal_fence")) { r->sub = RCC_AT_FENCE; return r; }
    if (!strcmp(n, "always_lock_free") || !strcmp(n, "is_lock_free")) {
        if (!k || a[0]->op != RCC_N_CONST) RCC_error(S, loc, "size is not constant");
        return RCC_num(S, tb, a[0]->u.i == 1 || a[0]->u.i == 2 || a[0]->u.i == 4 || a[0]->u.i == 8);
    }
    if (!k || a[0]->ty->kind != RCC_PTR) RCC_error(S, loc, "the first argument is not a pointer");
    t = a[0]->ty->base;
    r->u.i = a[k - 1]->op == RCC_N_CONST && a[k - 1]->u.i != 5 ? RCC_AT_WEAK : 0;
    if (!strcmp(n, "test_and_set") || !strcmp(n, "clear")) {
        u = &S->types[RCC_UCHAR];
        r->a = RCC_node(S, RCC_N_CAST, RCC_ptrto(S, u), a[0], NULL);
        r->b = RCC_num(S, u, *n == 't');
        r->sub = *n == 't' ? RCC_AT_XCHG : RCC_AT_STORE;
        if (*n != 't') return r;
        r->ty = u;
        return RCC_cast(S, r, tb);
    }
    suffix = l > 2 && !strcmp(n + l - 2, "_n");
    if (suffix) l -= 2;
    if (!strncmp(n, "fetch_", 6)) { fetch = 1; n += 6; l -= 6; }
    else if (l > 6 && !strncmp(n + l - 6, "_fetch", 6)) { fetch = 2; l -= 6; }
    for (i = 0; i < 10; i++) if (strlen(ops[i]) == l && !strncmp(ops[i], n, l)) op = i;
    if (op < 0) RCC_error(S, loc, "unknown atomic operation");
    r->sub = (uint8_t)op;
    if (k < (op == RCC_AT_CAS ? 5 : op == RCC_AT_LOAD ? 3 - suffix : op >= RCC_AT_ADD || op == RCC_AT_STORE || suffix ? 3 : 4)) RCC_error(S, loc, "too few arguments");
    RCC_needcomplete(S, t, loc);
#define RCC_AT(x) RCC_node(S, RCC_N_DEREF, t->uq, (x), NULL)
    if (op == RCC_AT_CAS) {
        r->ty = tb;
        r->c = a[1];
        r->b = suffix ? RCC_EXT_COERCE(S, a[2], t->uq) : RCC_AT(a[2]);
        return r;
    }
    if (op >= RCC_AT_ADD) {
        if (!RCC_atomty(S, t) || !(RCC_isint(t) || (t->kind == RCC_PTR && op <= RCC_AT_SUB))) RCC_error(S, loc, "invalid type for this atomic operation");
        r->ty = t->uq;
        r->u.i = fetch == 2 ? RCC_AT_NEW : 0;
        r->b = RCC_EXT_COERCE(S, a[1], t->kind == RCC_PTR ? S->t_ptrdiff : t->uq);
        if (t->kind == RCC_PTR && t->quals & RCC_ATOMIC) r->b = RCC_arith(S, RCC_MUL, S->t_ptrdiff, r->b, RCC_cast(S, RCC_sizenode(S, t->base), S->t_ptrdiff)); /* C11's counts elements */
        return r;
    }
    if (op != RCC_AT_LOAD) r->b = suffix ? RCC_EXT_COERCE(S, a[1], t->uq) : RCC_AT(a[1]);
    if (op == RCC_AT_STORE) return r;
    r->ty = t->uq;
    if (suffix) return r;
    r = RCC_node(S, RCC_N_ASSIGN, t->uq, RCC_AT(a[op == RCC_AT_LOAD ? 1 : 2]), r);
    return RCC_node(S, RCC_N_CAST, tv, r, NULL);
#undef RCC_AT
}

static RCC_Node *RCC_sync(RCC_State *S, const char *n, RCC_Node **a, int k, uint32_t loc);

/* A call of the builtin n with k of the 8 arguments that there is room for. */
static RCC_Node *RCC_atomicfn(RCC_State *S, const char *n, RCC_Node **a, int k, uint32_t loc) {
    return n[2] == 'a' ? RCC_atomic(S, n + 9, a, k, loc) : RCC_sync(S, n + 7, a, k, loc);
}

/* The older __sync builtins, whose name follows "__sync_". */
static RCC_Node *RCC_sync(RCC_State *S, const char *n, RCC_Node **a, int k, uint32_t loc) {
    int bool_ = !strncmp(n, "bool_compare", 12);
    const char *and;
    if (!strcmp(n, "synchronize")) return RCC_atomic(S, "thread_fence", a, k, loc);
    if (k < 1 || k > 4 || a[0]->ty->kind != RCC_PTR) RCC_error(S, loc, "wrong arguments");
    if (bool_ || !strncmp(n, "val_compare", 11)) {
        RCC_Node *x, *pre, *r;
        if (k < 3) RCC_error(S, loc, "too few arguments");
        x = RCC_EXT_COERCE(S, a[1], a[0]->ty->base->uq);
        pre = RCC_totemp(S, NULL, &x);
        a[1] = RCC_addrof(S, x);
        a[3] = a[4] = RCC_num(S, &S->types[RCC_INT], 5);
        r = RCC_atomic(S, "compare_exchange_n", a, 5, loc);
        return RCC_then(S, pre, bool_ ? r : RCC_then(S, r, x));
    }
    if (!strncmp(n, "lock_release", 12)) { a[1] = RCC_num(S, &S->types[RCC_INT], 0); a[2] = a[1]; return RCC_atomic(S, "store_n", a, 3, loc); }
    if (k < 2) RCC_error(S, loc, "too few arguments");
    a[2] = RCC_num(S, &S->types[RCC_INT], 5);
    if ((and = strstr(n, "_and_")) != NULL) n = RCC_fmt(S, "%.*s%s", (int)(and - n), n, and + 4); /* fetch_and_add */
    return RCC_atomic(S, !strncmp(n, "lock_test", 9) ? "exchange_n" : n, a, 3, loc);
}
