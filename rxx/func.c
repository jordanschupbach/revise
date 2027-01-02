/* Function bodies: compiling them, and writing the ones that the language
   defines (constructors, destructors, assignment, thunks). Also variables with
   static storage, and the list of everything that must be written out. */


/* ---- library functions ---- */

/* A function of the C++ runtime. sig: result and parameters: v void, n does
   not return, p pointer, i int, l size. */
static RCC_Decl *RCC_xruntime(RCC_State *S, const char *name, const char *sig) {
    RCC_Decl *d = RCC_xspecial(S, name, RCC_D_FUNC, NULL, RCC_SP_RUNTIME);
    RCC_Field f[8];
    int i;
    RCC_Type *r;
    if (d->ty) return d;
    memset(f, 0, sizeof f);
    for (i = 1; sig[i]; i++) {
        f[i].ty = sig[i] == 'p' ? S->t_voidp : sig[i] == 'i' ? RCC_INT_T(S) : S->t_size;
        f[i].bitw = -1;
        f[i].next = sig[i + 1] ? &f[i + 1] : NULL;
    }
    r = *sig == 'p' ? S->t_voidp : *sig == 'i' ? RCC_INT_T(S) : *sig == 'l' ? S->t_size : RCC_VOID_T(S);
    d->ty = RCC_xfunc(S, r, i > 1 ? &f[1] : NULL, 0, 0, 0);
    if (*sig == 'n') { RCC_Type *t = RCC_alloc(S, &S->perm, sizeof *t); *t = *d->ty; t->noret = 1; d->ty = t; }
    d->nothrow = !strcmp(name, "__cxa_throw") || !strcmp(name, "__cxa_rethrow") || !strcmp(name, "__cxa_end_catch") || !strcmp(name, "__cxa_bad_cast") ||
                 !strcmp(name, "__cxa_bad_typeid") || !strcmp(name, "__cxa_throw_bad_array_new_length") || !strcmp(name, "__cxa_guard_acquire") ? 2 : 1;
    return d;
}

static RCC_Decl *RCC_xlibdecl(RCC_State *S, const char *name) { /* "strlen" for __builtin_strlen */
    RCC_Name *n = RCC_xentry(S, S->x->glob, RCC_intern(S, name), 0);
    RCC_Fl *f;
    RCC_Sym *y;
    RCC_Decl *d;
    for (f = n ? n->fn : NULL; f; f = f->next) if (f->d->linkc) return f->d;
    y = RCC_intern(S, name);
    d = RCC_xclib(S, y);
    return d;
}

/* ---- what a function is ---- */

static void RCC_xbindparms(RCC_State *S, RCC_Decl *d) { /* makes the names of the parameters visible */
    RCC_Field *p;
    int i, k;
    for (p = RCC_xparms(d); p; p = p->next) if (p->d) { p->d->lc = S->x->c.lc; p->d->scope = 1; if (p->name) RCC_bind(S, p->name, p->d, 0); }
    for (i = 0; i < d->nelem; i++) {
        RCC_Decl *e = d->elems[i];
        e->lc = S->x->c.lc;
        for (k = 0; k < e->nelem; k++) e->elems[k]->lc = S->x->c.lc;
        if (e->name) RCC_bind(S, e->name, e, 0);
        S->x->c.npack++;
    }
    S->x->serial++;
}

/* Can d throw? */
static int RCC_xnothrowfn(RCC_State *S, RCC_Decl *d) {
    RCC_Cls *c;
    int r = 0;
    if (d->prim) d = d->prim;
    if (d->nothrow) return d->nothrow == 1;
    if (!d->ty) return 0;
    d->nothrow = 1; /* while working it out */
    c = d->meth && d->sc->kind == RCC_S_CLASS ? d->sc->cls : NULL;
    if (d->ty->scoped && !d->inherit) r = 1;
    else if (d->ck == RCC_CK_CMP && !d->nxtok) { RCC_xcheckcmp(S, d); r = d->cmpst != 2; }
    else if (d->nxtok) {
        RCC_Cx k;
        RCC_Targ g;
        RCC_Node *n;
        RCC_Decl *in = S->x->c.infn;
        RCC_xenter(S, &k, d->ns ? d->ns : d->sc, d->nxtok);
        RCC_xnewlctx(S, S->x->c.lc);
        S->x->c.infn = in;
        if (c) S->x->c.thisty = RCC_xqual(S, c->ty, d->ty->fq & 3);
        RCC_xbindparms(S, d);
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        n = RCC_xbool(S, RCC_xexpr(S));
        if (!RCC_xconstant(S, n, S->x->t_bool, &g)) RCC_error(S, d->nxtok->loc, "noexcept operand is not constant");
        r = g.v != 0;
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        RCC_xrestorecx(S, &k);
    } else if (c && (d->inherit || d->sp == RCC_SP_DTOR || d->implicit || d->dflt) && (d->sp || d->ck) && d->sp != RCC_SP_CONV) { /* depends on the parts */
        RCC_Field *f;
        int ck = d->inherit ? 9 : d->ck;
        r = !d->inherit || d->ty->scoped || RCC_xnothrowfn(S, d->inherit);
        for (f = c->ty->rec->fields; f && r; f = f->next) {
            RCC_Type *t = f->ty;
            RCC_Cls *m;
            RCC_Decl *e = NULL;
            while (t->kind == RCC_ARRAY) t = t->base;
            m = RCC_xclsof(t);
            if (ck == 9 && f->def) { int th = S->x->c.throws; S->x->c.throws = 0; RCC_xpushfn(S); RCC_xevalfn(S); RCC_xnsdmi(S, c, f, RCC_num(S, RCC_xptr(S, c->ty), 0), 0); RCC_xdropfn(S); RCC_xpopfn(S); if (S->x->c.throws) r = 0; S->x->c.throws = th; continue; }
            if (!m || t->ref || !m->ty->rec->complete || (d->inherit && m == d->inherit->sc->cls)) continue;
            RCC_xdeclimplicit(S, m);
            if (d->sp == RCC_SP_DTOR) e = m->dtor;
            else if (ck == 9) { if (m->ctors) e = RCC_xfindck(S, m, 0, 9); }
            else {
                int asg = d->sp != RCC_SP_CTOR;
                e = RCC_xfindck(S, m, asg, d->ck);
                if ((!e || e->del) && d->ck == 11) e = RCC_xfindck(S, m, asg, 10);
            }
            if (e && !RCC_xnothrowfn(S, e)) r = 0;
        }
    } else if (d->sp == RCC_SP_INVOKER || d->sp == RCC_SP_THUNK) r = RCC_xnothrowfn(S, d->alt);
    d->nothrow = (uint8_t)(r ? 1 : 2);
    return r;
}

/* Finds the body of a function, which may be defined outside of its class or
   after the template was first used. */
static int RCC_xfindbody(RCC_State *S, RCC_Decl *d) {
    if (d->inherit) return 1;
    RCC_xattachoml(S, d);
    if (d->from && !d->tmplt && !d->del) {
        RCC_Decl *t = d->from->d;
        if (t->sc && t->sc->kind == RCC_S_CLASS && !d->from->body) { RCC_xattachoml(S, t); }
        if (d->from->body && !d->from->lambda && d->start != d->from->tok) { /* the definition may use other names */
            RCC_Cx k;
            RCC_Decl *n;
            RCC_Scp *sc = RCC_xtscope(S, d->from, d->targs, d->from->sc);
            RCC_Soft *soft = S->x->soft;
            S->x->soft = NULL;
            RCC_xenter(S, &k, sc, d->from->tok);
            n = RCC_xfnspec(S, t, d->targs, d->ntargs, sc);
            RCC_xrestorecx(S, &k);
            S->x->soft = soft;
            { RCC_Field *p, *q; for (p = n->parms, q = d->parms; p && q; p = p->next, q = q->next) if (!p->def) p->def = q->def; }
            d->parms = n->parms;
            d->elems = n->elems;
            d->nelem = n->nelem;
            d->ns = sc;
            d->is_inline |= n->is_inline;
            d->cexpr |= n->cexpr;
            if (!d->nxtok) d->nxtok = n->nxtok;
            d->start = d->from->tok;
        }
        d->btok = d->from->body;
    }
    if (d->sp == RCC_SP_THUNK || d->sp == RCC_SP_INVOKER || d->sp == RCC_SP_INITFN || d->sp == RCC_SP_CORO || d->inherit) return 1;
    if (d->alt && d->sp == RCC_SP_CONV) return 1;
    return d->btok || ((d->dflt || d->implicit == 1) && !d->del && (d->sp || d->ck));
}

/* ---- objects under construction ---- */

/* The part of the table of vtables for the base B at off, inside of the
   constructor or destructor of a D. */
static RCC_Node *RCC_xvttarg(RCC_State *S, RCC_Cls *D, const RCC_Cls *B, int64_t off) {
    RCC_Node *n;
    if (S->x->fn.vttd) {
        n = RCC_node(S, RCC_N_VAR, S->t_voidp, NULL, NULL);
        n->u.d = S->x->fn.vttd;
    } else {
        n = RCC_node(S, RCC_N_VAR, S->t_voidp, NULL, NULL);
        n->u.d = RCC_xvtt(S, D);
        n = RCC_node(S, RCC_N_ADDR, S->t_voidp, n, NULL);
    }
    return RCC_xoffset(S, n, RCC_xvttat(S, D, B, off, 1), S->t_voidp);
}

/* Calls the constructor or destructor d for the base at v. */
static void RCC_xcallbase(RCC_State *S, RCC_Decl *d, int v, int64_t off, RCC_Node *args) {
    RCC_Cls *b = d->sc->cls;
    RCC_Node *self = RCC_xval(S, v, RCC_xptr(S, b->ty));
    if (b->nvb) { self->next = RCC_xvttarg(S, S->x->fn.curcls, b, off); self->next->next = args; }
    else self->next = args;
    RCC_xcallv(S, RCC_xvariant(S, d, 2), self);
}

typedef struct { const RCC_Cls *seen[64]; int n; } RCC_VpSeen;

static void RCC_xvptr1(RCC_State *S, RCC_Cls *l, RCC_Cls *c, int64_t off, const RCC_Cls *nearest, int64_t rel, int prim, RCC_VpSeen *vs) {
    int i;
    if (!prim) {
        int self = RCC_slotaddr(S, S->x->fn.thisd->slot), p = RCC_load(S, RCC_I64, self, 0, 0), v;
        if (S->x->fn.vttd && (c->nvb || nearest)) { /* from the table that was passed */
            v = RCC_load(S, RCC_I64, RCC_slotaddr(S, S->x->fn.vttd->slot), 0, 0);
            v = RCC_load(S, RCC_I64, v, c == l ? 0 : RCC_xvttat(S, l, c, off, 2), 0);
            if (nearest) { /* where the virtual base is depends on the whole object */
                int t = RCC_load(S, RCC_I64, p, 0, 0);
                t = RCC_load(S, RCC_I64, t, RCC_xvboff(S, l, (RCC_Cls *)(uintptr_t)nearest), 0);
                p = RCC_bin(S, RCC_ADD, RCC_I64, p, t);
                off = rel;
            }
        } else v = RCC_symaddr(S, RCC_link(S, RCC_xvtable(S, l)), RCC_xapat(RCC_xbuildvt(S, l, 0, l), c, off));
        RCC_store(S, RCC_I64, p, off, v, 0);
    }
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (!b->dyn) continue;
        if (c->base[i].virt) {
            if (!RCC_xonce(vs->seen, &vs->n, b)) continue;
            RCC_xvptr1(S, l, b, RCC_xvbof(l, b), b, 0, 0, vs);
        } else RCC_xvptr1(S, l, b, off + c->base[i].off, nearest, rel + c->base[i].off, b == c->pbase && !c->pvirt, vs);
    }
}

/* Sets the vtable pointers of *this. */
static void RCC_xsetvptrs(RCC_State *S, RCC_Cls *c) {
    RCC_VpSeen vs;
    vs.n = 0;
    if (c->dyn) RCC_xvptr1(S, c, c, 0, NULL, 0, 0, &vs);
}

static RCC_Node *RCC_xself(RCC_State *S, RCC_Cls *c) { return RCC_xderef(S, RCC_xownthis(S), c->ty, 1); }

/* ---- constructors ---- */

typedef struct { RCC_Decl *f; RCC_Type *base; RCC_Tok *at; int pidx; } RCC_MInit;

/* Generates the value n of a base class at v. */
static void RCC_xinitbase(RCC_State *S, RCC_Node *n, RCC_Cls *b, int64_t off) {
    int v = RCC_addk(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, S->x->fn.thisd->slot), 0, 0), off);
    RCC_Clean *m = S->x->fn.cl;
    if (n->op == RCC_N_XCTOR) {
        if (n->sub) RCC_xclear(S, RCC_adr(v, 0), b->ty, b->nvsize);
        RCC_xcallbase(S, n->u.d, v, off, n->b);
    } else if (n->op != RCC_N_XZERO && n->op != RCC_N_CAST && n->op != RCC_N_XAGG && b->nvsize != RCC_sizeof(S, b->ty) && (b->ntcopy || b->ntmove)) {
        /* made elsewhere, since it could overwrite what lives in the tail, and moved */
        RCC_xinitbase(S, RCC_xconstruct(S, b->ty, RCC_xtemp(S, n), RCC_I_DIRECT, 0), b, off);
    } else if (n->op == RCC_N_XZERO) RCC_xclear(S, RCC_adr(v, 0), b->ty, b->empty ? 0 : b->nvsize);
    else if (n->op == RCC_N_CAST || b->nvsize != RCC_sizeof(S, b->ty)) { /* a copy; the tail may hold something else */
        RCC_Adr a = RCC_genaddr(S, n->op == RCC_N_CAST ? n->a : RCC_xtemp(S, n));
        v = RCC_addk(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, S->x->fn.thisd->slot), 0, 0), off);
        if (!b->empty && S->cur) RCC_copy(S, RCC_adr(v, 0), a, b->nvsize, RCC_EXT_WIDE(S, b->ty));
    } else RCC_xgeninto(S, n, RCC_adr(v, 0));
    RCC_xpopclean(S, m);
}

/* After a part of *this is complete: it is destroyed if the rest fails. */
static void RCC_xguardpart(RCC_State *S, RCC_Type *t, int64_t off, int base, int ehonly) {
    RCC_Clean *c;
    if (ehonly && !S->x->fn.ehon) return;
    if (!RCC_xhasdtor(S, t) || !S->cur) return;
    c = RCC_xpush(S, RCC_CL_DTOR);
    c->slot = S->x->fn.thisd->slot;
    c->ind = 1;
    c->off = off;
    c->ty = RCC_xuq(S, t);
    c->ehonly = (uint8_t)ehonly;
    if (base) { c->fn = RCC_xdtorof(S, t); c->base = 1; }
}

/* The value that the initializer at the current token gives a t. */
static RCC_Node *RCC_xmeminit(RCC_State *S, RCC_Type *t, uint32_t loc) {
    if (S->tok.k == '(' && RCC_LA(S, 1) == ')') return RCC_xvalueinit(S, t, loc);
    return RCC_xparseinit(S, &t, loc);
}

/* The anonymous union f of class in, inside the one of via; and as a node. */
static RCC_Decl *RCC_xanondecl(RCC_State *S, RCC_Cls *in, RCC_Field *f, RCC_Decl *via) {
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_FIELD, NULL, f->ty);
    d->sc = in->sc;
    d->fld = f;
    d->alt = via;
    return d;
}

static RCC_Node *RCC_xanonmember(RCC_State *S, RCC_Node *obj, RCC_Field *f, int64_t off) {
    RCC_Node *n = RCC_node(S, RCC_N_MEMBER, RCC_xuq(S, f->ty), obj, RCC_num(S, S->t_size, f->off + off));
    n->u.fld = f;
    return n;
}

static RCC_Node *RCC_xcaptured(RCC_State *S, RCC_Node *obj, RCC_Field *f) { /* a member of a closure: it has no name */
    RCC_Type *t = f->ty;
    RCC_Node *r = RCC_node(S, RCC_N_MEMBER, t->ref ? RCC_xptr(S, t->base) : RCC_xqual(S, t, RCC_xcv(obj->ty)), obj, RCC_num(S, S->t_size, f->off));
    r->u.fld = f;
    r->sub2 = (uint8_t)RCC_xvc(obj);
    return t->ref ? RCC_xderef(S, r, t->base, 1) : r;
}

static void RCC_xinitfield(RCC_State *S, RCC_Cls *c, RCC_Decl *fd, RCC_Field *f, RCC_Node *n) {
    RCC_Clean *m = S->x->fn.cl;
    RCC_Node *l;
    RCC_Adr a;
    int v;
    if (fd) { /* through anonymous unions, if need be */
        RCC_Type *t = f->ty;
        l = RCC_xself(S, c);
        l = RCC_xfieldof(S, l, fd, 0);
        if (t->ref) l = l->a;
        l->ty = t->ref ? RCC_xptr(S, t->base) : RCC_xuq(S, t);
    } else { l = RCC_node(S, RCC_N_MEMBER, f->ty->ref ? RCC_xptr(S, f->ty->base) : RCC_xuq(S, f->ty), RCC_xself(S, c), RCC_num(S, S->t_size, f->off)); l->u.fld = f; }
    if (f->ty->ref) {
        v = RCC_gen(S, RCC_xaddr(S, n, f->ty));
        a = RCC_genaddr(S, l);
        if (S->cur) RCC_store(S, RCC_I64, a.v, a.off, v, 0);
    } else if (!RCC_xisvalue(n)) {
        v = RCC_gen(S, n);
        a = RCC_genaddr(S, l);
        if (S->cur) RCC_genstore(S, a, l->ty, v);
    } else {
        a = RCC_genaddr(S, l);
        RCC_xgeninto(S, n, a);
    }
    RCC_xpopclean(S, m);
}

/* Fields of c, and of the anonymous unions inside, in order. src: the object
   that a defaulted constructor copies. */
static void RCC_xinitfields(RCC_State *S, RCC_Cls *c, RCC_Cls *in, RCC_Decl *via, RCC_MInit *v, int nv, RCC_Node *src, int64_t off) {
    RCC_Field *f;
    int i, done = 0;
    for (f = in->ty->rec->fields; f; f = f->next) {
        RCC_Decl *fd = NULL;
        RCC_Node *n = NULL;
        if (f->isbase || (!f->name && f->bitw >= 0)) continue;
        if (!f->name && !in->lambda) { /* anonymous */
            RCC_Cls *u = RCC_xclsof(f->ty);
            RCC_Decl *d;
            if (!u) continue;
            if (src && u->isunion) { RCC_copy(S, RCC_genaddr(S, RCC_xanonmember(S, RCC_xself(S, c), f, off)), RCC_genaddr(S, RCC_xanonmember(S, src, f, off)), RCC_sizeof(S, f->ty), 0); continue; }
            d = RCC_xanondecl(S, in, f, via);
            RCC_xinitfields(S, c, u, d, v, nv, src, off + f->off);
            continue;
        }
        fd = f->name && RCC_xentry(S, c->sc, f->name, 0) ? RCC_xentry(S, c->sc, f->name, 0)->d : NULL;
        if (fd && (fd->kind != RCC_D_FIELD || fd->fld != f)) fd = NULL;
        for (i = 0; i < nv; i++) if (v[i].f && v[i].f->fld == f) break;
        if (i < nv) {
            int old = S->x->c.pidx;
            RCC_xseek(S, v[i].at);
            if (v[i].pidx >= 0) S->x->c.pidx = v[i].pidx;
            n = RCC_xmeminit(S, f->ty, S->tok.loc);
            S->x->c.pidx = old;
        } else if (src) {
            RCC_Node *s;
            if (in->isunion) continue;
            s = fd ? RCC_xfieldof(S, src, fd, 0) : RCC_xcaptured(S, src, f);
            if (f->ty->ref) n = f->ty->ref == 2 ? RCC_xderef(S, RCC_xaddr(S, s, NULL), s->ty, 2) : s;
            else if (f->ty->kind == RCC_ARRAY) n = RCC_xcopyarray(S, s, RCC_I_DIRECT, 0);
            else n = RCC_xconstruct(S, RCC_xuq(S, f->ty), s, RCC_I_DIRECT, 0);
        } else if (in->isunion) {
            int k, any = done;
            RCC_Field *g;
            for (k = 0; k < nv; k++) for (g = in->ty->rec->fields; g; g = g->next) any |= v[k].f && v[k].f->fld == g;
            if (any || !f->def) continue;
            n = RCC_xnsdmi(S, c, f, RCC_xownthis(S), S->x->fn.bodyloc);
        } else if (f->def) n = RCC_xnsdmi(S, c, f, RCC_xownthis(S), S->x->fn.bodyloc);
        else {
            if (f->ty->ref) RCC_error(S, S->curfn->loc, "reference member '%s' is not initialized", f->name->name);
            n = RCC_xdefaultinit(S, RCC_xuq(S, f->ty), S->curfn->loc);
        }
        done = 1;
        if (n) RCC_xinitfield(S, c, fd, f, n);
        if (!in->isunion && !f->ty->ref) RCC_xguardpart(S, f->ty, off + f->off, 0, 1);
    }
}

/* The start of a constructor: initializers, bases and members. */
static void RCC_xctorstart(RCC_State *S, RCC_Decl *d, RCC_Node *src) {
    RCC_Cls *c = d->sc->cls;
    RCC_MInit small[64], *v = small;
    int nv = 0, cap = 64, i, k, self = -1, *order;
    RCC_Tok *after;
    uint32_t loc = d->loc;
    S->x->fn.bodyloc = 0;
    if (S->tok.k == ':') {
        RCC_next(S);
        do {
            RCC_Tok *p = RCC_POS(S), *e = p;
            int n = -1, old = S->x->c.pidx;
            while (e->k != '(' && e->k != '{') e = e->k == '<' ? RCC_xangle(e) : e + 1;
            e += e->len + 1;
            if (e->k == RCC_T_ELLIPSIS) n = RCC_xpackn(S, p, e++);
            for (k = 0; k < (n < 0 ? 1 : n); k++) {
                RCC_Id id;
                RCC_Name *m = NULL;
                RCC_xseek(S, p);
                if (n >= 0) S->x->c.pidx = k;
                if (nv == cap) { RCC_MInit *w = RCC_alloc(S, &S->tmp, (size_t)cap * 2 * sizeof *w); memcpy(w, v, (size_t)cap * sizeof *w); v = w; cap *= 2; }
                memset(&v[nv], 0, sizeof *v);
                if (S->tok.k == RCC_T_ID && (RCC_LA(S, 1) == '(' || RCC_LA(S, 1) == '{')) m = RCC_xentry(S, c->sc, S->tok.u.id, 0);
                if (m && m->d && m->d->kind == RCC_D_FIELD) { v[nv].f = m->d; RCC_next(S); if (S->tok.k == '{') RCC_XSINCE(S->tok.loc, 2011, "braces around an initial value"); }
                else {
                    if (S->tok.k == RCC_K_typename) RCC_next(S);
                    if (!RCC_xid(S, &id, RCC_ID_TYPENAME, NULL, NULL) || !id.ty) RCC_error(S, p->loc, "expected a member or base class");
                    v[nv].base = RCC_xuq(S, id.ty);
                    if (v[nv].base == c->ty) { self = nv; RCC_XSINCE(p->loc, 2011, "a constructor that calls another one"); }
                }
                v[nv].pidx = n >= 0 ? k : -1;
                v[nv++].at = RCC_POS(S);
            }
            S->x->c.pidx = old;
            RCC_xseek(S, e);
        } while (RCC_accept(S, ','));
    }
    after = RCC_POS(S);
    S->x->fn.bodyloc = nv ? after[-1].loc : after->loc;
    if (self >= 0) { /* another constructor does the work */
        RCC_Node *n;
        RCC_xseek(S, v[self].at);
        n = RCC_xmeminit(S, c->ty, loc);
        if (n->op == RCC_N_XCTOR && S->x->fn.vttd) {
            RCC_Clean *m = S->x->fn.cl;
            RCC_Node *o = RCC_xownthis(S), *t = RCC_node(S, RCC_N_VAR, S->t_voidp, NULL, NULL);
            t->u.d = S->x->fn.vttd;
            o->next = t;
            t->next = n->b;
            RCC_xcallv(S, RCC_xvariant(S, n->u.d, 2), o);
            RCC_xpopclean(S, m);
        } else {
            RCC_Clean *m = S->x->fn.cl;
            RCC_xgeninto(S, n, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, S->x->fn.thisd->slot), 0, 0), 0));
            RCC_xpopclean(S, m);
        }
        RCC_xguardpart(S, c->ty, 0, S->x->fn.vttd != NULL, 1);
        RCC_xseek(S, after);
        return;
    }
    order = RCC_alloc(S, &S->tmp, (size_t)(c->nvb + 1) * sizeof *order);
    i = 0;
    RCC_xvborder(c, c, order, &i);
    for (k = 0; k < 2; k++) { /* virtual bases first */
        if (k && c->nvb && nv) RCC_xsetvptrs(S, c); /* *this may be converted to one of them from now on */
        for (i = 0; i < (k ? c->nbase : c->nvb); i++) {
            RCC_Base *b = k ? &c->base[i] : &c->vb[order[i]];
            RCC_Cls *bc = RCC_xclsof(b->ty);
            RCC_Node *n = NULL;
            int j;
            if (k ? b->virt : d->variant == 2) continue;
            for (j = 0; j < nv && v[j].base != b->ty; j++) {}
            if (j < nv) {
                int old = S->x->c.pidx, ab = bc->abstract;
                bc->abstract = 0;
                RCC_xseek(S, v[j].at);
                if (v[j].pidx >= 0) S->x->c.pidx = v[j].pidx;
                n = RCC_xmeminit(S, b->ty, S->tok.loc);
                bc->abstract = (uint8_t)ab;
                S->x->c.pidx = old;
            } else if (d->inherit && d->inherit->sc->cls == bc) { /* passes its arguments on */
                RCC_Decl *to = d->inherit;
                RCC_Node *args = NULL, **pa = &args, *a;
                RCC_Field *p;
                if (to->tm) to = RCC_xapplyargs(S, to, d->targs, d->ntargs);
                for (p = RCC_xparms(d); p; p = p->next) {
                    a = RCC_xvarnode(S, p->d, loc);
                    if (p->ty->ref != 1) a = RCC_xderef(S, RCC_xaddr(S, a, NULL), a->ty, 2);
                    *pa = a;
                    pa = &a->next;
                }
                n = RCC_xmkctor(S, b->ty, to, args, loc);
                if (n->op == RCC_N_XCTOR) for (p = RCC_xparms(d), pa = &n->b; p && *pa; p = p->next, pa = &(*pa)->next) if (!p->ty->ref && RCC_xisclass(p->ty) && p->ty->rec->byref) { /* the same object, not a copy */
                    a = RCC_xvarnode(S, p->d, loc);
                    a->next = (*pa)->next;
                    *pa = a;
                }
            } else if (src) {
                int ab = bc->abstract;
                bc->abstract = 0;
                n = RCC_xbaselv(S, src, RCC_xqual(S, b->ty, RCC_xcv(src->ty)), loc);
                n = RCC_xconstruct(S, b->ty, n, RCC_I_DIRECT, loc);
                bc->abstract = (uint8_t)ab;
            } else {
                int ab = bc->abstract;
                bc->abstract = 0;
                n = RCC_xdefaultinit(S, b->ty, loc);
                bc->abstract = (uint8_t)ab;
            }
            if (n) RCC_xinitbase(S, n, bc, b->off);
            RCC_xguardpart(S, b->ty, b->off, 1, 1);
        }
    }
    RCC_xsetvptrs(S, c);
    RCC_xinitfields(S, c, c, NULL, v, nv, src, 0);
    RCC_xseek(S, after);
}

/* The object that a copying or moving function gets. */
static RCC_Node *RCC_xsource(RCC_State *S, RCC_Decl *d) {
    RCC_Field *p = RCC_xownparms(d);
    RCC_Node *n = RCC_xvarnode(S, p->d, d->loc);
    if (d->ck == 11) n = RCC_xderef(S, RCC_xaddr(S, n, NULL), n->ty, 2);
    return n;
}

/* An assignment operator that the compiler writes. */
static void RCC_xsynthassign(RCC_State *S, RCC_Decl *d) {
    RCC_Cls *c = d->sc->cls;
    RCC_Node *src = RCC_xsource(S, d), *l, *r;
    RCC_Field *f;
    int i;
    if (c->isunion || (d->ck == 10 ? !c->ntcasg : !c->ntmasg)) {
        if (!c->empty) RCC_copy(S, RCC_genaddr(S, RCC_xself(S, c)), RCC_genaddr(S, src), c->nvsize, RCC_EXT_WIDE(S, c->ty));
    } else {
        for (i = 0; i < c->nbase; i++) {
            RCC_Cls *b = RCC_xclsof(c->base[i].ty);
            l = RCC_xbaselv(S, RCC_xself(S, c), b->ty, d->loc);
            r = RCC_xbaselv(S, src, RCC_xqual(S, b->ty, RCC_xcv(src->ty)), d->loc);
            if (!(d->ck == 10 ? b->ntcasg : b->ntmasg)) { if (!b->empty) RCC_copy(S, RCC_genaddr(S, l), RCC_genaddr(S, r), b->nvsize, RCC_EXT_WIDE(S, b->ty)); }
            else RCC_xfullexpr(S, RCC_xassignto(S, l, r, d->loc));
        }
        for (f = c->ty->rec->fields; f; f = f->next) {
            RCC_Name *n;
            if (f->isbase || (!f->name && f->bitw >= 0)) continue;
            if (!f->name) {
                RCC_copy(S, RCC_genaddr(S, RCC_xanonmember(S, RCC_xself(S, c), f, 0)), RCC_genaddr(S, RCC_xanonmember(S, src, f, 0)), RCC_sizeof(S, f->ty), 0);
                continue;
            }
            n = RCC_xentry(S, c->sc, f->name, 0);
            l = RCC_xfieldof(S, RCC_xself(S, c), n->d, d->loc);
            r = RCC_xfieldof(S, src, n->d, d->loc);
            if (f->ty->kind == RCC_ARRAY) RCC_xassignarray(S, l, r, d->ck == 11, d->loc);
            else RCC_xfullexpr(S, RCC_xassignto(S, l, r, d->loc));
        }
    }
    RCC_xreturn(S, RCC_xself(S, c), d->loc);
}

/* An array value whose elements are copied or moved from the array n. */
static RCC_Node *RCC_xcopyarray(RCC_State *S, RCC_Node *n, int fl, uint32_t loc) {
    RCC_Type *t = RCC_xuq(S, n->ty), *el = t->base;
    RCC_Node *r, **pe, *e;
    int64_t i, sz;
    int cp = RCC_xvc(n) == 2 ? 11 : 10;
    RCC_Type *b = el;
    while (b->kind == RCC_ARRAY) b = b->base;
    if (!RCC_xisclass(b) || !(cp == 10 ? RCC_xclsof(b)->ntcopy : RCC_xclsof(b)->ntmove)) return RCC_node(S, RCC_N_CAST, t, n, NULL);
    r = RCC_node(S, RCC_N_XAGG, t, NULL, NULL);
    pe = &r->b;
    sz = RCC_sizeof(S, el);
    for (i = 0; i < t->len; i++) {
        RCC_Node *s = RCC_xsubscript(S, n, RCC_num(S, S->t_size, i), loc);
        s = RCC_xderef(S, RCC_xaddr(S, s, NULL), s->ty, cp == 11 ? 2 : 1);
        e = RCC_node(S, RCC_N_XELT, el, el->kind == RCC_ARRAY ? RCC_xcopyarray(S, s, fl, loc) : RCC_xconstruct(S, RCC_xuq(S, el), s, fl, loc), NULL);
        e->u.i = i * sz;
        *pe = e;
        pe = &e->next;
    }
    return r;
}

static void RCC_xassignarray(RCC_State *S, RCC_Node *l, RCC_Node *r, int move, uint32_t loc) {
    int64_t i, n = l->ty->len;
    RCC_Type *b = l->ty;
    while (b->kind == RCC_ARRAY) b = b->base;
    if (!RCC_xisclass(b) || !(move ? RCC_xclsof(b)->ntmasg : RCC_xclsof(b)->ntcasg)) { RCC_copy(S, RCC_genaddr(S, l), RCC_genaddr(S, r), RCC_sizeof(S, l->ty), RCC_EXT_WIDE(S, l->ty)); return; }
    for (i = 0; i < n; i++) {
        RCC_Node *a = RCC_xsubscript(S, l, RCC_num(S, S->t_size, i), loc), *c = RCC_xsubscript(S, r, RCC_num(S, S->t_size, i), loc);
        c = RCC_xderef(S, RCC_xaddr(S, c, NULL), c->ty, move ? 2 : 1);
        if (a->ty->kind == RCC_ARRAY) RCC_xassignarray(S, a, c, move, loc);
        else RCC_xfullexpr(S, RCC_xassignto(S, a, c, loc));
    }
}

/* A destructor destroys the parts of the object when it ends. */
static void RCC_xdtorstart(RCC_State *S, RCC_Decl *d) {
    RCC_Cls *c = d->sc->cls;
    RCC_Field *f;
    int i, n = 0, *order = RCC_alloc(S, &S->tmp, (size_t)(c->nvb + 1) * sizeof *order);
    RCC_xsetvptrs(S, c);
    RCC_xvborder(c, c, order, &n);
    if (d->variant != 2) for (i = 0; i < c->nvb; i++) RCC_xguardpart(S, c->vb[order[i]].ty, c->vb[order[i]].off, 1, 0);
    for (i = 0; i < c->nbase; i++) if (!c->base[i].virt) RCC_xguardpart(S, c->base[i].ty, c->base[i].off, 1, 0);
    if (!c->isunion) for (f = c->ty->rec->fields; f; f = f->next) if (!f->isbase && !f->ty->ref && !(f->bitw >= 0) && !(!f->name && RCC_xclsof(f->ty) && RCC_xclsof(f->ty)->isunion)) RCC_xguardpart(S, f->ty, f->off, 0, 0);
}

/* ---- small functions made from other ones ---- */

static RCC_Node *RCC_xpassparms(RCC_State *S, RCC_Field *p) { /* the parameters as arguments, unchanged */
    RCC_Node *first = NULL, **pa = &first, *a;
    for (; p; p = p->next) {
        a = RCC_node(S, RCC_N_VAR, p->ty->ref ? RCC_xptr(S, p->ty->base) : p->ty, NULL, NULL);
        a->u.d = p->d;
        *pa = a;
        pa = &a->next;
    }
    return first;
}

static void RCC_xforward(RCC_State *S, RCC_Decl *to, RCC_Node *args, RCC_Type *ret) {
    RCC_Pass p;
    int v;
    RCC_Type *t = to->ty->base;
    RCC_passret(S, t, &p);
    if (p.ref) S->calldest = RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0);
    v = RCC_xcallv(S, to, args);
    S->calldest = 0;
    if (!S->cur) return;
    if (t->kind == RCC_VOID) { RCC_retval(S, NULL); return; }
    if (p.ref) { RCC_xretmem(S); return; }
    if (ret) { /* a covariant result, which may be null */
        RCC_Node *n;
        int s = RCC_newslot(S, 8, 8);
        RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, v, 0);
        n = RCC_xupcast(S, RCC_slotnode(S, RCC_xptr(S, t->base), s), t->base, ret->base, t->ref != 0, 0);
        v = RCC_gen(S, n);
        RCC_retval(S, RCC_xval(S, v, t));
        return;
    }
    if (RCC_isrec(t)) { RCC_retval(S, RCC_xderef(S, RCC_xval(S, v, RCC_xptr(S, t)), t->uq, 1)); return; }
    RCC_retval(S, RCC_xval(S, v, t));
}

static void RCC_xsmallfn(RCC_State *S, RCC_Decl *d) {
    RCC_Node *a;
    if (d->sp == RCC_SP_THUNK) {
        RCC_Decl *to = d->alt;
        a = RCC_xval(S, RCC_addk(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, d->parms->d->slot), 0, 0), d->val), RCC_xptr(S, to->sc->cls->ty));
        a->next = RCC_xpassparms(S, d->parms->next);
        RCC_xforward(S, to, a, d->under);
    } else if (d->sp == RCC_SP_INVOKER) {
        a = RCC_num(S, RCC_xptr(S, d->alt->sc->cls->ty), 0);
        a->next = RCC_xpassparms(S, d->parms);
        RCC_xforward(S, d->alt, a, NULL);
    } else if (d->sp == RCC_SP_CONV) { /* lambda to function pointer */
        a = RCC_node(S, RCC_N_VAR, d->alt->ty, NULL, NULL);
        a->u.d = d->alt;
        RCC_retval(S, RCC_xaddr(S, a, d->ty->base));
    } else if (d->sp == RCC_SP_CORO) RCC_xcodestroy(S, d);
    else if (d->variant == 3) { /* deleting destructor */
        RCC_Cls *c = d->sc->cls;
        int al = RCC_xoveraligned(S, c->ty) ? RCC_alignof(S, c->ty) : 0;
        RCC_Decl *del = RCC_xfinddelete(S, S->x->y_delete, c->ty, 0, al, d->loc);
        RCC_Clean *k = NULL;
        int kills = RCC_xdestroying(S, del);
        RCC_Node *call = RCC_xdelcall(S, del, RCC_xownthis(S), RCC_num(S, S->t_size, RCC_sizeof(S, c->ty)), al, d->loc);
        if (S->x->fn.ehon && !kills) { k = RCC_xpush(S, RCC_CL_FREE); k->node = call; k->ehonly = 1; }
        if (!kills) RCC_xcallv(S, RCC_xvariant(S, d, 1), RCC_xownthis(S));
        if (k) S->x->fn.cl = k->up;
        RCC_xfullexpr(S, call);
        if (S->cur) RCC_retval(S, NULL);
    }
}

/* ---- compiling a function ---- */

/* Do all return statements in [p, e) return the same variable? */
static RCC_Sym *RCC_xfindnrvo(RCC_State *S, RCC_Tok *p, RCC_Tok *e) {
    RCC_Sym *y = NULL;
    RCC_Tok *q;
    (void)S;
    for (; p < e; p++) {
        if (p->k == '[' && p[1].k != '[' && p[-1].k != RCC_T_ID && p[-1].k != ')' && p[-1].k != ']' && p[-1].k != '>') { /* maybe a lambda, whose returns do not count */
            q = p + p->len + 1;
            if (q->k == '(') q += q->len + 1;
            while (q->k != '{' && q->k != ';' && q->k != ')' && q->k != ',' && q->k != ']' && q->k != RCC_T_EOF) q++;
            if (q->k == '{') { p = q + q->len; continue; }
        }
        if (p->k != RCC_K_return) continue;
        if (p[1].k != RCC_T_ID || p[2].k != ';' || (y && y != p[1].u.id)) return NULL;
        y = p[1].u.id;
    }
    return y;
}

/* Compiles the body of d to IR. For a coroutine that is either f.actor (actor
   is set) or f itself. */
static RCC_Func *RCC_xcompile1(RCC_State *S, RCC_Decl *d, struct RCC_Co *co, RCC_Decl *actor) {
    RCC_Cx cx;
    RCC_Decl *p = d->prim ? d->prim : d;
    RCC_Cls *c = p->sc && p->sc->kind == RCC_S_CLASS ? p->sc->cls : NULL;
    RCC_Fn *fn = &S->x->fn;
    RCC_Soft *soft = S->x->soft, *probe = S->x->probing;
    RCC_Func *f;
    RCC_Field *q;
    RCC_Clean *tr = NULL;
    RCC_Pass ret;
    RCC_Tok *body = NULL;
    int i, end = 0, small = d->sp == RCC_SP_THUNK || d->sp == RCC_SP_INVOKER || (d->sp == RCC_SP_CONV && d->alt) || d->variant == 3 || d->sp == RCC_SP_CORO, zero;
    int ev = S->x->evalc;
    S->x->evalc = 0;
    S->x->probing = NULL;
    if (++S->x->depth > 200) RCC_error(S, d->loc, "functions are nested too deeply");
    S->x->soft = NULL;
    RCC_xpushfn(S);
    fn->probe = probe;
    fn->ev = ev;
    fn->co = actor ? co : NULL;
    RCC_xenter(S, &cx, p->ns ? p->ns : p->sc, p->btok);
    RCC_xnewlctx(S, S->x->c.lc);
    S->x->c.local = 1;
    S->x->c.infn = p;
    S->curfn = actor ? actor : d;
    f = S->f = RCC_newfunc(S, S->curfn);
    S->level = 1;
    fn->ehon = (uint8_t)!S->x->noeh;
    fn->nothrow = (uint8_t)(!probe && RCC_xnothrowfn(S, p));
    fn->curcls = c;
    f->entry = f->tail = S->cur = zero = RCC_newblk(S);
    if (!probe) for (q = d->parms; q; q = q->next) if (RCC_xisclass(q->ty) && !RCC_xcomplete(S, q->ty)) RCC_error(S, d->loc, "parameter type '%s' is incomplete", RCC_xtystr(S, q->ty));
    if (!probe && RCC_xisclass(d->ty->base) && !RCC_xcomplete(S, d->ty->base)) RCC_error(S, d->loc, "return type '%s' is incomplete", RCC_xtystr(S, d->ty->base));
    if (d->meth) {
        fn->thisd = d->parms->d;
        S->x->c.thisty = RCC_xqual(S, c->ty, d->ty->fq & 3);
        if (d->variant == 2 && c->nvb) fn->vttd = d->parms->next->d;
    }
    if (d->lam) {
        S->x->c.lam = d->lam;
        S->x->c.thisty = d->lam->othis;
        if (d->xobj) fn->thisd = d->parms->d;
        for (i = 0; i < d->lam->ncap; i++) if (d->lam->cap[i].own) { RCC_Decl *o = d->lam->cap[i].from; o->lc = c->sc->up->lc; if (d->lam->cap[i].own == 1) RCC_bind(S, o->name, o, 0); }
        for (i = 0; i < d->lam->npacks; i++) { RCC_Decl *o = d->lam->packs[i]; o->lc = c->sc->up->lc; RCC_bind(S, o->name, o, 0); S->x->c.npack++; }
    }
    for (q = d->parms; q; q = q->next) if (q->d) { q->d->leaffn = S->fnid; q->d->ty = q->ty; }
    if (d->xobj && d->ck && !p->btok && d->parms->d) { fn->thisd = d->parms->d; fn->thisd->ty = RCC_xptr(S, d->parms->ty->base); }
    if (p->blc) S->x->c.lc->id = p->blc->id; else p->blc = S->x->c.lc;
    RCC_xbindparms(S, d);
    if (probe) { for (q = d->parms; q; q = q->next) if (q->d && RCC_xisclass(q->ty)) RCC_xcomplete(S, q->ty); for (q = d->parms; q; q = q->next) if (q->d) q->d->slot = RCC_newslot(S, 16, 16); }
    else { RCC_params_in(S, S->curfn); }
    S->cur = 0;
    RCC_start(S, RCC_newblk(S));
    { int bodyblk = S->cur;
    memset(&ret, 0, sizeof ret);
    if (!probe) RCC_passret(S, d->ty->base, &ret);
    if (actor) RCC_xcobody(S, d);
    else if (co) RCC_xramp(S, d, co);
    else if (small) RCC_xsmallfn(S, d);
    else if (!p->btok && p->ck == RCC_CK_CMP) RCC_xsynthcmp(S, d);
    else if (!p->btok && c && d->sp != RCC_SP_CTOR && d->sp != RCC_SP_DTOR) RCC_xsynthassign(S, d);
    else {
        if (p->btok && ret.ref && !probe && RCC_xisclass(d->ty->base)) fn->nrvoname = RCC_xfindnrvo(S, p->btok, p->btok + (S->tok.k == '{' ? S->tok.len : 0));
        if (p->contok) RCC_xcontracts(S, 0, NULL);
        if (p->btok && S->tok.k == RCC_K_try) { RCC_next(S); tr = RCC_xtryin(S); end = RCC_newblk(S); }
        if (d->sp == RCC_SP_CTOR) {
            if (!p->btok) { S->tok.k = 0; S->tok.loc = d->loc; }
            if (!p->btok && d->ck >= 10 && (d->ck == 10 ? !c->ntcopy : !c->ntmove)) { if (!c->empty) RCC_copy(S, RCC_genaddr(S, RCC_xself(S, c)), RCC_genaddr(S, RCC_xsource(S, d)), c->nvsize, RCC_EXT_WIDE(S, c->ty)); }
            else if (!p->btok && d->ck >= 10 && c->isunion) RCC_copy(S, RCC_genaddr(S, RCC_xself(S, c)), RCC_genaddr(S, RCC_xsource(S, d)), RCC_sizeof(S, c->ty), 0);
            else RCC_xctorstart(S, d, !p->btok && d->ck >= 10 && !d->inherit ? RCC_xsource(S, d) : NULL);
        }
        if (d->sp == RCC_SP_DTOR) RCC_xdtorstart(S, d);
        if (p->btok) {
            RCC_Block b;
            body = RCC_POS(S);
            if (S->tok.k != '{') RCC_expect(S, '{');
            b.base = S->nscope;
            RCC_xopen(S, &b, body);
            RCC_xblock(S);
            RCC_xclose(S, &b);
        }
        if (tr) {
            RCC_Tok *after = RCC_POS(S);
            RCC_xunwindto(S, tr->up);
            fn->cl = tr->up;
            if (S->cur) RCC_jmp(S, end);
            RCC_xseek(S, after);
            RCC_xhandlers(S, tr->tr, end, d->sp == RCC_SP_CTOR || d->sp == RCC_SP_DTOR);
            RCC_start(S, end);
        }
    }
    if (fn->probe) { S->x->autot = RCC_VOID_T(S); longjmp(fn->probe->jb, 1); }
    if (S->cur) { /* falls off the end */
        RCC_xpopclean(S, NULL);
        if (d->ty->base->kind == RCC_VOID) RCC_xretvoid(S);
        else if (p->sc == S->x->glob && d->name && !strcmp(d->name->name, "main")) RCC_retval(S, RCC_num(S, RCC_INT_T(S), 0));
        else { RCC_op(S, RCC_RET, 0, 0, 0, 0); S->cur = 0; }
    }
    fn->cl = NULL;
    RCC_xlandingpads(S);
    S->cur = zero; /* clears the flags of conditional clean-ups */
    if (actor) RCC_start(S, RCC_xcoentry(S));
    for (i = 0; i < fn->nflags; i++) RCC_store(S, RCC_I32, RCC_slotaddr(S, fn->flags[i]), 0, RCC_iconst(S, RCC_I32, 0), 0);
    RCC_jmp(S, bodyblk);
    }
    for (i = S->labelbase; i < S->nlabels; i++) if (!S->labels[i].defined) RCC_error(S, S->labels[i].loc, "undefined label '%s'", S->labels[i].sym->name);
    if (S->nltaken) {
        int tab = RCC_poolget(S, S->nltaken);
        for (i = 0; i < S->nltaken; i++) { f->pool[tab + i] = S->ltaken[i]; f->blk[S->ltaken[i]].addrtaken = 1; }
        for (i = 1; i < f->nblk; i++) if (f->blk[i].last && f->ins[f->blk[i].last].op == RCC_IGOTO) { f->blk[i].tab = tab; f->blk[i].ntab = S->nltaken; }
    }
    if (S->x->fn.immloc) RCC_error(S, S->x->fn.immloc, "the call of a consteval function is not constant%s%s", S->x->fn.immwhy ? ": " : "", S->x->fn.immwhy ? S->x->fn.immwhy : "");
    if (actor) RCC_xcoframe(S, d);
    RCC_xsaveeh(S, S->curfn);
    S->f = NULL;
    RCC_xrestorecx(S, &cx);
    RCC_xpopfn(S);
    S->x->depth--;
    S->x->soft = soft;
    return f;
}

static RCC_Func *RCC_xcompile(RCC_State *S, RCC_Decl *d) {
    struct RCC_Co *co;
    if (!RCC_xiscoro(S, d->prim ? d->prim : d)) return RCC_xcompile1(S, d, NULL, NULL);
    co = RCC_xconew(S, d);
    co->actor->cfn = RCC_xcompile1(S, d, co, co->actor);
    RCC_xneed(S, co->actor);
    return RCC_xcompile1(S, d, co, NULL);
}

/* Works out a return type "auto" from the body. */
static void RCC_xneedret(RCC_State *S, RCC_Decl *d) {
    RCC_Soft s;
    RCC_Type *t;
    if (d->ck == RCC_CK_CMP) RCC_xcheckcmp(S, d);
    if (!d->autoret) return;
    if (d->autoret == 3) RCC_error(S, S->tok.loc, "'%s' is used before its return type is known", RCC_xdeclstr(S, d));
    if (d->alt && (d->sp == RCC_SP_INVOKER || d->sp == RCC_SP_CONV)) { /* the function around a lambda */
        RCC_Decl *op = d->alt;
        if (d->sp == RCC_SP_CONV) { RCC_xneedret(S, d->alt); d->ty = RCC_xfunc(S, RCC_xptr(S, d->alt->ty), NULL, 0, d->ty->fq, 1); }
        else { RCC_xneedret(S, op); d->ty = RCC_xfunc(S, op->ty->base, op->ty->params, op->ty->variadic, 0, op->ty->scoped); }
        d->autoret = 0;
        return;
    }
    if (!RCC_xfindbody(S, d) || !d->btok) RCC_error(S, S->tok.loc, "'%s' is used before its return type is known", RCC_xdeclstr(S, d));
    d->autoret = 3;
    S->x->autot = NULL;
    if (RCC_TRY(S, s)) {
        int dp = S->x->depth;
        s.instdepth = S->x->instdepth;
        s.depth = dp;
        S->x->probing = &s;
        S->x->soft = NULL;
        RCC_xcompile(S, d);
    }
    S->x->depth = s.depth;
    t = S->x->autot;
    RCC_xsoftout(S, &s, 1);
    if (!t) RCC_error(S, d->loc, "cannot deduce the return type of '%s'", RCC_xdeclstr(S, d));
    d->autoty = d->ty->base;
    d->ty = RCC_xfunc(S, t, d->ty->params, d->ty->variadic, d->ty->fq, d->ty->scoped);
    d->autoret = 0;
}

/* ---- arguments and members that have defaults ---- */

static RCC_Node *RCC_xdefarg(RCC_State *S, RCC_Decl *d, RCC_Field *p, uint32_t loc) {
    RCC_Cx k;
    RCC_Node *n;
    uint8_t un = S->x->c.uneval;
    RCC_Decl *q = d->prim ? d->prim : d, *fn = S->x->dfn;
    RCC_Field *f;
    uint32_t dloc = S->x->dloc;
    int th;
    while (q->inherit && !q->from) q = q->inherit->prim ? q->inherit->prim : q->inherit;
    if (!dloc) { S->x->dloc = S->x->ploc ? S->x->ploc : loc; S->x->dfn = S->x->c.infn; S->x->dsc = S->x->c.sc; }
    RCC_xnest(S, loc);
    RCC_xenter(S, &k, q->ns ? q->ns : q->sc, p->def);
    S->x->c.uneval = un;
    S->x->c.fr = q;
    RCC_xnewlctx(S, S->x->c.lc);
    for (f = RCC_xparms(q); f && f->def != p->def; f = f->next) if (f->d && f->name) { /* "int a, int b = sizeof(a)" */
        RCC_Decl *v = RCC_newdecl(S, RCC_D_LOCAL, f->name, f->d->ty);
        v->lc = S->x->c.lc;
        v->scope = -1;
        RCC_bind(S, f->name, v, 0);
    }
    n = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
    th = S->x->c.throws;
    S->x->dloc = dloc;
    S->x->dfn = fn;
    RCC_xrestorecx(S, &k);
    S->x->c.throws |= th;
    S->x->instdepth--;
    return n;
}

/* at: where the class gets its value, for std::source_location. */
static RCC_Node *RCC_xnsdmi(RCC_State *S, RCC_Cls *c, RCC_Field *f, RCC_Node *self, uint32_t at) {
    RCC_Cx k;
    RCC_Node *n;
    RCC_Type *t = f->ty;
    RCC_Decl *fn = S->x->dfn;
    uint32_t dloc = S->x->dloc;
    uint8_t un = S->x->c.uneval;
    int th;
    if (!dloc && at) { S->x->dloc = at; S->x->dfn = S->x->c.infn; S->x->dsc = S->x->c.sc; }
    if (!c->ty->rec->complete && !c->d->building) RCC_error(S, f->loc, "class is incomplete");
    RCC_xenter(S, &k, c->sc, f->def);
    S->x->c.uneval = un;
    RCC_xnewlctx(S, S->x->c.lc);
    S->x->c.thisn = self;
    S->x->c.thisty = c->ty;
    S->x->c.ofmem = f->name;
    n = RCC_xparseinit(S, &t, f->loc);
    S->x->dloc = dloc;
    S->x->dfn = fn;
    th = S->x->c.throws;
    RCC_xrestorecx(S, &k);
    S->x->c.throws |= th;
    return n;
}

/* ---- throw and typeid ---- */

static RCC_Node *RCC_xthrow(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Node *r = RCC_node(S, RCC_N_XTHROW, RCC_VOID_T(S), NULL, NULL);
    r->loc = loc;
    S->x->c.throws = 1;
    if (!n) return r;
    if (RCC_xisdep(n) && n->op != RCC_N_XOVL) return RCC_xdepnode(S);
    n = RCC_xrval(S, n);
    { RCC_Type *t = RCC_xuq(S, n->ty);
      if (RCC_xisclass(t)) { if (!RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t)); if (RCC_xclsof(t)->abstract) RCC_error(S, loc, "'%s' is an abstract class", RCC_xtystr(S, t)); }
      RCC_Clean *c = S->x->fn.cl; /* a variable outside of the try block may be used later */
      const RCC_Node *v = n->op == RCC_N_DEREF && n->sub2 == 1 && S->std >= 2020 ? n->a : n;
      if (RCC_xisptr(t) && RCC_xisclass(t->base) && !RCC_xcomplete(S, RCC_xuq(S, t->base))) RCC_error(S, loc, "a pointer to '%s', which is incomplete, is thrown", RCC_xtystr(S, t->base));
      if (v->op == RCC_N_VAR) while (c && !(c->kind == RCC_CL_TRY && c->n >= v->u.d->scope)) c = c->up;
      RCC_Node *mv = RCC_xisclass(t) && !RCC_xcv(n->ty) && !c ? RCC_xleaving(S, n) : NULL;
      if (mv && S->std < 2023 && !RCC_xfindck(S, RCC_xclsof(t), 0, 11)) { /* as an lvalue if the only constructor is X(X &) */
          const RCC_Decl *k = RCC_xfindck(S, RCC_xclsof(t), 0, 10);
          if (k && !(RCC_xcv(RCC_xparms(k)->ty->base) & RCC_CONST)) mv = NULL;
      }
      r->a = RCC_xconvert(S, mv ? mv : n, t, 0, "throw"); }
    return r;
}

static RCC_Node *RCC_xdeclnode(RCC_State *S, RCC_Decl *d, RCC_Type *t) { /* the address of d as a t */
    RCC_Node *n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
    n->u.d = d;
    return RCC_node(S, RCC_N_ADDR, t, n, NULL);
}

static int RCC_xgenthrow(RCC_State *S, RCC_Node *n) {
    RCC_Type *t;
    RCC_Node *a, *b, *c;
    int s;
    if (!n->a) { RCC_xcallv(S, RCC_xruntime(S, "__cxa_rethrow", "n"), NULL); return 0; }
    t = n->a->ty;
    s = RCC_newslot(S, 8, 8);
    { int v = RCC_xcallv(S, RCC_xruntime(S, "__cxa_allocate_exception", "pl"), RCC_num(S, S->t_size, RCC_sizeof(S, t))); RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, v, 0); }
    { RCC_Clean *m = S->x->fn.cl, *k = NULL;
      if (S->x->fn.ehon && RCC_xisclass(t)) {
          RCC_Decl *fr = RCC_xruntime(S, "__cxa_free_exception", "vp");
          k = RCC_xpush(S, RCC_CL_FREE);
          k->ehonly = 1;
          k->node = RCC_xcallfn(S, fr, NULL, RCC_slotnode(S, S->t_voidp, s), n->loc, 0);
      }
      RCC_xgeninto(S, n->a, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), 0));
      if (k) RCC_xdrop(S, m, k); }
    if (!S->cur) return 0;
    a = RCC_slotnode(S, S->t_voidp, s);
    b = a->next = RCC_xdeclnode(S, RCC_xtypeinfo(S, t, n->loc), S->t_voidp);
    if (RCC_xhasdtor(S, t)) c = RCC_xdeclnode(S, RCC_xdtorof(S, t), S->t_voidp);
    else c = RCC_num(S, S->t_voidp, 0);
    b->next = c;
    RCC_xcallv(S, RCC_xruntime(S, "__cxa_throw", "nppp"), a);
    return 0;
}

static RCC_Node *RCC_xtypeidexpr(RCC_State *S) {
    RCC_Type *t = NULL, *ti;
    RCC_Look l;
    RCC_Node *n = NULL;
    uint32_t loc = S->tok.loc;
    int gt = S->x->c.nogt;
    RCC_next(S);
    RCC_expect(S, '(');
    S->x->c.nogt = 0;
    if (!S->x->std || !RCC_xlookin(S, S->x->std, RCC_intern(S, "type_info"), &l) || !l.tag) RCC_error(S, loc, "typeid needs <typeinfo>");
    ti = RCC_xqual(S, l.tag->ty, RCC_CONST);
    if (!RCC_xtrytype(S, ')', &t)) {
        n = RCC_xexpr(S);
        if (n->op == RCC_N_XOVL) { int amp = n->sub; n = RCC_xrval(S, n); if (!amp && n->op == RCC_N_ADDR) n = n->a; }
        if (RCC_xisdep(n)) t = S->x->t_dep; else t = n->ty;
        if (!RCC_xisclass(t) || !RCC_xcomplete(S, t) || !RCC_xclsof(t)->dyn || !RCC_xvc(n)) n = NULL;
    }
    S->x->c.nogt = (uint8_t)gt;
    RCC_expect(S, ')');
    if (t->dep) return RCC_xdepnode(S);
    if (!n) return RCC_xderef(S, RCC_xdeclnode(S, RCC_xtypeinfo(S, RCC_xqualto(S, RCC_xnoref(t), 0), loc), RCC_xptr(S, ti)), ti, 1);
    { /* of the object, whatever it is: the entry before the first function */
        RCC_Type *pp = RCC_xptr(S, RCC_xptr(S, ti)), *ppp = RCC_xptr(S, pp);
        int s = S->f ? RCC_newslot(S, 8, 8) : 0;
        RCC_Node *a = RCC_xaddr(S, n, S->t_voidp), *k = RCC_slotnode(S, S->t_voidp, s), *v, *bad;
        v = RCC_node(S, RCC_N_DEREF, pp, RCC_node(S, RCC_N_CAST, ppp, k, NULL), NULL);
        v = RCC_node(S, RCC_N_DEREF, RCC_xptr(S, ti), RCC_xoffset(S, v, -8, pp), NULL);
        bad = RCC_xcallfn(S, RCC_xruntime(S, "__cxa_bad_typeid", "n"), NULL, NULL, loc, 0);
        v = RCC_node(S, RCC_N_COND, RCC_xptr(S, ti), RCC_binary(S, RCC_T_NE, RCC_slotnode(S, S->t_voidp, s), RCC_num(S, S->t_voidp, 0), loc), v);
        v->c = RCC_node(S, RCC_N_COMMA, RCC_xptr(S, ti), bad, RCC_num(S, RCC_xptr(S, ti), 0));
        k = RCC_node(S, RCC_N_XLET, v->ty, a, v);
        k->u.i = s;
        return RCC_xderef(S, k, ti, 1);
    }
}

/* ---- variables with static storage ---- */

static RCC_Decl *RCC_xdso(RCC_State *S) {
    RCC_Decl *d = RCC_xspecial(S, "__dso_handle", RCC_D_VAR, S->t_voidp, 0);
    d->hidden = 1;
    return d;
}

/* Arranges for the destruction of the variable d when the program ends. */
static void RCC_xatexit(RCC_State *S, RCC_Decl *d) {
    RCC_Node *a, *b, *c;
    RCC_Decl *fn;
    if (!RCC_xhasdtor(S, d->ty)) return;
    if (d->ty->kind == RCC_ARRAY) { /* a function that destroys the elements */
        fn = RCC_xnewdecl(S, RCC_D_FUNC, RCC_intern(S, RCC_fmt(S, "__tcf_%d", ++S->x->nstatic)), RCC_xruntime(S, "__cxa_free_exception", "vp")->ty);
        fn->sc = S->x->abi;
        fn->linkc = 1;
        fn->is_static = 1;
        fn->sp = RCC_SP_INITFN;
        RCC_xpushfn(S);
        S->curfn = fn;
        S->f = RCC_newfunc(S, fn);
        S->f->entry = S->f->tail = S->cur = RCC_newblk(S);
        S->x->fn.ehon = 0;
        RCC_xdestroy(S, RCC_symaddr(S, RCC_link(S, d), 0), d->ty);
        if (S->cur) RCC_retval(S, NULL);
        fn->cfn = S->f;
        S->f = NULL;
        RCC_xpopfn(S);
        fn->defined = 1;
    } else { fn = RCC_xdtorof(S, d->ty); RCC_xusedtor(S, fn, d->loc); }
    a = RCC_xdeclnode(S, fn, S->t_voidp);
    b = a->next = RCC_xdeclnode(S, d, S->t_voidp);
    c = b->next = RCC_xdeclnode(S, RCC_xdso(S), S->t_voidp);
    (void)c;
    RCC_xcallv(S, RCC_xruntime(S, d->tls ? S->os == RCC_MACOS ? "_tlv_atexit" : "__cxa_thread_atexit" : "__cxa_atexit", "ippp"), a);
}

/* Constructs the variable d, whose initializer is n, in the current function. */
static void RCC_xinitstatic(RCC_State *S, RCC_Decl *d, RCC_Node *n) {
    RCC_Decl *old = S->x->fn.svar;
    RCC_Clean *m = S->x->fn.cl;
    RCC_Type *t = d->ty;
    int v;
    S->x->fn.svar = d;
    RCC_xextend(n, t->ref != 0);
    if (t->ref || !RCC_xisvalue(n)) {
        v = RCC_gen(S, t->ref ? RCC_xaddr(S, n, t) : n);
        if (S->cur) RCC_genstore(S, RCC_declref(S, d), t->ref ? t : t->uq, v);
    } else RCC_xgeninto(S, n, RCC_declref(S, d));
    RCC_xpopclean(S, m);
    S->x->fn.svar = old;
}

/* A temporary that a static reference keeps alive. */
static RCC_Decl *RCC_xstatictemp(RCC_State *S, RCC_Type *t) {
    RCC_Fn *f = &S->x->fn;
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_VAR, RCC_intern(S, RCC_fmt(S, "_ZGR.%d", ++S->x->nstatic)), t);
    d->sc = S->x->abi;
    d->linkc = 1;
    d->is_static = 1;
    d->defined = 1;
    d->cstate = 3;
    d->temp = 1;
    RCC_GROW(S, f->temps, f->ntemps, f->ctemps);
    f->temps[f->ntemps++] = d;
    return d;
}

/* Parses the initializer at the current token, and finds out what it is:
   d->cstate is 2 for a constant, 3 if code must run, 4 if there is nothing. */
static RCC_Node *RCC_xvarinit(RCC_State *S, RCC_Decl *d, RCC_Type **t) {
    RCC_Decl *of = S->x->c.ofvar;
    RCC_Node *n;
    if (d->bind) return RCC_xbindget(S, d->bind, (int)d->val, t, d->loc)->a;
    S->x->c.ofvar = d;
    n = d->name && !strncmp(d->name->name, "_ZB.", 4) ? RCC_xbindinit(S, t, d->loc) : RCC_xparseinit(S, t, d->loc);
    S->x->c.ofvar = of;
    return n;
}

static void RCC_xsetup(RCC_State *S, RCC_Decl *d) {
    RCC_Fn *f = &S->x->fn;
    RCC_Type *t = d->ty;
    RCC_Node *n;
    int stop, ok = 0, i, dt;
    d->cstate = 1;
    RCC_xpushfn(S);
    RCC_xevalfn(S);
    n = RCC_xvarinit(S, d, &t);
    if (t != d->ty && !d->bind) d->ty = d->cexpr ? RCC_xqual(S, t, RCC_CONST) : t;
    if (n && RCC_xisdep(n)) RCC_error(S, d->loc, "unresolved initializer");
    if (d->ty->kind == RCC_VOID || (RCC_xisclass(d->ty) && !RCC_xcomplete(S, d->ty))) RCC_error(S, d->loc, "variable '%s' has an incomplete type", d->name ? d->name->name : "");
    if (d->ty->kind == RCC_ARRAY && d->ty->len < 0) RCC_error(S, d->loc, "array '%s' has no size", d->name ? d->name->name : "");
    if (n) {
        RCC_xinitstatic(S, d, n);
        stop = RCC_newblk(S);
        if (S->cur) RCC_jmp(S, stop);
        RCC_start(S, stop);
        S->x->why = NULL;
        ok = RCC_xrun(S, stop);
        if (ok) {
            int z = 0;
            d->cbuf = RCC_xvarbytes(S, d, &d->crel, &z);
            if (!d->cbuf && !z) ok = 0;
            for (i = 0; i < f->ntemps && ok; i++) { f->temps[i]->cbuf = RCC_xvarbytes(S, f->temps[i], &f->temps[i]->crel, &z); f->temps[i]->cstate = 2; f->temps[i]->cexpr = d->ty->ref ? (d->cexpr || RCC_xisint(d->ty->base)) && (RCC_xcv(d->ty->base) & 3) == RCC_CONST : d->cexpr; if (!f->temps[i]->cbuf && !z) ok = 0; }
        }
        if (d->cexpr && !ok) RCC_error(S, d->loc, "initializer of '%s' is not constant%s%s", d->name ? d->name->name : "", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        if (d->imm && !ok) RCC_error(S, d->loc, "initializer of the constinit variable '%s' is not constant%s%s", d->name ? d->name->name : "", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        d->cstate = ok ? 2 : 3;
        if (!ok) { d->cbuf = NULL; d->crel = NULL; for (i = 0; i < f->ntemps; i++) { f->temps[i]->cbuf = NULL; f->temps[i]->crel = NULL; f->temps[i]->cstate = 3; } }
    } else { d->cstate = 4; if (d->cexpr && !RCC_xisclass(d->ty)) RCC_error(S, d->loc, "constexpr variable '%s' needs an initializer", d->name ? d->name->name : ""); }
    dt = RCC_xhasdtor(S, d->ty);
    for (i = 0; i < f->ntemps; i++) dt |= RCC_xhasdtor(S, f->temps[i]->ty);
    if (d->cstate == 3 || dt) {
        RCC_Decl **tv = f->temps;
        int nt = f->ntemps;
        d->cdyn = 1;
        if (!S->x->c.local) {
            if (d->cstate != 3) { RCC_Func *g = S->f; RCC_dropfunc(S, g, 0); S->f = NULL; f->temps = NULL; f->ntemps = f->ctemps = 0; RCC_xpopfn(S); RCC_xpushfn(S); RCC_xevalfn(S); }
            for (i = 0; i < nt; i++) RCC_xatexit(S, tv[i]);
            RCC_xatexit(S, d);
            if (S->cur) RCC_retval(S, NULL);
            d->cfn = S->f;
            S->f = NULL;
            if (tv != f->temps) free(tv);
        }
    }
    if (S->f) RCC_xdropfn(S);
    free(f->temps);
    f->temps = NULL;
    RCC_xpopfn(S);
}

/* Handles the initializer of a variable that is not local to a function.
   Returns the token after it. */
static RCC_Tok *RCC_xstaticvar(RCC_State *S, RCC_Decl *d) {
    RCC_Cx k;
    RCC_Tok *e;
    RCC_Soft *soft = S->x->soft;
    if (d->cstate) return NULL;
    S->x->soft = NULL;
    RCC_xenter(S, &k, d->ns ? d->ns : d->sc, d->btok);
    if (!d->btok) S->tok.k = ';';
    RCC_xsetup(S, d);
    e = d->btok ? RCC_POS(S) : k.replay - 1;
    RCC_xrestorecx(S, &k);
    S->x->soft = soft;
    return e;
}

/* An expression mentions the variable d: its type and value must be known. */
static void RCC_xneedvar(RCC_State *S, RCC_Decl *d) {
    RCC_xattachoml(S, d);
    if (d->cstate || !d->btok) return;
    if (d->cexpr || (d->ty->quals & RCC_CONST && !d->tls && (RCC_xisint(d->ty) || d->ty->isenum)) || RCC_xhasauto(d->ty) || d->ty->xk == RCC_XK_CTAD || (d->ty->kind == RCC_ARRAY && d->ty->len < 0)) RCC_xstaticvar(S, d);
}

/* The part of a mangled name that other names are built from; a variable at
   global scope has its plain name, which needs its length in front. */
static const char *RCC_xencoding(RCC_State *S, const char *n) { return n[0] == '_' && n[1] == 'Z' ? n + 2 : RCC_fmt(S, "%d%s", (int)strlen(n), n); }

static RCC_Decl *RCC_xguardvar(RCC_State *S, RCC_Decl *d) {
    const char *n;
    RCC_Decl *g;
    n = RCC_xmangle(S, d);
    n = RCC_fmt(S, "_ZGV%s", RCC_xencoding(S, n));
    if (d->is_static || RCC_xinternal(S, d)) n = RCC_fmt(S, "%s.%d", n, ++S->x->nstatic);
    g = RCC_xspecial(S, n, RCC_D_VAR, &S->types[RCC_LLONG], RCC_SP_GUARD);
    g->defined = 1;
    g->cstate = 4;
    g->tls = d->tls;
    if (d->is_static || RCC_xinternal(S, d)) g->is_static = 1; else g->weak = 1;
    return g;
}

/* static T x = ...; in a block */
static void RCC_xstaticlocal(RCC_State *S, RCC_Decl *d) {
    RCC_Tok *st = RCC_POS(S), *e;
    RCC_Type *t = d->ty;
    RCC_Decl *g;
    RCC_Node *n;
    RCC_Clean *c;
    int run, end, v, i;
    d->blk = 1;
    if (!d->cstate) { d->btok = NULL; RCC_xsetup(S, d); e = RCC_POS(S); }
    else { RCC_xskipinit(S); e = NULL; }
    (void)e;
    if (!d->cdyn) return;
    if (S->x->fn.inceval || !S->f) return;
    /* once, protected by a guard variable */
    t = d->ty;
    g = RCC_xguardvar(S, d);
    run = RCC_newblk(S);
    end = RCC_newblk(S);
    v = RCC_load(S, RCC_U8, RCC_declref(S, g).v, 0, RCC_VOL);
    RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, v, RCC_iconst(S, RCC_I32, 0)), run, end);
    RCC_start(S, run);
    c = NULL;
    if (!d->tls) {
        int run2 = RCC_newblk(S);
        v = RCC_xcallv(S, RCC_xruntime(S, "__cxa_guard_acquire", "ip"), RCC_xdeclnode(S, g, S->t_voidp));
        RCC_br(S, RCC_bin(S, RCC_NE, RCC_I32, v, RCC_iconst(S, RCC_I32, 0)), run2, end);
        RCC_start(S, run2);
        if (S->x->fn.ehon) {
            int s = RCC_newslot(S, 8, 8);
            RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_declref(S, g).v, 0);
            c = RCC_xpush(S, RCC_CL_GUARD);
            c->slot = s;
            c->ind = c->ehonly = 1;
        }
    }
    i = S->x->fn.ntemps;
    if (d->cstate == 3) {
        RCC_Tok *after = RCC_POS(S);
        RCC_xseek(S, st);
        n = RCC_xvarinit(S, d, &t);
        if (n) RCC_xinitstatic(S, d, n);
        RCC_xseek(S, after);
    }
    for (; i < S->x->fn.ntemps; i++) RCC_xatexit(S, S->x->fn.temps[i]);
    RCC_xatexit(S, d);
    if (S->cur) {
        if (d->tls) RCC_store(S, RCC_I8, RCC_declref(S, g).v, 0, RCC_iconst(S, RCC_I32, 1), 0);
        else RCC_xcallv(S, RCC_xruntime(S, "__cxa_guard_release", "vp"), RCC_xdeclnode(S, g, S->t_voidp));
    }
    if (c) S->x->fn.cl = c->up;
    if (S->cur) RCC_jmp(S, end);
    RCC_start(S, end);
}

/* ---- writing everything out ---- */

static RCC_Decl *RCC_xinitfn(RCC_State *S, const char *name, RCC_Func *f) {
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_FUNC, RCC_intern(S, name), RCC_xfunc(S, RCC_VOID_T(S), NULL, 0, 0, 0));
    d->sc = S->x->abi;
    d->linkc = 1;
    d->is_static = 1;
    d->sp = RCC_SP_INITFN;
    d->defined = 1;
    d->cfn = f;
    if (f) f->decl = d; else d->defined = 0;
    return d;
}

/* Null values of the pointers to data members in a t at p, which is zero so far. */
static void RCC_xnullmp(RCC_State *S, char *p, const RCC_Type *t) {
    int64_t i;
    RCC_Field *f;
    if (!RCC_xhasmp(t)) return;
    if (t->kind == RCC_ARRAY) for (i = 0; i < t->len; i++) RCC_xnullmp(S, p + i * RCC_sizeof(S, t->base), t->base);
    else if (!t->rec) memset(p, 255, 8);
    else for (f = t->rec->fields; f; f = f->next) RCC_xnullmp(S, p + f->off, f->ty);
}

/* Does a t contain mutable members? */
static int RCC_xhasmut(const RCC_Type *t) {
    RCC_Field *f;
    while (t->kind == RCC_ARRAY) t = t->base;
    for (f = t->rec && t->rec->cls ? t->rec->fields : NULL; f; f = f->next) if (f->mut || RCC_xhasmut(f->ty)) return 1;
    return 0;
}

/* Gives the function d a body that calls the n functions v, but only once. g: its guard. */
static void RCC_xoncefn(RCC_State *S, RCC_Decl *d, RCC_Decl *g, RCC_Decl **v, int n) {
    int run, end, i;
    RCC_xpushfn(S);
    S->f = RCC_newfunc(S, d);
    S->f->entry = S->f->tail = S->cur = RCC_newblk(S);
    S->curfn = d;
    run = RCC_newblk(S);
    end = RCC_newblk(S);
    RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, RCC_load(S, RCC_U8, RCC_declref(S, g).v, 0, 0), RCC_iconst(S, RCC_I32, 0)), run, end);
    RCC_start(S, run);
    RCC_store(S, RCC_I8, RCC_declref(S, g).v, 0, RCC_iconst(S, RCC_I32, 1), 0);
    for (i = 0; i < n; i++) RCC_xcallv(S, v[i], NULL);
    RCC_jmp(S, end);
    RCC_start(S, end);
    RCC_retval(S, NULL);
    d->cfn = S->f;
    d->defined = 1;
    S->f = NULL;
    RCC_xpopfn(S);
}

/* A function for the thread_local variable d that is known to other files. */
static RCC_Decl *RCC_xtlsfn(RCC_State *S, RCC_Decl *d, const char *kind, RCC_Type *ret) {
    const char *n = RCC_xmangle(S, d);
    return RCC_xspecial(S, RCC_fmt(S, "%s%s", kind, RCC_xencoding(S, n)), RCC_D_FUNC, RCC_xfunc(S, ret, NULL, 0, 0, 0), RCC_SP_INITFN);
}

/* The one that initializes it. */
static RCC_Decl *RCC_xtlsname(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *z = RCC_xtlsfn(S, d, "_ZTH", RCC_VOID_T(S));
    if (!z->link) z->weak = 1;
    return z;
}

/* The one that returns its address. On macOS this is the only way in from
   other files, and it saves all registers for its callers. */
static RCC_Decl *RCC_xtlswrap(RCC_State *S, RCC_Decl *d) { return RCC_xtlsfn(S, d, "_ZTW", S->t_voidp); }

static void RCC_xdefwrap(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *z = RCC_xtlswrap(S, d);
    if (z->defined) return;
    z->weak = (uint8_t)RCC_xisweak(S, d);
    z->saveall = 1;
    RCC_xpushfn(S);
    S->f = RCC_newfunc(S, z);
    S->f->entry = S->f->tail = S->cur = RCC_newblk(S);
    S->curfn = z;
    RCC_xretptr(S, RCC_declref(S, d).v);
    z->cfn = S->f;
    z->defined = 1;
    S->f = NULL;
    RCC_xpopfn(S);
    RCC_xneed(S, z);
}

/* Before the thread_local variable d is used. Returns its address if that took
   a call, or 0. */
static int RCC_xtlsinit(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *z;
    int run, end;
    if (d->blk || !d->sc || d->sc == S->x->abi || !S->cur || (S->x->fn.inceval && d->cstate == 1)) return 0;
    if (S->os == RCC_MACOS && !S->curfn->saveall && !RCC_xinternal(S, d)) {
        if (d->defined & 1) RCC_need(S, d);
        return RCC_xcallv(S, RCC_xtlswrap(S, d), NULL);
    }
    if (d->defined & 1) {
        if (!d->cstate) RCC_xstaticvar(S, d);
        if (d->cstate == 1 || !d->cdyn) return 0;
        if (!RCC_xisweak(S, d) || RCC_xinternal(S, d)) {
            if (!S->x->tlsfn) S->x->tlsfn = RCC_xinitfn(S, "__tls_init", NULL);
            RCC_xcallv(S, S->x->tlsfn, NULL);
        } else RCC_xcallv(S, RCC_xtlsname(S, d), NULL);
        return 0;
    }
    z = RCC_xtlsname(S, d); /* defined elsewhere, if there is something to do */
    run = RCC_newblk(S);
    end = RCC_newblk(S);
    RCC_br(S, RCC_bin(S, RCC_NE, RCC_I32, RCC_declref(S, z).v, RCC_iconst(S, RCC_I64, 0)), run, end);
    RCC_start(S, run);
    RCC_xcallv(S, z, NULL);
    RCC_jmp(S, end);
    RCC_start(S, end);
    return 0;
}

/* At the end of the file: the function that initializes all its thread_local
   variables. Returns whether there is something new to compile. */
static int RCC_xtlsend(RCC_State *S) {
    struct RCC_XState *x = S->x;
    int i;
    if (!x->ntls || (x->tlsfn && x->tlsfn->defined)) return 0;
    if (!x->tlsfn) x->tlsfn = RCC_xinitfn(S, "__tls_init", NULL);
    x->tlsg = RCC_xspecial(S, "__tls_guard", RCC_D_VAR, x->t_char, RCC_SP_GUARD);
    x->tlsg->defined = x->tlsg->is_static = x->tlsg->tls = 1;
    x->tlsg->cstate = 4;
    { RCC_Decl **v = RCC_alloc(S, &S->perm, (size_t)x->ntls * sizeof *v); for (i = 0; i < x->ntls; i++) v[i] = x->tls[i]->alt; RCC_xoncefn(S, x->tlsfn, x->tlsg, v, x->ntls); }
    x->tlsfn->used = 0; x->tlsfn->inst = 0;
    RCC_xneed(S, x->tlsfn);
    return 1;
}

static void RCC_xemitvar(RCC_State *S, RCC_Decl *d) {
    RCC_Out o;
    int64_t size, i;
    int sec, al, bss, ro;
    RCC_CRel *r;
    memset(&o, 0, sizeof o);
    RCC_xattachoml(S, d);
    if (d->defined & 4) return;
    if (!(d->defined & 1) || RCC_xelsewhere(S, d)) return;
    if (!d->cstate) RCC_xstaticvar(S, d);
    if (d->cstate == 1) return;
    size = RCC_sizeof(S, d->ty);
    al = RCC_alignof(S, d->ty);
    if (d->align > al) al = d->align;
    if (size >= 16 && al < 16 && d->ty->kind == RCC_ARRAY) al = 16;
    if (!d->cbuf && !d->ty->ref && RCC_xhasmp(d->ty)) { d->cbuf = RCC_alloc(S, &S->perm, (size_t)size + 8); RCC_xnullmp(S, d->cbuf, d->ty); }
    ro = RCC_xcv(d->ty) & RCC_CONST && (!d->crel || S->os == RCC_WINDOWS) && d->cstate == 2 && !d->cdyn && !RCC_xhasmut(d->ty);
    bss = !d->cbuf;
    if (!bss && !ro && !d->crel) { for (i = 0; i < size && !d->cbuf[i]; i++) {} bss = i == size; }
    if (bss) { o.b.n = (size_t)size; sec = d->tls ? RCC_TBSS : RCC_BSS; }
    else {
        RCC_CRel *q = d->crel;
        sec = d->tls ? RCC_TDATA : ro ? RCC_RODATA : RCC_DATA;
        for (i = 0; i < size; ) {
            for (q = d->crel; q && q->off != i; q = q->next) {}
            if (q) { if (q->d) RCC_xoutdecl(S, &o, q->d, q->add); else RCC_xoutsym(S, &o, q->link, q->add); i += 8; }
            else { int64_t e = size; for (r = d->crel; r; r = r->next) if (r->off > i && r->off < e) e = r->off; RCC_put(S, &o.b, d->cbuf + i, (size_t)(e - i)); i = e; }
        }
    }
    if (d->section) RCC_warn(S, d->loc, "section attribute is ignored");
    RCC_xemitout(S, d, &o, sec, al);
    S->lsym[d->link - 1].type = d->tls ? RCC_ST_TLS : RCC_ST_OBJ;
    if (d->tls && S->os == RCC_MACOS && !d->blk && d->sc && d->sc != S->x->abi && !RCC_xinternal(S, d)) RCC_xdefwrap(S, d);
    if (d->cdyn && d->cfn) { /* code that runs before main */
        RCC_Decl *fn = RCC_xinitfn(S, RCC_fmt(S, "_GLOBAL__I_%d", ++S->x->nstatic), d->cfn);
        d->cfn = NULL;
        if (RCC_xisweak(S, d) && !RCC_xinternal(S, d)) { /* in one file only */
            RCC_Decl *g = d->tls ? RCC_xtlsname(S, d) : RCC_xinitfn(S, RCC_fmt(S, "_GLOBAL__G_%d", ++S->x->nstatic), NULL);
            RCC_xneed(S, fn);
            RCC_xoncefn(S, g, RCC_xguardvar(S, d), &fn, 1);
            fn = g;
            fn->used = 0; fn->inst = 0;
        } else if (d->tls) {
            struct RCC_XState *x = S->x;
            if (x->tlsfn && x->tlsfn->defined) RCC_error(S, d->loc, "thread_local variable is used too late");
            d->alt = fn;
            RCC_GROW(S, x->tls, x->ntls, x->ctls);
            x->tls[x->ntls++] = d;
        }
        RCC_xneed(S, fn);
        if (d->tls) return;
        RCC_xatstart(S, fn);
    }
}

/* Constructors and destructors without virtual bases have one body and two names. */
static void RCC_xaliases(RCC_State *S, RCC_Decl *d) {
    RCC_Decl k;
    int a, b;
    if ((d->sp != RCC_SP_CTOR && d->sp != RCC_SP_DTOR) || d->variant || d->sc->cls->nvb || RCC_xinternal(S, d)) return;
    k = *d;
    k.variant = 2;
    k.prim = d;
    k.asmname = NULL;
    a = RCC_link(S, d);
    b = RCC_global(S, RCC_fmt(S, "%s%s", S->os == RCC_MACOS ? "_" : "", RCC_xmangle(S, &k)));
    if (S->lsym[b].sec) return;
    S->lsym[b].sec = S->lsym[a].sec;
    S->lsym[b].val = S->lsym[a].val;
    S->lsym[b].size = S->lsym[a].size;
    S->lsym[b].type = S->lsym[a].type;
    S->lsym[b].bind = S->lsym[a].bind;
    S->lsym[b].hidden = S->lsym[a].hidden;
}

static void RCC_xemitfn(RCC_State *S, RCC_Decl *d) {
    RCC_Decl *p = d->prim ? d->prim : d;
    RCC_Func *f = NULL;
    int n;
    if (d->defined & 4) return;
    if (d->sp == RCC_SP_RUNTIME || (d->sp == RCC_SP_INITFN && !d->cfn)) return;
    if (d->alias) { d->next = S->aliases; S->aliases = d; return; }
    if (d->autoret) RCC_xneedret(S, d);
    if (!d->cfn && !RCC_xfindbody(S, p)) return;
    if (RCC_xelsewhere(S, p)) return;
    if (d->prim) { d->elems = p->elems; d->nelem = p->nelem; if (d->variant == 2) d->parms->next->next = p->parms->next; else d->parms = p->parms; d->ns = p->ns; }
    n = S->x->nvec;
    if (d->cfn && d->eltwise) { RCC_dropfunc(S, d->cfn, 0); d->cfn = NULL; } /* there is something faster */
    if (d->cfn) { f = d->cfn; d->cfn = NULL; }
    else f = RCC_xcompile(S, d);
    d->defined |= 1;
    if (S->opt) { /* see opt.c */
        struct RCC_XState *x = S->x;
        int i;
        for (i = 1; i < f->nins; i++) if (f->ins[i].op == RCC_ADDR && f->ins[i].uses) RCC_need(S, S->lsym[f->ins[i].a].decl);
        d->defined |= 4;
        d->ir = f;
        d->ireh = d->eh;
        RCC_GROW(S, x->irs, x->nirs, x->cirs);
        x->irs[x->nirs++] = d;
    } else {
        RCC_emitfunc(S, d, f);
        RCC_xemiteh(S, d->eh, f);
        if (d->cexpr && n == S->x->nvec) d->cfn = f; /* may still be evaluated */
        else RCC_dropfunc(S, f, 0);
        RCC_xaliases(S, d);
    }
    if (!RCC_xisweak(S, p) && !RCC_xinternal(S, p) && (p->sp == RCC_SP_CTOR || p->sp == RCC_SP_DTOR) && !d->variant) { /* other files expect all variants */
        if (p->sc->cls->nvb) RCC_xneed(S, RCC_xvariant(S, p, 2));
        if (p->sp == RCC_SP_DTOR && p->virt) RCC_xneed(S, RCC_xvariant(S, p, 3));
    }
    RCC_reset(&S->tmp);
}

static void RCC_xdrain(RCC_State *S) {
    struct RCC_XState *x = S->x;
    int i;
    for (;;) {
        while (x->ipend < x->npend) {
            RCC_Decl *d = x->pend[x->ipend++];
            if (d->kind == RCC_D_FUNC) RCC_xemitfn(S, d);
            else if (d->sp >= RCC_SP_VTABLE && d->sp <= RCC_SP_CVTABLE) RCC_xemittable(S, d);
            else RCC_xemitvar(S, d);
        }
        for (i = 0; i < x->nvts; i++) { /* vtables that this file must provide */
            RCC_Cls *c = x->vts[i];
            if (c->vtdone || RCC_xvtmode(S, c) != 2) continue;
            c->vtdone = 1;
            RCC_xneed(S, RCC_xvtable(S, c));
        }
        if (x->ipend == x->npend && !RCC_xtlsend(S) && !RCC_xwritefns(S) && x->ipend == x->npend) break;
    }
    for (i = 0; i < x->ntls; i++) if (!RCC_xinternal(S, x->tls[i])) { /* other files call it by the name of the variable */
        int from = RCC_link(S, x->tlsfn), to = RCC_link(S, RCC_xtlsname(S, x->tls[i])); /* they may move S->lsym */
        RCC_LSym *y = &S->lsym[from], *z = &S->lsym[to];
        z->sec = y->sec;
        z->val = y->val;
        z->size = y->size;
        z->type = y->type;
        z->bind = RCC_GLOBAL;
    }
    { RCC_Decl *d; /* __attribute__((alias)) */
      for (d = S->aliases; d; d = d->next) {
          int from = RCC_global(S, RCC_fmt(S, "%s%s", S->os == RCC_MACOS ? "_" : "", d->alias)), to = RCC_link(S, d);
          if (!S->lsym[from].sec) RCC_error(S, d->loc, "alias of unknown symbol '%s'", d->alias);
          S->lsym[to].sec = S->lsym[from].sec;
          S->lsym[to].val = S->lsym[from].val;
          S->lsym[to].size = S->lsym[from].size;
      } }
}

/* ---- names for the linker ---- */

static void RCC_xlinkname(RCC_State *S, RCC_Decl *d) {
    if (d->named) return;
    d->named = 1;
    if (!d->asmname) {
        int plain = !d->name || (d->sc == S->x->abi && d->sc) || !d->sc;
        if (d->kind == RCC_D_FUNC && ((d->linkc && !d->from) || (d->sc == S->x->glob && d->name == S->x->y_main))) plain = 1;
        if (d->kind == RCC_D_VAR && (d->linkc || (d->sc == S->x->glob && !S->x->hastags && !d->mod)) && !d->from) plain = 1;
        if (!plain) d->asmname = RCC_fmt(S, "%s%s", S->os == RCC_MACOS ? "_" : "", RCC_xmangle(S, d));
    }
    if (d->sp >= RCC_SP_THUNK && d->sp != RCC_SP_INVOKER) return;
    if (!d->sc || d->sc == S->x->abi) return;
    if (RCC_xinternal(S, d)) d->is_static = 1;
    else {
        d->is_static = 0;
        if (d->defined & 1 && !d->weak && RCC_xisweak(S, d)) d->weak = 1;
        if (d->kind == RCC_D_FUNC && !d->weak && (d->implicit || (d->from && !d->tmplt) || RCC_xisweak(S, d))) d->weak = 1;
        if (RCC_xelsewhere(S, d->prim ? d->prim : d)) { d->weak = 0; d->gnu_inline = 1; } /* not weak, so that the linker reports it if it is not there */
    }
}
