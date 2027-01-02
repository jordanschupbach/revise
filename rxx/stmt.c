/* Statements, local variables and lambda expressions. */


/* ---- things that are parsed more than once ---- */

/* The place that remembers the declaration made at a token, so that parsing
   the same function again finds the same local class, lambda or variable. */
static RCC_Decl **RCC_xmemo(RCC_State *S, RCC_Tok *at) {
    struct RCC_XState *x = S->x;
    uint32_t h;
    int i;
    if (x->nmemo * 2 >= x->mmemo) {
        int n = x->mmemo, m = n ? n * 2 : 256;
        void *old = x->memo;
        x->memo = RCC_xrealloc(S, NULL, (size_t)m * sizeof *x->memo);
        memset(x->memo, 0, (size_t)m * sizeof *x->memo);
        x->mmemo = m;
        x->nmemo = 0;
        for (i = 0; i < n; i++) {
            RCC_Decl **p;
            RCC_Decl *infn = x->c.infn;
            RCC_Scp *sc = x->c.sc;
            int pidx = x->c.pidx, xp = x->c.xp;
            struct { RCC_Tok *at; RCC_Decl *infn, *d; RCC_Scp *sc; int pidx, xp; } o;
            memcpy(&o, (char *)old + (size_t)i * sizeof o, sizeof o);
            if (!o.at) continue;
            x->c.infn = o.infn; x->c.sc = o.sc; x->c.pidx = o.pidx; x->c.xp = o.xp;
            p = RCC_xmemo(S, o.at);
            *p = o.d;
            x->c.infn = infn; x->c.sc = sc; x->c.pidx = pidx; x->c.xp = xp;
        }
        free(old);
    }
    h = RCC_xmix(RCC_xmix((uint32_t)(at - x->toks), (uint32_t)((uintptr_t)x->c.infn >> 4)), (uint32_t)((uintptr_t)x->c.sc >> 4) + (uint32_t)x->c.pidx + (uint32_t)x->c.xp * 977);
    for (i = (int)(h & (uint32_t)(x->mmemo - 1)); x->memo[i].at; i = (i + 1) & (x->mmemo - 1))
        if (x->memo[i].at == at && x->memo[i].infn == x->c.infn && x->memo[i].sc == x->c.sc && x->memo[i].pidx == x->c.pidx && x->memo[i].xp == x->c.xp) return &x->memo[i].d;
    x->memo[i].at = at;
    x->memo[i].infn = x->c.infn;
    x->memo[i].sc = x->c.sc;
    x->memo[i].pidx = x->c.pidx;
    x->memo[i].xp = x->c.xp;
    x->nmemo++;
    return &x->memo[i].d;
}

/* ---- scopes ---- */

typedef struct { int base; RCC_Clean *cl; RCC_Bctx b; } RCC_Block;

static void RCC_xopen(RCC_State *S, RCC_Block *b, RCC_Tok *brace) {
    b->base = S->nscope;
    b->cl = S->x->fn.cl;
    b->b.up = S->x->fn.bctx;
    b->b.open = brace;
    b->b.stmt = brace ? NULL : RCC_POS(S);
    b->b.cl = b->cl;
    S->x->fn.bctx = &b->b;
    S->level++;
}

static void RCC_xclose(RCC_State *S, RCC_Block *b) {
    RCC_xpopclean(S, b->cl);
    S->x->fn.bctx = b->b.up;
    S->level--;
    RCC_unbind(S, b->base);
    S->x->serial++;
}

/* ---- variables ---- */

/* Copy-initializes a variable of type *t from n, like RCC_xparseinit. */
static RCC_Node *RCC_xcopyinit(RCC_State *S, RCC_Type **t, RCC_Node *n, uint32_t loc) {
    if ((*t)->xk == RCC_XK_CTAD) *t = RCC_xqual(S, RCC_xctad(S, (*t)->td, n, 0, 0, loc), (*t)->quals);
    if (RCC_xhasauto(*t)) *t = RCC_xdeduceauto(S, *t, n, loc);
    return RCC_xconvert(S, n, (*t)->ref ? *t : RCC_xuq(S, *t), 0, "initialization");
}

/* Gives a local variable its storage and its value, and destroys it later. */
static void RCC_xinitlocal(RCC_State *S, RCC_Decl *d, RCC_Node *n, RCC_Clean *m) {
    RCC_Type *t = d->ty;
    RCC_Adr a;
    int al, v, nrvo = 0;
    RCC_Clean *c;
    if (!t->ref && ((RCC_isrec(t) && !t->rec) || (RCC_xisclass(t) && !RCC_xcomplete(S, t)))) RCC_error(S, d->loc, "'%s' is incomplete", RCC_xtystr(S, t));
    if (t->kind == RCC_VOID || (t->kind == RCC_ARRAY && t->len < 0)) RCC_error(S, d->loc, "variable '%s' has an incomplete type", d->name ? d->name->name : "");
    al = RCC_alignof(S, t);
    if (d->align > al) al = d->align;
    if (d->name && d->name == S->x->fn.nrvoname && !t->ref && t == S->curfn->ty->base && !S->x->fn.nrvo && S->retslot) {
        d->vla = 1;
        d->slot = S->retslot;
        S->x->fn.nrvo = d;
        nrvo = 1;
    } else {
        int64_t sz = RCC_sizeof(S, t);
        d->vla = al > 16;
        if (d->vla) { v = RCC_xroom(S, sz, al); d->slot = RCC_newslot(S, 8, 8); RCC_store(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, v, 0); }
        else d->slot = RCC_newslot(S, sz + !sz, al);
    }
    if (n) {
        RCC_xextend(n, t->ref != 0);
        if (t->ref || (t->kind < RCC_ARRAY && !RCC_xisvalue(n))) {
            v = RCC_gen(S, t->ref ? RCC_xaddr(S, n, t) : n);
            if (S->cur) RCC_genstore(S, RCC_declref(S, d), t->ref ? t : t->uq, v);
        } else {
            a = RCC_declref(S, d);
            RCC_xgeninto(S, n, a);
        }
    }
    v = S->cur && !t->ref ? RCC_xbehind(S, m, RCC_declref(S, d), t) : 0;
    if (!d->stay) RCC_xendinit(S, m);
    if (v && S->cur) RCC_store(S, RCC_I32, RCC_slotaddr(S, v), 0, RCC_iconst(S, RCC_I32, 0), 0);
    if (!t->ref) {
        c = RCC_xpushdtor(S, RCC_declref(S, d), t, 0);
        if (nrvo) S->x->fn.nrvocl = c;
    }
    if (d->cleanup) {
        RCC_Node *x = RCC_node(S, RCC_N_VAR, t, NULL, NULL);
        RCC_Look l;
        x->u.d = d;
        if (!RCC_xlookup(S, d->cleanup, &l) || !l.fn) RCC_error(S, d->loc, "'%s' is not a function", d->cleanup->name);
        x = RCC_xcallfn(S, l.fn->d, NULL, RCC_xaddr(S, x, NULL), d->loc, 0);
        RCC_xpush(S, RCC_CL_FREE)->node = x;
    }
}

/* Remembers the value of a constant, to use it in constant expressions. */
/* Can n be a constant? Only calls and variables decide that here. */
static int RCC_xmaybeconst(const RCC_Node *n) {
    const RCC_Node *p;
    if (!n) return 1;
    if (n->op == RCC_N_ASSIGN || n->op == RCC_N_TMP) return 0;
    if (n->op == RCC_N_VAR) return n->u.d->kind == RCC_D_LOCAL ? n->u.d->cbuf != NULL : n->u.d->kind != RCC_D_VAR || n->u.d->cexpr || n->ty->quals & RCC_CONST;
    if (n->op == RCC_N_CALL) {
        for (p = n->a; p && p->op != RCC_N_VAR; p = p->a) {}
        if (!p || !p->u.d->cexpr) return 0;
    }
    for (p = n->b; p; p = p->next) if (!RCC_xmaybeconst(p)) return 0;
    return RCC_xmaybeconst(n->a) && RCC_xmaybeconst(n->c);
}

static void RCC_xkeepconst(RCC_State *S, RCC_Decl *d, RCC_Node *n) {
    RCC_Type *t = d->ty;
    int64_t v;
    while (n && n->op == RCC_N_CAST && RCC_xisint(n->ty) && RCC_xisint(n->a->ty)) n = n->a;
    if (n) n = RCC_xconstvar(S, n);
    if (!n || !(t->quals & RCC_CONST) || t->quals & RCC_VOLATILE || !(RCC_xisint(t) || t->isenum) || n->op != RCC_N_CONST) return;
    v = RCC_wrap(S, t, n->u.i);
    d->cbuf = RCC_alloc(S, &S->perm, 8);
    { int i; for (i = 0; i < 8; i++) d->cbuf[i] = (char)(v >> (8 * i)); }
}


/* A reference to a static object: which one is known here. */
static void RCC_xkeepref(RCC_State *S, RCC_Decl *d, RCC_Node *n) {
    const RCC_CRel *k = NULL;
    int64_t add = 0;
    for (;; n = n->a) {
        if (n->op == RCC_N_MEMBER && n->u.fld->bitw < 0 && !n->u.fld->ty->ref) { add += n->u.fld->off; continue; }
        if (n->op != RCC_N_DEREF) break;
        if (n->a->op == RCC_N_ADDR) { n = n->a; continue; }
        if (n->a->op != RCC_N_VAR || !n->a->u.d->ty->ref || (k = n->a->u.d->crel) == NULL || !k->d) return;
        n = n->a;
        break;
    }
    if (n->op != RCC_N_VAR || (!k && (n->u.d->kind != RCC_D_VAR || n->u.d->tls || n->u.d->ty->ref))) return;
    d->cbuf = RCC_alloc(S, &S->perm, 8);
    d->crel = RCC_alloc(S, &S->perm, sizeof *d->crel);
    d->crel->d = k ? k->d : n->u.d;
    d->crel->add = add + (k ? k->add : 0);
}

static RCC_Decl *RCC_xhidden(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_LOCAL, NULL, t);
    d->lc = S->x->c.lc;
    d->leaffn = S->fnid;
    d->loc = loc;
    return d;
}

static void RCC_xlocalvar(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d;
    RCC_Type *t = a->cexpr ? RCC_xqual(S, dc->ty, RCC_CONST) : dc->ty;
    RCC_Node *n;
    RCC_Clean *m = S->x->fn.cl;
    if (dc->id.qual) RCC_error(S, dc->loc, "a local variable cannot have a qualified name");
    if (a->is_static || a->tls || (a->cexpr && (t->kind >= RCC_ARRAY || t->xk == RCC_XK_CTAD || t->ref))) {
        RCC_Decl **p = RCC_xmemo(S, RCC_POS(S));
        if (!*p) {
            d = *p = RCC_xnewdecl(S, RCC_D_VAR, dc->id.y, t);
            d->loc = dc->loc;
            d->align = a->align;
            d->tls = a->tls;
            d->cexpr = a->cexpr;
            d->imm = a->imm;
            d->defined = 1;
            d->hidden = a->hidden;
            d->sc = RCC_xfnscope(S);
            d->inclass = !a->is_static; /* only exists as an optimization */
            if (d->inclass) d->is_static = 1;
            else if (S->x->c.infn && RCC_xisweak(S, S->x->c.infn)) d->inlvar = 1;
            else d->is_static = 1;
            d->val = ++S->x->nstatic;
            RCC_xdiscr(S, d);
        }
        d = *p;
        { RCC_Scp *sc = d->sc; RCC_xbindlocal(S, d); d->sc = sc; }
        RCC_xstaticlocal(S, d);
        if (S->f && !d->cexpr && !d->cdyn && S->curfn && RCC_xmayeval(S->curfn) && !(RCC_xcv(d->ty) & RCC_CONST)) RCC_load(S, RCC_U8, RCC_declref(S, d).v, 0, 0); /* not in a constant expression */
        RCC_xonlyct(S, d, d->ty, d->loc);
        return;
    }
    d = RCC_xnewdecl(S, RCC_D_LOCAL, dc->id.y, t);
    d->loc = dc->loc;
    d->align = a->align;
    d->cleanup = a->cleanup;
    d->leaffn = S->fnid;
    d->cexpr = a->cexpr;
    RCC_xonlyct(S, d, t, d->loc);
    RCC_xbindlocal(S, d);
    if (a->cexpr) { /* a scalar: find out its value first */
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        n = RCC_xparseinit(S, &t, d->loc);
        if (!n || !RCC_xconstbytes(S, n, t, &d->cbuf, &d->crel)) RCC_error(S, d->loc, "initializer of '%s' is not constant%s%s", dc->id.y->name, S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        d->ty = t;
        n = RCC_xconstnode(S, d);
        RCC_xkeepconst(S, d, n);
    } else {
        RCC_Tok *p = RCC_POS(S), *e;
        n = RCC_xparseinit(S, &t, d->loc);
        d->ty = t;
        if (n) RCC_xkeepconst(S, d, n);
        if (t != dc->ty) RCC_xonlyct(S, d, t, d->loc);
        if (n && t->ref && !d->cbuf && !RCC_xisdep(n)) RCC_xkeepref(S, d, n);
        if (n && !d->cbuf && (RCC_xisint(t) || t->isenum) && (t->quals & (RCC_CONST | RCC_VOLATILE)) == RCC_CONST && n->op != RCC_N_VAR && RCC_xmaybeconst(n)) {
            RCC_Soft s; /* compute it */
            e = RCC_POS(S);
            if (RCC_TRY(S, s)) {
                RCC_Node *m2;
                RCC_xpushfn(S);
                RCC_xevalfn(S);
                RCC_xseek(S, p);
                m2 = RCC_xparseinit(S, &t, d->loc);
                if (!RCC_xconstbytes(S, m2, t, &d->cbuf, &d->crel) || d->crel) d->cbuf = NULL, d->crel = NULL;
                RCC_xdropfn(S);
                RCC_xpopfn(S);
                RCC_xsoftout(S, &s, 0);
            } else { RCC_xsoftout(S, &s, 1); d->cbuf = NULL; }
            RCC_xseek(S, e);
        }
    }
    if (n && RCC_xisdep(n)) RCC_error(S, d->loc, "unresolved initializer");
    d->stay = S->x->stay;
    S->x->stay = 0;
    RCC_xinitlocal(S, d, n, m);
}

/* auto [a, b] = init; */
/* A static variable without a name of its own. */
static RCC_Decl *RCC_xstaticbind(RCC_State *S, const RCC_Decl *a, RCC_Type *t, int i, uint32_t loc) {
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_VAR, RCC_intern(S, RCC_fmt(S, "_ZB.%d", ++S->x->nstatic)), t);
    d->is_static = 1;
    d->defined = 1;
    d->tls = a->tls;
    d->cexpr = a->cexpr;
    d->imm = a->imm;
    d->loc = loc;
    d->val = i;
    d->sc = S->x->c.local ? RCC_xfnscope(S) : S->x->c.sc;
    if (!i && !S->x->c.local && S->std >= 2026) RCC_xaddname(S, d->sc, d, d->name); /* only for reflection */
    return d;
}

/* get<i>(e), for the tuple e; *et is the type of the element. */
static RCC_Node *RCC_xbindget(RCC_State *S, RCC_Decl *e, int i, RCC_Type **et, uint32_t loc) {
    RCC_Type *t = RCC_xnoref(e->ty), *u = RCC_xuq(S, t), *s, *r;
    RCC_Node *arg = RCC_xuse(S, e, loc), *f;
    RCC_Look l, m;
    RCC_Targ g[2];
    RCC_Id id;
    RCC_xlookin(S, S->x->std, S->x->y_telem, &l);
    memset(g, 0, sizeof g);
    g[0].k = RCC_A_VAL;
    g[0].ty = l.tag->tm->np && l.tag->tm->p[0].ty && !l.tag->tm->p[0].ty->dep ? l.tag->tm->p[0].ty : S->t_size;
    g[0].v = i;
    g[1].k = RCC_A_TYPE;
    g[1].ty = RCC_xqual(S, u, RCC_xcv(t));
    s = RCC_xspecialize(S, l.tag, RCC_xdupargs(S, g, 2), 2, loc);
    if (!RCC_xcomplete(S, s) || !RCC_xlookin(S, RCC_xclsof(s)->sc, S->x->y_type, &m) || !(m.d || m.tag)) RCC_error(S, loc, "std::tuple_element has no type");
    *et = (m.d ? m.d : m.tag)->ty;
    if (e->ty->ref != 1) arg = RCC_xderef(S, RCC_xaddr(S, arg, NULL), arg->ty, 2);
    memset(&id, 0, sizeof id);
    id.y = S->x->y_get;
    id.loc = loc;
    id.args = RCC_xdupargs(S, g, 1);
    id.nargs = 1;
    id.hasargs = 1;
    RCC_xlookin(S, RCC_xclsof(u)->sc, S->x->y_get, &id.l);
    if (id.l.fn && id.l.fn->d->tm && id.l.fn->d->meth) f = RCC_xcall(S, RCC_xovlnode(S, &id, arg), NULL, loc);
    else { memset(&id.l, 0, sizeof id.l); f = RCC_xcall(S, RCC_xovlnode(S, &id, NULL), arg, loc); }
    r = RCC_xvc(f) ? RCC_xref(S, *et, RCC_xvc(f)) : *et;
    f = RCC_xconvert(S, f, r, 0, "structured binding");
    arg = RCC_node(S, RCC_N_XDESIG, r, f, NULL); /* with the type of the reference */
    return arg;
}

/* The names in [a, b, ...c]. */
typedef struct { RCC_Sym *y[64]; int n, pack; RCC_Decl *pk; } RCC_Names; /* pack: which one is a pack, or -1 */

/* There are cnt elements for the names: how many of them does the pack get? */
static void RCC_xbindcount(RCC_State *S, RCC_Names *b, int64_t cnt, uint32_t loc) {
    int64_t n = cnt - b->n + 1;
    if (b->pack < 0 ? cnt != b->n : n < 0) RCC_error(S, loc, "%d names for %lld elements", b->n, (long long)cnt);
    if (b->pack < 0) return;
    b->pk = RCC_xnewdecl(S, RCC_D_PACK, b->y[b->pack], NULL);
    b->pk->loc = loc;
    b->pk->nelem = (int)n;
    b->pk->val = 1;
    b->pk->elems = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *b->pk->elems);
    RCC_xbindlocal(S, b->pk);
    S->x->c.npack++;
}

/* Declares what stands for element i, of type t. */
static RCC_Decl *RCC_xbind1(RCC_State *S, RCC_Names *b, int i, RCC_Decl *e, RCC_Type *t, uint32_t loc) {
    int in = b->pk ? i - b->pack : -1;
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_BIND, b->y[!b->pk || in < 0 ? i : in < b->pk->nelem ? b->pack : i - b->pk->nelem + 1], t);
    d->alt = e;
    d->loc = loc;
    if (b->pk && in >= 0 && in < b->pk->nelem) { d->lc = S->x->c.lc; b->pk->elems[in] = d; } else RCC_xdeclname1(S, d);
    return d;
}

static void RCC_xbindto(RCC_State *S, RCC_Decl *e, RCC_Names *b, uint32_t loc) {
    RCC_Type *t = RCC_xnoref(e->ty), *u = RCC_xuq(S, t);
    RCC_Cls *c;
    RCC_Look l;
    int i, n;
    if (t->kind == RCC_ARRAY) {
        RCC_xbindcount(S, b, t->len, loc);
        for (i = 0; i < t->len; i++) RCC_xbind1(S, b, i, e, t->base, loc)->val = i;
        return;
    }
    if (!RCC_xisclass(u) || !RCC_xcomplete(S, u)) RCC_error(S, loc, "cannot take '%s' apart", RCC_xtystr(S, t));
    c = RCC_xclsof(u);
    if (S->x->std && RCC_xlookin(S, S->x->std, S->x->y_tsize, &l) && l.tag && l.tag->kind == RCC_D_TMPL) {
        RCC_Targ g[2];
        RCC_Type *sz;
        memset(g, 0, sizeof g);
        g[0].k = RCC_A_TYPE;
        g[0].ty = RCC_xqual(S, u, RCC_xcv(t));
        sz = RCC_xspecialize(S, l.tag, RCC_xdupargs(S, g, 1), 1, loc);
        RCC_Look v;
        if (RCC_xcomplete(S, sz) && RCC_xlookin(S, RCC_xclsof(sz)->sc, S->x->y_value, &v)) {
            int64_t cnt = -1;
            if (v.d && v.d->kind == RCC_D_VAR) { RCC_xneedvar(S, v.d); cnt = 0; if (v.d->cbuf) memcpy(&cnt, v.d->cbuf, (size_t)RCC_sizeof(S, v.d->ty)); }
            else if (v.d && v.d->kind == RCC_D_ENUM) cnt = v.d->val;
            RCC_xbindcount(S, b, cnt, loc);
            n = (int)cnt;
            RCC_xlookin(S, S->x->std, S->x->y_telem, &l);
            for (i = 0; i < n; i++) {
                RCC_Type *et, *ft;
                RCC_Decl *h;
                RCC_Node *f;
                int own = !S->f;
                if (own) { RCC_xpushfn(S); RCC_xevalfn(S); }
                f = RCC_xbindget(S, e, i, &et, loc);
                ft = f->ty; /* f may be gone after the next line */
                if (own) { RCC_xdropfn(S); RCC_xpopfn(S); }
                if (e->kind == RCC_D_VAR) { /* a static reference, which refers to the element from the start */
                    h = RCC_xstaticbind(S, e, ft, i, loc);
                    h->bind = e;
                    if (S->x->c.local) RCC_xstaticlocal(S, h);
                    else { h->btok = RCC_POS(S); RCC_xneed(S, h); }
                } else {
                    RCC_Clean *k = S->x->fn.cl;
                    h = RCC_xhidden(S, ft, loc);
                    RCC_xinitlocal(S, h, f->a, k);
                }
                { RCC_Decl *o = RCC_xbind1(S, b, i, h, et, loc); o->val = -1; if (h->kind == RCC_D_LOCAL) h->bind = o; }
            }
            return;
        }
    }
    { /* the members, all of one class */
        RCC_Field *f;
        for (n = 0; ;) {
            int own = 0;
            for (f = u->rec->fields; f; f = f->next) if (!f->isbase && !(f->bitw >= 0 && !f->name)) own++;
            if (own) break;
            for (i = 0; i < c->nbase && RCC_xclsof(c->base[i].ty)->empty; i++) {}
            if (i == c->nbase) break;
            u = c->base[i].ty;
            c = RCC_xclsof(u);
        }
        for (f = u->rec->fields; f; f = f->next) n += !(f->isbase || (f->bitw >= 0 && !f->name));
        RCC_xbindcount(S, b, n, loc);
        for (f = u->rec->fields, i = 0; f; f = f->next) {
            RCC_Name *nm = f->name ? RCC_xentry(S, c->sc, f->name, 0) : NULL;
            RCC_Decl *d;
            if (f->isbase || (f->bitw >= 0 && !f->name)) continue;
            if (!nm || !nm->d) RCC_error(S, loc, "cannot bind to an unnamed member");
            d = RCC_xbind1(S, b, i++, e, f->ty->ref || f->mut ? f->ty : RCC_xqual(S, f->ty, RCC_xcv(t)), loc);
            d->fld = f;
            d->prim = nm->d;
            if (d->prim->twice) { d->prim = RCC_xnewdecl(S, RCC_D_FIELD, f->name, f->ty); d->prim->sc = c->sc; d->prim->fld = f; }
        }
    }
}

static RCC_Node *RCC_xbinding(RCC_State *S, RCC_Decl *d, uint32_t loc) {
    RCC_Node *n = RCC_xuse(S, d->alt, loc);
    if (d->prim) return RCC_xfieldof(S, n, d->prim, loc);
    if (d->val < 0) return n;
    return RCC_xsubscript(S, n, RCC_num(S, S->t_size, d->val), loc);
}

static void RCC_xbindnames(RCC_State *S, RCC_Names *b) {
    const RCC_Scp *s = S->x->c.sc;
    b->n = 0;
    b->pack = -1;
    b->pk = NULL;
    RCC_expect(S, '[');
    do {
        uint32_t loc = S->tok.loc;
        if (RCC_accept(S, RCC_T_ELLIPSIS)) {
            RCC_XSINCE(loc, 2026, "a pack in a structured binding");
            while (s && s->kind != RCC_S_TPARM) s = s->up;
            if (!s && !S->x->c.xp && !strchr(S->tok.u.id->name, '#')) RCC_error(S, loc, "a structured binding can only have a pack in a template");
            if (b->pack >= 0) RCC_error(S, loc, "a structured binding cannot have two packs");
            b->pack = b->n;
        }
        if (S->tok.k != RCC_T_ID || b->n == 64) RCC_error(S, S->tok.loc, "expected a name");
        b->y[b->n++] = S->tok.u.id;
        RCC_next(S);
        if (S->tok.k == '[' && RCC_LA(S, 1) == '[') { RCC_XSINCE(S->tok.loc, 2026, "an attribute in a structured binding"); RCC_xattrs(S, NULL); }
    } while (RCC_accept(S, ','));
    RCC_expect(S, ']');
}

/* A variable without a name, which the value of a structured binding or a part of it is stored in. */
static RCC_Decl *RCC_xkeep(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Type *t = RCC_xdecayty(S, n->ty);
    RCC_Decl *d = RCC_xhidden(S, t, loc);
    RCC_xinitlocal(S, d, RCC_xconvert(S, n, t, 0, "condition"), S->x->fn.cl);
    return d;
}

/* Parses the initializer of a structured binding, of type *t. An array is copied. */
static RCC_Node *RCC_xbindinit(RCC_State *S, RCC_Type **t, uint32_t loc) {
    if (((S->tok.k == '=' && RCC_LA(S, 1) != '{') || ((S->tok.k == '{' || S->tok.k == '(') && S->tok.len > 1)) && !(*t)->ref) {
        RCC_Tok *p = RCC_POS(S);
        RCC_Node *i;
        RCC_next(S);
        i = RCC_xassign(S);
        if (i->ty->kind == RCC_ARRAY) {
            if (p->k != '=' && RCC_POS(S) == p + p->len) RCC_next(S);
            *t = RCC_xqual(S, RCC_xuq(S, i->ty), (*t)->quals);
            return RCC_xcopyarray(S, i, p->k == '=' ? 0 : RCC_I_DIRECT, loc);
        }
        RCC_xseek(S, p);
    }
    return RCC_xparseinit(S, t, loc);
}

/* cond: this is a condition, 2 for that of a switch. Returns the variable with its value. */
static RCC_Decl *RCC_xbindings(RCC_State *S, int cond) {
    RCC_Decl a, *d, *r = NULL;
    RCC_Type *t;
    RCC_Names b;
    RCC_Node *i;
    RCC_Clean *m = S->x->fn.cl, *c;
    uint32_t loc = S->tok.loc;
    uint8_t stay = S->x->stay;
    S->x->stay = 0;
    memset(&a, 0, sizeof a);
    RCC_xattrs(S, &a);
    t = RCC_xptrops(S, RCC_xdeclspec(S, &a), &a);
    RCC_xbindnames(S, &b);
    if (a.cexpr || a.imm) RCC_XSINCE(loc, 2026, "a 'constexpr' structured binding");
    if (a.cexpr) t = RCC_xqual(S, t, RCC_CONST);
    if (!S->x->c.local || a.is_static || a.tls || a.cexpr) { /* one object, whose parts are then found in it */
        d = RCC_xstaticbind(S, &a, t, 0, loc);
        d->btok = RCC_POS(S);
        if (S->x->c.local) RCC_xstaticlocal(S, d);
        else { RCC_xseek(S, RCC_xstaticvar(S, d)); RCC_xneed(S, d); }
        RCC_xbindto(S, d, &b, loc);
        if (cond) return d;
        RCC_expect(S, ';');
        return d;
    }
    d = RCC_xhidden(S, t, loc);
    i = RCC_xbindinit(S, &t, loc);
    d->ty = t;
    d->align = a.align;
    if (t->ref) RCC_xkeepref(S, d, i);
    d->stay = 1; /* temporaries live until all names are bound */
    RCC_xinitlocal(S, d, i, m);
    for (c = S->x->fn.cl; c != m; c = c->up) if (c->depth != 2 && !(c == S->x->fn.cl && !t->ref && RCC_xhasdtor(S, t))) c->depth = 3;
    if (cond) { i = RCC_xuse(S, d, loc); r = RCC_xkeep(S, cond == 1 ? RCC_xbool(S, i) : RCC_xisclass(i->ty) ? RCC_xtoscalar(S, i, 0) : i, loc); } /* before the parts are taken */
    RCC_xbindto(S, d, &b, loc);
    for (c = S->x->fn.cl; c != m; c = c->up) c->depth = c->depth == 3 ? 0 : 2;
    if (!stay) RCC_xendinit(S, m);
    if (!cond) RCC_expect(S, ';');
    return r;
}

/* ---- is it a declaration? ---- */

static int RCC_xisdecl(RCC_State *S) {
    RCC_Tok *p = RCC_POS(S), *q;
    int k = S->tok.k, r;
    switch (k) {
    case RCC_K_typedef: case RCC_K_extern: case RCC_K_static: case RCC_K_register: case RCC_K_inline: case RCC_K__Thread_local:
    case RCC_K_struct: case RCC_K_class: case RCC_K_union: case RCC_K_enum: case RCC_K_const: case RCC_K_volatile: case RCC_K_constexpr:
    case RCC_K_using: case RCC_K_namespace: case RCC_K__Static_assert: case RCC_K__Alignas: case RCC_K_auto: case RCC_K_constinit: case RCC_K_consteval:
        if (k != RCC_K_auto || (p[1].k != '(' && p[1].k != '{')) return 1;
        q = p + 1;
        goto after;
    case RCC_K___attribute__: case '[':
        if (k == '[' && p[1].k == ':') { if (p[p->len + 1].k != RCC_T_SCOPE) return 0; break; } /* [: r :] alone is a type only after typename */
        if (k == '[' && p[1].k != '[') return 0;
        RCC_xattrs(S, NULL);
        r = S->tok.k != ';' && RCC_xisdecl(S);
        RCC_xseek(S, p);
        return r;
    case RCC_K___extension__: RCC_next(S); r = RCC_xisdecl(S); RCC_xseek(S, p); return r;
    }
    if (!RCC_xistype(S)) return 0;
    /* a type: what follows it decides */
    if (k == RCC_T_ID || k == RCC_T_SCOPE || k == '[' || (k == RCC_K_decltype && p[p[1].len + 2].k == RCC_T_SCOPE)) {
        RCC_Id id;
        RCC_xid(S, &id, 0, NULL, NULL);
    } else {
        RCC_Soft s;
        if (RCC_TRY(S, s)) { RCC_xdeclspec(S, NULL); RCC_xsoftout(S, &s, 0); }
        else { RCC_xsoftout(S, &s, 1); return 0; }
    }
    q = RCC_POS(S);
    RCC_xseek(S, p);
after:
    if (q->k == '{' || q->k == '.' || q->k == ')' || q->k == ',') return 0;
    if (q->k == '(') { /* T(x); declares x */
        RCC_Tok *e = q + q->len + 1;
        q++;
        while (q->k == '*' || q->k == '&' || q->k == RCC_T_LAND || q->k == '(') q++;
        if (q->k == RCC_T_ID && q[1].k != ')') { /* T (X::*p) */
            RCC_xseek(S, q);
            r = RCC_xmemptrtok(S) != NULL;
            RCC_xseek(S, p);
            if (r) return 1;
        }
        if (q->k != RCC_T_ID) return 0;
        q++;
        while (q->k == ')' && q < e - 1) q++;
        if (q != e - 1) return 0;
        return e->k == ';' || e->k == '=' || e->k == '[' || e->k == '{' || e->k == '(';
    }
    return 1;
}

/* ---- conditions and loops ---- */

/* Jumps to t or e depending on the condition n. */
static void RCC_xcondjmp(RCC_State *S, RCC_Node *n, int t, int e) {
    n = RCC_xconstvar(S, RCC_xbool(S, n));
    if (RCC_xhastemp(n)) RCC_br(S, RCC_xfullexpr(S, n), t, e);
    else RCC_gencond(S, n, t, e);
}

/* A declaration in a condition; returns its value. */
static RCC_Node *RCC_xconddecl(RCC_State *S, int sw) {
    uint32_t loc;
    RCC_Decl a, *d;
    RCC_Dcl dc;
    RCC_Type *t;
    RCC_Look l;
    memset(&a, 0, sizeof a);
    RCC_xattrs(S, &a);
    loc = S->tok.loc;
    if (RCC_xisbinding(RCC_POS(S))) { RCC_XSINCE(loc, 2026, "a structured binding as a condition"); return RCC_xuse(S, RCC_xbindings(S, 1 + sw), loc); }
    t = RCC_xdeclspec(S, &a);
    RCC_xdeclarator(S, t, &dc, &a);
    RCC_xattrs(S, &a);
    RCC_xlocalvar(S, &dc, &a);
    RCC_xlookup(S, dc.id.y, &l);
    d = l.d;
    return RCC_xuse(S, d, dc.loc);
}

/* The end of the statement that starts at p. */
static RCC_Tok *RCC_xstmtend(RCC_Tok *p) {
    switch (p->k) {
    case '{': return p + p->len + 1;
    case RCC_K_if:
        p++;
        if (p->k == '!') p++;
        if (p->k == RCC_K_consteval) { p = RCC_xstmtend(p + 1); return p->k == RCC_K_else ? RCC_xstmtend(p + 1) : p; }
        while (p->k != '(') p++;
        p = RCC_xstmtend(p + p->len + 1);
        return p->k == RCC_K_else ? RCC_xstmtend(p + 1) : p;
    case RCC_K_for: case RCC_K_while: case RCC_K_switch: case RCC_K_template:
        while (p->k != '(') p++;
        return RCC_xstmtend(p + p->len + 1);
    case RCC_K_do: p = RCC_xstmtend(p + 1); break;
    case RCC_K_try:
        p = RCC_xstmtend(p + 1);
        while (p->k == RCC_K_catch) { p += 1 + p[1].len + 1; p += p->len + 1; }
        return p;
    case RCC_K_case: case RCC_K_default:
        while (p->k != ':') p += p->k == '(' || p->k == '{' || p->k == '[' ? p->len + 1 : 1;
        return RCC_xstmtend(p + 1);
    case '[': if (p[1].k == '[') return RCC_xstmtend(p + p->len + 1); break;
    case RCC_T_ID: if (p[1].k == ':') return RCC_xstmtend(p + 2); break;
    }
    while (p->k != ';' && p->k != RCC_T_EOF && p->k != '}') p += p->k == '(' || p->k == '{' || p->k == '[' ? p->len + 1 : 1;
    return p + (p->k == ';');
}

static int RCC_xhassemi(const RCC_Tok *p) { /* (init; condition)? p is the '(' */
    const RCC_Tok *e = p + p->len;
    for (p++; p < e; p++) { if (p->k == '(' || p->k == '{' || p->k == '[') p += p->len; else if (p->k == ';') return 1; }
    return 0;
}

/* The first part of if (a; b), switch (a; b) and for (a; b; c). */
static void RCC_xinitstmt(RCC_State *S) { /* before a condition, or the range of a loop */
    if (RCC_accept(S, ';')) return;
    if (RCC_xisdecl(S)) { RCC_xdeclaration(S); return; }
    RCC_xfullexpr(S, RCC_xdiscard(S, RCC_xexpr(S)));
    RCC_expect(S, ';');
}

static void RCC_xsub(RCC_State *S) { /* a statement with a scope of its own */
    RCC_Block b;
    if (S->tok.k == '{') { RCC_xstmt(S); return; }
    RCC_xopen(S, &b, NULL);
    RCC_xstmt(S);
    RCC_xclose(S, &b);
}

static void RCC_xif(RCC_State *S) {
    int isconst = 0, t, e, end, neg = 0;
    uint8_t imm = S->x->c.imm;
    RCC_Block b;
    RCC_Node *n;
    RCC_next(S);
    if (S->tok.k == RCC_K_consteval || (S->tok.k == '!' && RCC_LA(S, 1) == RCC_K_consteval)) {
        RCC_XSINCE(S->tok.loc, 2023, "'if consteval'");
        neg = 1 + RCC_accept(S, '!');
        RCC_next(S);
        if (S->tok.k != '{') RCC_expect(S, '{');
        RCC_xopen(S, &b, NULL);
        n = RCC_node(S, RCC_N_XCEVAL, S->x->t_bool, NULL, NULL);
        t = RCC_newblk(S);
        e = RCC_newblk(S);
        if (neg == 1) RCC_xcondjmp(S, n, t, e); else RCC_xcondjmp(S, n, e, t);
        S->x->c.imm = imm | (neg == 1);
        goto branches;
    }
    if (S->tok.k == RCC_K_constexpr) RCC_XSINCE(S->tok.loc, 2017, "'if constexpr'");
    if (RCC_accept(S, RCC_K_constexpr)) isconst = 1;
    RCC_xopen(S, &b, NULL);
    if (S->tok.k != '(') RCC_expect(S, '(');
    t = RCC_xhassemi(RCC_POS(S));
    RCC_next(S);
    if (t) { RCC_XSINCE(S->tok.loc, 2017, "'if' with an initializer"); RCC_xinitstmt(S); }
    if (isconst) {
        RCC_Targ g;
        uint32_t loc = S->tok.loc;
        RCC_Decl *d = NULL;
        if (RCC_xisdecl(S)) { n = RCC_xconddecl(S, 0); if (n->op == RCC_N_VAR) d = n->u.d; else RCC_error(S, loc, "invalid condition"); }
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        n = RCC_xbool(S, d ? RCC_xuse(S, d, loc) : RCC_xexpr(S));
        if (!RCC_xconstant(S, n, S->x->t_bool, &g)) RCC_error(S, loc, "condition is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        RCC_expect(S, ')');
        if (g.v) { RCC_xsub(S); if (S->tok.k == RCC_K_else) RCC_xseek(S, RCC_xstmtend(RCC_POS(S) + 1)); }
        else { RCC_xseek(S, RCC_xstmtend(RCC_POS(S))); if (RCC_accept(S, RCC_K_else)) RCC_xsub(S); }
        RCC_xclose(S, &b);
        return;
    }
    n = RCC_xisdecl(S) ? RCC_xconddecl(S, 0) : RCC_xexpr(S);
    RCC_expect(S, ')');
    t = RCC_newblk(S);
    e = RCC_newblk(S);
    RCC_xcondjmp(S, n, t, e);
branches:
    RCC_start(S, t);
    RCC_xsub(S);
    if (neg) S->x->c.imm = imm | (neg == 2);
    if (S->tok.k == RCC_K_else) {
        RCC_next(S);
        end = RCC_newblk(S);
        if (S->cur) RCC_jmp(S, end);
        RCC_start(S, e);
        RCC_xsub(S);
        e = end;
    }
    S->x->c.imm = imm;
    if (S->cur) RCC_jmp(S, e);
    RCC_start(S, e);
    RCC_xclose(S, &b);
}

typedef struct { int brk, cont; RCC_Clean *bc, *cc; } RCC_LoopSave;

static void RCC_xinloop(RCC_State *S, RCC_LoopSave *l, int brk, int cont) {
    RCC_Fn *f = &S->x->fn;
    l->brk = S->brk; l->cont = S->cont; l->bc = f->brkcl; l->cc = f->contcl;
    S->brk = brk;
    f->brkcl = f->cl;
    if (cont) { S->cont = cont; f->contcl = f->cl; }
}

static void RCC_xoutloop(RCC_State *S, const RCC_LoopSave *l) {
    S->brk = l->brk; S->cont = l->cont; S->x->fn.brkcl = l->bc; S->x->fn.contcl = l->cc;
}

/* while and for, from the condition on. inc: the third part of a for. */
static void RCC_xloop(RCC_State *S, int isfor) {
    int body = RCC_newblk(S), cont = RCC_newblk(S), end = RCC_newblk(S), test = isfor ? RCC_newblk(S) : cont;
    RCC_LoopSave l;
    RCC_Tok *cond = RCC_POS(S), *inc = NULL, *after;
    RCC_Block b;
    if (isfor) {
        RCC_Tok *p = cond;
        while (p->k != ';') p += p->k == '(' || p->k == '{' || p->k == '[' ? p->len + 1 : 1;
        inc = ++p;
        while (p->k != ')') p += p->k == '(' || p->k == '{' || p->k == '[' ? p->len + 1 : 1;
        after = p + 1;
    } else {
        after = cond;
        while (after->k != ')') after += after->k == '(' || after->k == '{' || after->k == '[' ? after->len + 1 : 1;
        after++;
    }
    if (cond->k != ';' && RCC_xisdecl(S)) { /* a new variable each time around */
        int done = RCC_newblk(S);
        RCC_Node *n;
        RCC_jmp(S, test);
        RCC_start(S, test);
        RCC_xinloop(S, &l, end, 0);
        RCC_xopen(S, &b, NULL);
        n = RCC_xconddecl(S, 0);
        RCC_xcondjmp(S, n, body, done);
        RCC_start(S, body);
        if (isfor) { S->cont = cont; S->x->fn.contcl = S->x->fn.cl; } else { S->cont = cont; S->x->fn.contcl = b.cl; }
        RCC_xseek(S, after);
        RCC_xsub(S);
        after = RCC_POS(S);
        if (isfor) {
            if (S->cur) RCC_jmp(S, cont);
            RCC_start(S, cont);
            RCC_xseek(S, inc);
            if (S->tok.k != ')') RCC_xfullexpr(S, RCC_xdiscard(S, RCC_xexpr(S)));
        }
        RCC_xunwindto(S, b.cl);
        if (S->cur) RCC_jmp(S, test);
        RCC_start(S, done);
        RCC_xclose(S, &b);
        if (S->cur) RCC_jmp(S, end);
        RCC_start(S, end);
        RCC_xoutloop(S, &l);
        RCC_xseek(S, after);
        return;
    }
    if (cond->k == ';' || (!isfor && cond->k == RCC_K_true)) RCC_jmp(S, body);
    else if (S->opt && after - cond < 24) { /* test before entering, so that the loop has one jump */
        RCC_xcondjmp(S, RCC_xexpr(S), body, end);
    } else RCC_jmp(S, test);
    RCC_start(S, body);
    RCC_xinloop(S, &l, end, cont);
    RCC_xseek(S, after);
    RCC_xsub(S);
    after = RCC_POS(S);
    if (S->cur) RCC_jmp(S, cont);
    RCC_start(S, cont);
    if (isfor) {
        RCC_xseek(S, inc);
        if (S->tok.k != ')') RCC_xfullexpr(S, RCC_xdiscard(S, RCC_xexpr(S)));
        if (S->cur) RCC_jmp(S, test);
        RCC_start(S, test);
    }
    RCC_xseek(S, cond);
    if (cond->k == ';') RCC_jmp(S, body);
    else { RCC_xcondjmp(S, RCC_xexpr(S), body, end); if (S->tok.k != ';' && S->tok.k != ')') RCC_expect(S, isfor ? ';' : ')'); }
    RCC_start(S, end);
    RCC_xoutloop(S, &l);
    RCC_xseek(S, after);
}

static RCC_Node *RCC_xrangefn(RCC_State *S, RCC_Decl *r, RCC_Sym *y, uint32_t loc) { /* begin or end */
    RCC_Node *n = RCC_xuse(S, r, loc);
    RCC_Id id;
    RCC_Cls *c = RCC_xclsof(n->ty);
    RCC_Look a, b;
    memset(&id, 0, sizeof id);
    id.y = y;
    id.loc = loc;
    if (c && RCC_xlookin(S, c->sc, S->x->y_begin, &a) && RCC_xlookin(S, c->sc, S->x->y_end, &b)) {
        id.l = y == S->x->y_begin ? a : b;
        return RCC_xcall(S, RCC_xovlnode(S, &id, n), NULL, loc);
    }
    return RCC_xcall(S, RCC_xovlnode(S, &id, NULL), n, loc);
}

/* for (declaration : range); the current token starts the declaration */
static void RCC_xrangefor(RCC_State *S, RCC_Tok *colon) {
    uint32_t loc = S->tok.loc;
    RCC_Tok *decl = RCC_POS(S), *after;
    RCC_Decl *r, *b, *e, a;
    RCC_Type *t = RCC_xref(S, S->x->t_auto, 2), *bt, *et;
    RCC_Node *n, *en;
    RCC_Clean *m = S->x->fn.cl;
    RCC_LoopSave l;
    RCC_Block k;
    int body = RCC_newblk(S), cont = RCC_newblk(S), end = RCC_newblk(S), test = RCC_newblk(S);
    RCC_xseek(S, colon + 1);
    n = S->tok.k == '{' ? RCC_xbraces(S) : RCC_xexpr(S);
    if (n->op == RCC_N_XBRACE) { t = RCC_xqual(S, RCC_xdeduceauto(S, S->x->t_auto, n, loc), 0); n = RCC_xtemp(S, RCC_xbraceinit(S, t, n, RCC_I_LIST, loc)); t = RCC_xref(S, t, 2); }
    r = RCC_xhidden(S, t, loc);
    n = RCC_xcopyinit(S, &t, n, loc);
    r->ty = t;
    r->stay = S->std >= 2023;
    RCC_xinitlocal(S, r, n, m);
    RCC_expect(S, ')');
    after = RCC_POS(S);
    m = S->x->fn.cl;
    if (RCC_xnoref(t)->kind == RCC_ARRAY) {
        RCC_Type *at = RCC_xnoref(t);
        n = RCC_xrval(S, RCC_xuse(S, r, loc));
        en = RCC_xoffset(S, RCC_xrval(S, RCC_xuse(S, r, loc)), at->len * RCC_sizeof(S, at->base), RCC_xptr(S, at->base));
    } else { n = RCC_xrangefn(S, r, S->x->y_begin, loc); en = NULL; }
    bt = RCC_xdeduceauto(S, S->x->t_auto, n, loc);
    b = RCC_xhidden(S, bt, loc);
    RCC_xinitlocal(S, b, RCC_xconvert(S, n, bt, 0, "range"), m);
    m = S->x->fn.cl;
    if (!en) en = RCC_xrangefn(S, r, S->x->y_end, loc);
    et = RCC_xdeduceauto(S, S->x->t_auto, en, loc);
    e = RCC_xhidden(S, et, loc);
    RCC_xinitlocal(S, e, RCC_xconvert(S, en, et, 0, "range"), m);
    if (S->opt) RCC_xcondjmp(S, RCC_xoper(S, RCC_T_NE, RCC_xuse(S, b, loc), RCC_xuse(S, e, loc), loc), body, end);
    else RCC_jmp(S, test);
    RCC_start(S, body);
    RCC_xinloop(S, &l, end, cont);
    RCC_xopen(S, &k, NULL);
    RCC_xseek(S, decl);
    m = S->x->fn.cl;
    n = RCC_xderefop(S, RCC_xuse(S, b, loc), loc);
    memset(&a, 0, sizeof a);
    if (RCC_xisbinding(decl)) {
        RCC_Names nm;
        RCC_Decl *d;
        RCC_xattrs(S, &a);
        t = RCC_xptrops(S, RCC_xdeclspec(S, &a), &a);
        RCC_xbindnames(S, &nm);
        d = RCC_xhidden(S, t, loc);
        n = RCC_xcopyinit(S, &t, n, loc);
        d->ty = t;
        RCC_xinitlocal(S, d, n, m);
        RCC_xbindto(S, d, &nm, loc);
    } else {
        RCC_Dcl dc;
        RCC_Decl *d;
        RCC_xattrs(S, &a);
        t = RCC_xdeclspec(S, &a);
        RCC_xdeclarator(S, t, &dc, &a);
        t = a.cexpr ? RCC_xqual(S, dc.ty, RCC_CONST) : dc.ty;
        n = RCC_xcopyinit(S, &t, n, loc);
        d = RCC_xnewdecl(S, RCC_D_LOCAL, dc.id.y, t);
        d->loc = dc.loc;
        d->leaffn = S->fnid;
        RCC_xbindlocal(S, d);
        RCC_xinitlocal(S, d, n, m);
    }
    RCC_xseek(S, after);
    RCC_xsub(S);
    after = RCC_POS(S);
    RCC_xclose(S, &k);
    if (S->cur) RCC_jmp(S, cont);
    RCC_start(S, cont);
    RCC_xfullexpr(S, RCC_xdiscard(S, RCC_xincdec(S, RCC_xuse(S, b, loc), RCC_T_INC, 0, loc)));
    if (S->cur) RCC_jmp(S, test);
    RCC_start(S, test);
    RCC_xcondjmp(S, RCC_xoper(S, RCC_T_NE, RCC_xuse(S, b, loc), RCC_xuse(S, e, loc), loc), body, end);
    RCC_start(S, end);
    RCC_xoutloop(S, &l);
    RCC_xseek(S, after);
}

static void RCC_xfor(RCC_State *S) {
    RCC_Block b;
    RCC_Tok *p, *e;
    RCC_next(S);
    if (S->tok.k != '(') RCC_expect(S, '(');
    p = RCC_POS(S);
    e = p + p->len;
    RCC_xopen(S, &b, NULL);
    RCC_next(S);
    { /* a ':' that does not belong to "? :"? */
        int q = 0, cond = 0;
        for (p++; p < e && (p->k != ':' || cond); p++) {
            if (p->k == '(' || p->k == '[' || p->k == '{') p += p->len;
            else if (p->k == '?') cond++;
            else if (p->k == ':') cond--;
            else if (p->k == ';') { q = 2; break; }
        }
        if (q == 2) { /* for (init; decl : range), or an ordinary loop */
            for (p++; p < e && p->k != ':' && p->k != ';' && p->k != '?'; p++) if (p->k == '(' || p->k == '[' || p->k == '{') p += p->len;
            if (S->tok.k == RCC_K_using) RCC_XSINCE(S->tok.loc, 2023, "'using' in 'for'");
            RCC_xinitstmt(S);
            if (p < e && p->k == ':') {
                RCC_XSINCE(p->loc, 2020, "'for' over a range with an initializer");
                RCC_xrangefor(S, p);
                RCC_xclose(S, &b);
                return;
            }
            RCC_xloop(S, 1);
            RCC_xclose(S, &b);
            return;
        }
        if (q || p >= e) RCC_error(S, S->tok.loc, "invalid for statement");
    }
    RCC_XSINCE(p->loc, 2011, "'for' over a range");
    RCC_xrangefor(S, p);
    RCC_xclose(S, &b);
}

/* template for (init; declaration : what) statement: the statement is compiled
   once for each element of what. The declaration of each copy, with the
   variables that all of them share, are tokens made from the text that defines
   it in the standard. They are kept, so that compiling the function again finds
   the same variables. */
typedef struct { RCC_Decl *d; int n, end, xp; RCC_Tok *body; } RCC_Copies;

static void RCC_xcopydecls(RCC_State *S, RCC_Copies *x, const char *s, RCC_Tok *const *at) {
    if (x->n == x->d->nelem) {
        RCC_Decl **v, *d = RCC_newdecl(S, RCC_D_SET, NULL, NULL);
        if (x->n > 100000) RCC_error(S, x->body->loc, "too many copies of a statement");
        if (!(x->n & (x->n + 1)) || !x->n) { v = RCC_alloc(S, &S->perm, (size_t)(x->n * 2 + 2) * sizeof *v); if (x->n) memcpy(v, x->d->elems, (size_t)x->n * sizeof *v); x->d->elems = v; }
        d->start = RCC_xmaketoks(S, s, at, x->body->loc);
        d->val = ++S->x->nxp;
        x->d->elems[x->d->nelem++] = d;
    }
    RCC_xseek(S, x->d->elems[x->n]->start);
    S->x->c.xp = (int)x->d->elems[x->n++]->val;
    while (S->tok.k != RCC_T_EOF) RCC_xdeclaration(S);
}

static void RCC_xcopy(RCC_State *S, RCC_Copies *x, const char *s, RCC_Tok *const *at, int pidx) {
    RCC_LoopSave l;
    RCC_Block b;
    int cont = RCC_newblk(S), old = S->x->c.pidx;
    RCC_xinloop(S, &l, x->end, cont);
    RCC_xopen(S, &b, NULL);
    S->x->c.pidx = pidx;
    RCC_xcopydecls(S, x, s, at);
    S->x->c.pidx = old;
    RCC_xseek(S, x->body);
    RCC_xsub(S);
    RCC_xclose(S, &b);
    S->x->c.xp = x->xp;
    if (S->cur) RCC_jmp(S, cont);
    RCC_start(S, cont);
    RCC_xoutloop(S, &l);
}

/* Does begin(n) or n.begin() exist, for the class object n? */
static int RCC_xiterable(RCC_State *S, const RCC_Node *n, uint32_t loc) {
    RCC_Soft s;
    RCC_Look a, b;
    const RCC_Cls *c = RCC_xclsof(n->ty);
    int ok = 0;
    if (n->ty->kind == RCC_ARRAY) return 0;
    if (c && RCC_xcomplete(S, n->ty) && RCC_xlookin(S, c->sc, S->x->y_begin, &a) && RCC_xlookin(S, c->sc, S->x->y_end, &b)) return 1;
    if (RCC_TRY(S, s)) {
        RCC_Decl *d = RCC_xhidden(S, RCC_xref(S, n->ty, 1), loc);
        S->x->c.uneval = 1;
        RCC_xrangefn(S, d, S->x->y_begin, loc);
        RCC_xrangefn(S, d, S->x->y_end, loc);
        S->x->c.uneval = 0;
        RCC_xsoftout(S, &s, 0);
        ok = 1;
    } else RCC_xsoftout(S, &s, 1);
    return ok;
}

static void RCC_xexpansion(RCC_State *S) {
    RCC_Block b;
    RCC_Copies x;
    RCC_Decl **m;
    RCC_Tok *p, *e, *colon, *at[8], *after, *q;
    int i, n, un = S->x->c.uneval, semi = 0, old = S->x->c.pidx;
    uint32_t loc = S->tok.loc;
    RCC_XSINCE(loc, 2026, "'template for'");
    RCC_next(S);
    RCC_next(S);
    p = RCC_POS(S);
    if (p->k != '(') RCC_expect(S, '(');
    e = p + p->len;
    m = RCC_xmemo(S, p);
    if (!*m) *m = RCC_newdecl(S, RCC_D_SET, NULL, NULL);
    x.d = *m;
    x.n = 0;
    x.xp = S->x->c.xp;
    x.body = e + 1;
    x.end = RCC_newblk(S);
    after = RCC_xstmtend(e + 1);
    RCC_xopen(S, &b, NULL);
    RCC_next(S);
    for (colon = p + 1; colon < e && colon->k != ':'; colon++) {
        if (colon->k == '(' || colon->k == '[' || colon->k == '{') colon += colon->len;
        else if (colon->k == '?') while (colon < e && colon->k != ':') colon++;
        else if (colon->k == ';') semi++;
    }
    if (colon >= e || semi > 1) RCC_error(S, loc, "expected a declaration and ':' after 'template for ('");
    if (semi) RCC_xinitstmt(S);
    at[0] = RCC_POS(S);
    at[1] = colon;
    p = colon + 1;
    if (p->k == '{') { /* the elements are written there */
        for (q = p + 1; q < p + p->len; q = e + 1) {
            RCC_xseek(S, q);
            n = RCC_xexpand(S, &e);
            if (n < 0) e = RCC_xelemend(S, q);
            at[2] = q;
            at[3] = e - (n >= 0);
            for (i = 0; i < (n < 0 ? 1 : n); i++) RCC_xcopy(S, &x, "@ = @ ;", at, n < 0 ? old : i);
        }
    } else {
        RCC_Node *r;
        int lv, it, cons = 0;
        RCC_xseek(S, p);
        S->x->c.uneval = 1;
        r = RCC_xexpr(S);
        S->x->c.uneval = (uint8_t)un;
        lv = RCC_xvc(r) == 1;
        it = RCC_xiterable(S, r, loc);
        at[2] = p;
        at[3] = e;
        if (it) { /* what begin() and end() give */
            const char *s, *b, *f;
            RCC_Look l;
            RCC_Soft s2;
            int un = x.n;
            for (q = at[0]; q < at[1]; q++) cons |= q->k == RCC_K_constexpr;
            if (x.d->val != 2 && RCC_TRY(S, s2)) { RCC_xcopydecls(S, &x, "constexpr decltype ( auto ) range# = ( @ ) ;", at + 2); RCC_xsoftout(S, &s2, 0); x.d->val = 1; }
            else { /* not a constant: that can still be the case for where it ends */
                if (x.d->val != 2) RCC_xsoftout(S, &s2, 1);
                if (cons) RCC_error(S, loc, "what 'template for' takes apart is not constant");
                x.n = un;
                if (x.d->val != 2) x.d->nelem = un;
                x.d->val = 2;
                S->x->stay = 1;
                RCC_xcopydecls(S, &x, "decltype ( auto ) range# = ( @ ) ;", at + 2);
            }
            RCC_xlookin(S, RCC_xisclass(r->ty) ? RCC_xclsof(r->ty)->sc : S->x->glob, S->x->y_begin, &l);
            it = l.fn && RCC_xisclass(r->ty);
            b = it ? "range# . begin ( )" : "begin ( range# )";
            f = it ? "range# . end ( )" : "end ( range# )";
            if (x.d->val == 1) { RCC_xcopydecls(S, &x, RCC_fmt(S, "constexpr auto begin# = %s ; constexpr auto end# = %s ;", b, f), NULL); b = "begin#"; f = "end#"; }
            for (i = 0; ; i++) {
                RCC_Targ g;
                s = i ? RCC_fmt(S, "%s + decltype ( %s - %s ) { %d }", b, b, b, i) : b;
                RCC_xseek(S, RCC_xmaketoks(S, RCC_fmt(S, "%s != %s ;", s, f), NULL, loc));
                RCC_xpushfn(S);
                RCC_xevalfn(S);
                r = RCC_xbool(S, RCC_xexpr(S));
                if (!RCC_xconstant(S, r, S->x->t_bool, &g)) RCC_error(S, loc, "the end of the range is not constant%s%s", S->x->why ? ": " : "", S->x->why ? S->x->why : "");
                RCC_xdropfn(S);
                RCC_xpopfn(S);
                if (!g.v) break;
                RCC_xcopy(S, &x, RCC_fmt(S, "%sauto iter# = %s ; @ = * iter# ;", x.d->val == 1 ? "constexpr " : "", s), at, old);
            }
        } else { /* the parts of an array, tuple or class */
            RCC_Look l;
            for (q = at[0]; q < at[1]; q++) cons |= q->k == RCC_K_constexpr;
            S->x->stay = 1;
            RCC_xcopydecls(S, &x, cons ? "constexpr auto && [ ... part# ] = @ ;" : "auto && [ ... part# ] = @ ;", at + 2);
            RCC_xlookup(S, RCC_intern(S, "part#"), &l);
            n = l.d->nelem;
            for (i = 0; i < n; i++) RCC_xcopy(S, &x, RCC_fmt(S, lv ? "@ = part# ... [ %d ] ;" : "@ = static_cast < decltype ( part# ... [ %d ] ) && > ( part# ... [ %d ] ) ;", i, i), at, old);
        }
    }
    S->x->c.xp = x.xp;
    RCC_xclose(S, &b);
    if (S->cur) RCC_jmp(S, x.end);
    RCC_start(S, x.end);
    RCC_xseek(S, after);
}

static void RCC_xswitch(RCC_State *S) {
    RCC_Block b;
    RCC_LoopSave l;
    RCC_Switch sw;
    RCC_Node *n;
    int ty, sv, disp, end, body, t;
    RCC_next(S);
    RCC_xopen(S, &b, NULL);
    if (S->tok.k != '(') RCC_expect(S, '(');
    t = RCC_xhassemi(RCC_POS(S));
    RCC_next(S);
    if (t) { RCC_XSINCE(S->tok.loc, 2017, "'switch' with an initializer"); RCC_xinitstmt(S); }
    n = RCC_xisdecl(S) ? RCC_xconddecl(S, 1) : RCC_xexpr(S);
    if (RCC_xisclass(n->ty)) n = RCC_xtoscalar(S, n, 0);
    n = RCC_xrval(S, n);
    if (!RCC_xisint(n->ty) && !n->ty->isenum) RCC_error(S, n->loc, "switch value is not an integer");
    sw.ty = RCC_xpromoted(S, n->ty);
    if (!sw.ty) sw.ty = n->ty->uq;
    n = RCC_xscalar(S, n, sw.ty);
    RCC_expect(S, ')');
    ty = RCC_irty(S, sw.ty);
    sv = RCC_slotaddr(S, RCC_newslot(S, 8, 8));
    { int v = RCC_xfullexpr(S, n); RCC_store(S, ty, sv, 0, v, 0); }
    sw.up = S->sw;
    sw.case0 = S->ncases;
    sw.deflt = 0;
    S->sw = &sw;
    disp = RCC_newblk(S);
    end = RCC_newblk(S);
    body = RCC_newblk(S);
    RCC_jmp(S, disp);
    RCC_xinloop(S, &l, end, 0);
    RCC_start(S, body);
    RCC_xsub(S);
    if (S->cur) RCC_jmp(S, end);
    RCC_start(S, disp);
    RCC_endswitch(S, &sw, sv, ty, end);
    S->sw = sw.up;
    RCC_xoutloop(S, &l);
    RCC_start(S, end);
    RCC_xclose(S, &b);
}

static void RCC_xcase(RCC_State *S) {
    int k = S->tok.k, b = RCC_newblk(S);
    uint32_t loc = S->tok.loc;
    if (!S->sw) RCC_error(S, loc, "case label outside a switch");
    RCC_next(S);
    if (k == RCC_K_case) {
        RCC_Case c;
        c.lo = RCC_xconstexpr(S);
        c.hi = RCC_accept(S, RCC_T_ELLIPSIS) ? RCC_xconstexpr(S) : c.lo;
        if (RCC_irty(S, S->sw->ty) == RCC_I32) { c.lo = RCC_wrap(S, S->sw->ty, c.lo); c.hi = RCC_wrap(S, S->sw->ty, c.hi); }
        c.blk = b;
        if (S->ncases > S->sw->case0 && S->cur && !S->f->blk[S->cur].first && S->cases[S->ncases - 1].blk == S->cur) b = c.blk = S->cur;
        RCC_GROW(S, S->cases, S->ncases, S->ccases);
        S->cases[S->ncases++] = c;
    } else {
        if (S->sw->deflt) RCC_error(S, loc, "two default labels in one switch");
        S->sw->deflt = b;
    }
    RCC_expect(S, ':');
    if (b != S->cur) { if (S->cur) RCC_jmp(S, b); RCC_start(S, b); }
    if (S->tok.k != '}') RCC_xstmt(S);
    else RCC_since(S, S->tok.loc, 9999, 2023, 1, "a label at the end of a block");
}

/* ---- jumps ---- */

static RCC_Tok *RCC_xstmtend(RCC_Tok *p);

static void RCC_xgoto(RCC_State *S) {
    RCC_Bctx *b;
    RCC_Tok *p;
    RCC_Sym *y;
    RCC_Clean *to = S->x->fn.cl;
    int k;
    RCC_next(S);
    if (RCC_accept(S, '*')) {
        RCC_Node *n = RCC_xrval(S, RCC_xexpr(S));
        RCC_op(S, RCC_IGOTO, 0, RCC_gen(S, n), 0, 0);
        S->cur = 0;
        RCC_expect(S, ';');
        return;
    }
    if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected a label");
    y = S->tok.u.id;
    k = RCC_getlabel(S, y);
    if (S->labels[k].defined) {
        int i;
        for (i = 0; i < S->x->fn.nlcl; i++) if (S->x->fn.lcl[i].y == y) to = S->x->fn.lcl[i].cl;
    } else for (b = S->x->fn.bctx; b; b = b->up) { /* the innermost block around the label */
        int in = 0;
        RCC_Tok *o = b->open ? b->open : b->stmt, *e;
        if (b->open) e = o + o->len;
        else if (o->k == '(') { e = RCC_xstmtend(o + o->len + 1); if (e->k == RCC_K_else) e = RCC_xstmtend(e + 1); }
        else e = RCC_xstmtend(o);
        for (p = o + 1; p < e && !in; p++) in = p->k == RCC_T_ID && p->u.id == y && p[1].k == ':' && p[-1].k != '?';
        if (in) break;
        to = b->cl;
    }
    RCC_xunwindto(S, to);
    if (S->cur) RCC_jmp(S, S->labels[k].blk);
    RCC_next(S);
    RCC_expect(S, ';');
}

static void RCC_xlabel(RCC_State *S) {
    RCC_Fn *f = &S->x->fn;
    int k = RCC_getlabel(S, S->tok.u.id);
    RCC_Label *l = &S->labels[k];
    if (l->defined) RCC_error(S, S->tok.loc, "duplicate label '%s'", l->sym->name);
    l->defined = 1;
    k = l->blk;
    if (f->nlcl == f->clcl) { f->clcl = f->clcl * 2 + 8; f->lcl = RCC_xrealloc(S, f->lcl, (size_t)f->clcl * sizeof *f->lcl); }
    f->lcl[f->nlcl].y = S->tok.u.id;
    f->lcl[f->nlcl++].cl = f->cl;
    RCC_next(S);
    RCC_next(S);
    if (S->cur) RCC_jmp(S, k);
    RCC_start(S, k);
    RCC_xattrs(S, NULL);
    if (S->tok.k != '}') RCC_xstmt(S);
    else RCC_since(S, S->tok.loc, 9999, 2023, 1, "a label at the end of a block");
}

/* return, with the value n or without one */
/* A variable that is about to go away, or that refers to something that is, as
   something to move from; NULL if n is not one. */
static RCC_Node *RCC_xleaving(RCC_State *S, RCC_Node *n) {
    const RCC_Node *v = n->op == RCC_N_DEREF && n->sub2 == 1 && S->std >= 2020 ? n->a : n;
    if (v->op != RCC_N_VAR || v->u.d->kind != RCC_D_LOCAL || v->sub2 || n->ty->quals & RCC_VOLATILE) return NULL;
    if (v != n ? v->u.d->ty->ref != 2 || n->ty->kind == RCC_FUNC : S->std < 2023 && !RCC_xisclass(n->ty)) return NULL;
    return RCC_xderef(S, RCC_xaddr(S, n, NULL), n->ty, 2);
}

/* Does the reference n refer to a temporary object, or a part of one? */
static int RCC_xistemp(const RCC_Node *n) {
    for (; n; n = n->a) {
        if (n->op == RCC_N_XTEMP) return 1;
        if (n->op == RCC_N_COMMA || n->op == RCC_N_XLET) return RCC_xistemp(n->b);
        if (n->op == RCC_N_COND) return RCC_xistemp(n->b) || RCC_xistemp(n->c);
        if (n->op == RCC_N_DEREF) { do n = n->a; while (n && (n->op == RCC_N_CAST || n->op == RCC_ADD)); if (!n || n->op != RCC_N_ADDR) return 0; }
        else if (n->op != RCC_N_ADDR && n->op != RCC_N_MEMBER) return 0;
    }
    return 0;
}

static void RCC_xreturn(RCC_State *S, RCC_Node *n, uint32_t loc) {
    RCC_Fn *f = &S->x->fn;
    RCC_Node *mv = n ? RCC_xleaving(S, n) : NULL, *dn = mv && S->std >= 2023 && (n->paren || (f->probe ? S->curfn->ty->base : S->curfn->autoty ? S->curfn->autoty : n->ty)->xk != RCC_XK_DECLAUTO) ? mv : n;
    RCC_Type *t = S->curfn->ty->base;
    RCC_Clean *m = f->cl;
    RCC_Pass p;
    if (f->probe) { /* only the type is wanted */
        S->x->autot = !n || n->ty->kind == RCC_VOID ? RCC_VOID_T(S) : RCC_xdeduceauto(S, t, dn, loc);
        longjmp(f->probe->jb, 1);
    }
    if (n && S->curfn->autoty && n->ty->kind != RCC_VOID && RCC_xdeduceauto(S, S->curfn->autoty, dn, loc) != t)
        RCC_error(S, loc, "this return has another type than the first one, '%s'", RCC_xtystr(S, t));
    if (!n) {
        if (t->kind != RCC_VOID) RCC_error(S, loc, "return without a value");
        RCC_xunwindto(S, NULL);
        if (S->cur) RCC_xretvoid(S);
        return;
    }
    if (t->kind == RCC_VOID) {
        if (n->ty->kind != RCC_VOID) RCC_error(S, loc, "return with a value in a void function");
        RCC_xfullexpr(S, n);
        RCC_xunwindto(S, NULL);
        if (S->cur) RCC_xretvoid(S);
        return;
    }
    if (n->op == RCC_N_VAR && n->u.d == f->nrvo && !n->sub2) { /* it is already in place */
        if (f->nrvocl) f->nrvocl->ehonly = 1;
        RCC_xunwindto(S, NULL);
        if (f->nrvocl) f->nrvocl->ehonly = 0;
        if (S->cur) RCC_xretmem(S);
        return;
    }
    if (mv && S->std >= 2023) n = RCC_xconvert(S, mv, t->ref ? t : t->uq, 0, "return");
    else if (mv) { /* moved, if possible */
        RCC_Soft s;
        if (RCC_TRY(S, s)) {
            mv = RCC_xconvert(S, mv, t->ref ? t : t->uq, 0, "return");
            RCC_xsoftout(S, &s, 0);
            n = mv;
        } else { RCC_xsoftout(S, &s, 1); n = RCC_xconvert(S, n, t->ref ? t : t->uq, 0, "return"); }
    } else if (n->op == RCC_N_XBRACE) n = RCC_xbraceinit(S, t, n, RCC_I_LIST, loc);
    else n = RCC_xconvert(S, n, t->ref ? t : t->uq, 0, "return");
    if (t->ref && S->std >= 2026 && RCC_xistemp(n)) RCC_error(S, loc, "a reference to a temporary object is returned");
    RCC_passret(S, t, &p);
    if (p.ref) {
        RCC_Clean *c;
        RCC_xgeninto(S, n, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0), 0));
        if (!S->cur) { f->cl = m; return; }
        for (c = f->cl; c && c->kind != RCC_CL_TRY; c = c->up) {}
        if (f->ehon && RCC_xhasdtor(S, t)) RCC_xbehind(S, c, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0), 0), t);
        RCC_xunwindto(S, NULL);
        if (S->cur) RCC_xretmem(S);
    } else if (RCC_isrec(t)) {
        int s = RCC_newslot(S, RCC_ALIGN(RCC_sizeof(S, t), (int64_t)8), 8);
        RCC_xgeninto(S, n, RCC_adr(RCC_slotaddr(S, s), 0));
        RCC_xunwindto(S, NULL);
        RCC_xposts(S, t, s, 0);
        if (S->cur) RCC_retval(S, RCC_slotnode(S, t->uq, s));
    } else {
        int v = RCC_gen(S, t->ref ? RCC_xaddr(S, n, t) : n), ty = v ? RCC_I(v)->ty : 0, a = 0, s = 0;
        const RCC_Decl *d = S->curfn;
        if (S->cur && ((f->cl && !RCC_isleaf(RCC_I(v)->op)) || (d->prim ? d->prim : d)->contok)) {
            a = RCC_slotaddr(S, s = RCC_newslot(S, 16, 16));
            RCC_store(S, ty, a, 0, v, 0);
        }
        RCC_xunwindto(S, NULL);
        RCC_xposts(S, t, s, 0);
        if (S->cur) RCC_retval(S, RCC_xval(S, a ? RCC_load(S, ty, a, 0, 0) : v, t));
    }
    f->cl = m;
}

/* Returns the pointer d. */
static void RCC_xretptr(RCC_State *S, int d) {
    RCC_Ins r;
    memset(&r, 0, sizeof r);
    r.op = RCC_RET;
    r.b = S->f->narg;
    r.c = 1;
    RCC_newarg(S, d, 0, RCC_I64, 0);
    RCC_use(S, d);
    RCC_raw(S, &r);
    S->cur = 0;
}

/* Returns the object that is already at *retslot. */
static void RCC_xretmem(RCC_State *S) { RCC_xposts(S, S->curfn->ty->base, S->retslot, 1); if (S->cur) RCC_xretptr(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0)); }

/* Returns nothing; but Apple's constructors and destructors return their object. */
static void RCC_xretvoid(RCC_State *S) {
    const RCC_Decl *d = S->curfn;
    RCC_xposts(S, NULL, 0, 0);
    if (!S->cur) return;
    if (S->os == RCC_MACOS && (d->sp == RCC_SP_CTOR || d->sp == RCC_SP_DTOR) && d->variant != 3 && S->x->fn.thisd) RCC_xretptr(S, RCC_load(S, RCC_I64, RCC_slotaddr(S, S->x->fn.thisd->slot), 0, 0));
    else RCC_retval(S, NULL);
}

/* ---- exceptions ---- */

/* The part of a try block after the block itself: the handlers. rethrow: a
   constructor or destructor, which cannot end normally from here. */
static void RCC_xhandlers(RCC_State *S, RCC_Try *tr, int end, int rethrow) {
    RCC_Fn *f = &S->x->fn;
    int cap = 0;
    while (S->tok.k == RCC_K_catch) {
        RCC_Block b;
        RCC_Type *t = NULL;
        RCC_Dcl dc;
        RCC_Decl a, *d;
        RCC_Node *p, *n;
        RCC_Clean *k;
        uint32_t loc = S->tok.loc;
        int v, early;
        RCC_next(S);
        RCC_xopen(S, &b, NULL);
        RCC_expect(S, '(');
        memset(&a, 0, sizeof a);
        memset(&dc, 0, sizeof dc);
        if (!RCC_accept(S, RCC_T_ELLIPSIS)) {
            t = RCC_xdeclspec(S, &a);
            RCC_xdeclarator(S, t, &dc, &a);
            t = dc.ty->ref ? dc.ty : RCC_xdecayty(S, dc.ty);
            RCC_xcompletety(S, RCC_xnoref(t));
        }
        RCC_expect(S, ')');
        if (tr->n == cap) {
            RCC_Type **ty = RCC_alloc(S, &S->tmp, (size_t)(cap * 2 + 4) * sizeof *ty);
            int *bl = RCC_alloc(S, &S->tmp, (size_t)(cap * 2 + 4) * sizeof *bl);
            if (cap) { memcpy(ty, tr->ty, (size_t)cap * sizeof *ty); memcpy(bl, tr->blk, (size_t)cap * sizeof *bl); }
            tr->ty = ty;
            tr->blk = bl;
            cap = cap * 2 + 4;
        }
        tr->ty[tr->n] = t ? RCC_xuq(S, RCC_xqualto(S, RCC_xnoref(t), 0)) : NULL;
        tr->blk[tr->n] = RCC_newblk(S);
        RCC_start(S, tr->blk[tr->n++]);
        if (!f->excslot) { f->excslot = RCC_newslot(S, 8, 8); f->selslot = RCC_newslot(S, 4, 4); }
        early = t && RCC_xisclass(t) && !t->ref && RCC_xclsof(t)->ntcopy; /* copied before the exception counts as caught */
        v = RCC_xcallv(S, RCC_xruntime(S, early ? "__cxa_get_exception_ptr" : "__cxa_begin_catch", "pp"), RCC_slotnode(S, S->t_voidp, f->excslot));
        k = RCC_xpush(S, RCC_CL_CATCH);
        k->slot = f->excslot;
        if (early) RCC_xpush(S, RCC_CL_TERM);
        if (t) {
            RCC_Type *u = RCC_xnoref(t);
            int s = RCC_newslot(S, 8, 8);
            RCC_Clean *m = f->cl;
            RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, v, 0);
            p = RCC_slotnode(S, RCC_xptr(S, u), s);
            if (RCC_xisptr(u) && !t->ref) n = RCC_slotnode(S, u->uq, s); /* the pointer itself */
            else if (RCC_xisptr(u)) n = RCC_slotnode(S, u, s);
            else n = RCC_xderef(S, p, u, 1);
            d = RCC_xnewdecl(S, RCC_D_LOCAL, dc.id.y, t);
            d->loc = loc;
            d->leaffn = S->fnid;
            if (dc.id.y) RCC_xbindlocal(S, d);
            if (n->op == RCC_N_SLOT) n->sub2 = 1;
            if (dc.id.y || RCC_xisclass(t)) RCC_xinitlocal(S, d, RCC_xconvert(S, n, t, 0, "exception"), m);
            if (early) {
                if (f->cl != m) { m = f->cl; f->cl = k; m->up = k; m->unw = m->lp = 0; f->cl = m; }
                else f->cl = k;
                RCC_xcallv(S, RCC_xruntime(S, "__cxa_begin_catch", "pp"), RCC_slotnode(S, S->t_voidp, f->excslot));
            }
        }
        if (S->tok.k != '{') RCC_expect(S, '{');
        RCC_xstmt(S);
        if (rethrow && S->cur) RCC_xcallv(S, RCC_xruntime(S, "__cxa_rethrow", "n"), NULL);
        RCC_xclose(S, &b);
        if (S->cur) RCC_jmp(S, end);
    }
}

static RCC_Clean *RCC_xtryin(RCC_State *S) {
    RCC_Clean *c = RCC_xpush(S, RCC_CL_TRY);
    c->n = S->level;
    c->tr = RCC_alloc(S, &S->tmp, sizeof *c->tr);
    return c;
}

static void RCC_xtry(RCC_State *S) {
    RCC_Clean *c;
    int end = RCC_newblk(S);
    RCC_next(S);
    c = RCC_xtryin(S);
    if (S->tok.k != '{') RCC_expect(S, '{');
    RCC_xstmt(S);
    S->x->fn.cl = c->up;
    if (S->cur) RCC_jmp(S, end);
    RCC_xhandlers(S, c->tr, end, 0);
    RCC_start(S, end);
}

/* ---- statements ---- */

static void RCC_xasm(RCC_State *S) {
    RCC_Type *e;
    int64_t n;
    RCC_asmstart(S);
    while (S->tok.k == ':' || S->tok.k == RCC_T_SCOPE) { /* operands of an empty template are only evaluated */
        RCC_next(S);
        while (S->tok.k == RCC_T_STR) {
            RCC_strlit(S, &e, &n);
            if (S->tok.k == '(') { RCC_Node *x; RCC_next(S); x = RCC_xexpr(S); if (RCC_xvc(x)) RCC_genaddr(S, x); else RCC_gen(S, x); RCC_expect(S, ')'); }
            if (!RCC_accept(S, ',')) break;
        }
    }
    RCC_expect(S, ')');
    RCC_expect(S, ';');
    RCC_op(S, RCC_FENCE, 0, 0, 0, 1);
}

static void RCC_xstmt(RCC_State *S) {
    uint32_t loc = S->tok.loc;
    RCC_Block b;
    RCC_Node *n;
    int k = S->tok.k;
    switch (k) {
    case ';': RCC_next(S); return;
    case '{':
        RCC_xopen(S, &b, RCC_POS(S));
        RCC_xblock(S);
        RCC_xclose(S, &b);
        return;
    case RCC_K_if: RCC_xif(S); return;
    case RCC_K_while:
        RCC_next(S);
        RCC_expect(S, '(');
        RCC_xloop(S, 0);
        return;
    case RCC_K_do: {
        int body = RCC_newblk(S), cont = RCC_newblk(S), end = RCC_newblk(S);
        RCC_LoopSave l;
        RCC_next(S);
        RCC_jmp(S, body);
        RCC_start(S, body);
        RCC_xinloop(S, &l, end, cont);
        RCC_xsub(S);
        if (S->cur) RCC_jmp(S, cont);
        RCC_start(S, cont);
        if (S->tok.k != RCC_K_while) RCC_error(S, S->tok.loc, "expected 'while' after do body");
        RCC_next(S);
        RCC_expect(S, '(');
        RCC_xcondjmp(S, RCC_xexpr(S), body, end);
        RCC_expect(S, ')');
        RCC_expect(S, ';');
        RCC_start(S, end);
        RCC_xoutloop(S, &l);
        return;
    }
    case RCC_K_for: RCC_xfor(S); return;
    case RCC_K_template: if (RCC_LA(S, 1) == RCC_K_for) { RCC_xexpansion(S); return; } break;
    case RCC_K_switch: RCC_xswitch(S); return;
    case RCC_K_case: case RCC_K_default: RCC_xcase(S); return;
    case RCC_K_break: case RCC_K_continue:
        if (!(k == RCC_K_break ? S->brk : S->cont)) RCC_error(S, loc, "break or continue outside a loop");
        RCC_next(S);
        RCC_xunwindto(S, k == RCC_K_break ? S->x->fn.brkcl : S->x->fn.contcl);
        if (S->cur) RCC_jmp(S, k == RCC_K_break ? S->brk : S->cont);
        RCC_expect(S, ';');
        return;
    case RCC_K_goto: RCC_xgoto(S); return;
    case RCC_K_co_return:
        RCC_next(S);
        n = S->tok.k == ';' ? NULL : S->tok.k == '{' ? RCC_xbraces(S) : RCC_xexpr(S);
        RCC_xcoreturn(S, n, loc);
        RCC_expect(S, ';');
        return;
    case RCC_K_return:
        if (S->x->fn.co) RCC_error(S, loc, "'return' in a coroutine; use 'co_return'");
        RCC_next(S);
        n = S->tok.k == ';' ? NULL : S->tok.k == '{' ? RCC_xbraces(S) : RCC_xexpr(S);
        RCC_xreturn(S, n, loc);
        RCC_expect(S, ';');
        return;
    case RCC_K_try: RCC_xtry(S); return;
    case RCC_K_asm: RCC_xasm(S); return;
    case RCC_K___label__: while (S->tok.k != ';') RCC_next(S); RCC_next(S); return;
    case '[': case RCC_K___attribute__:
        if (k == '[' && RCC_LA(S, 1) != '[') break;
        if (RCC_xisdecl(S)) break;
        RCC_xattrs(S, NULL);
        if (S->tok.k != '}') RCC_xstmt(S);
        return;
    case RCC_T_ID:
        if (RCC_LA(S, 1) == ':') { RCC_xlabel(S); return; }
        if (S->std >= 2026 && !strcmp(S->tok.u.id->name, "contract_assert")) { RCC_xassert(S); return; }
        break;
    }
    if (RCC_xisdecl(S)) { RCC_xdeclaration(S); return; }
    n = RCC_xdiscard(S, RCC_xexpr(S));
    RCC_expect(S, ';');
    RCC_xfullexpr(S, n);
}

static void RCC_xblock(RCC_State *S) { /* { ... }, without opening a scope */
    RCC_expect(S, '{');
    while (S->tok.k != '}') {
        if (S->tok.k == RCC_T_EOF) RCC_error(S, S->tok.loc, "expected '}' at end of input");
        RCC_xstmt(S);
    }
    RCC_next(S);
}

/* ({ ... }): the value of the last expression */
static RCC_Node *RCC_xstmtexpr(RCC_State *S) {
    RCC_Node *r, *v = NULL;
    RCC_Block b;
    RCC_Tok *e;
    int slot = 0;
    RCC_next(S);
    if (!S->f) RCC_error(S, S->tok.loc, "statement expression outside a function");
    {
      RCC_Region g = RCC_region(S);
      e = RCC_POS(S) + S->tok.len;
      RCC_xopen(S, &b, RCC_POS(S));
      RCC_next(S);
      while (S->tok.k != '}') {
          RCC_Tok *st = RCC_POS(S);
          if (RCC_xstmtend(st) == e && st->k != '{' && !(st->k >= RCC_K_if && st->k <= RCC_K_return) && !RCC_xisdecl(S)) {
              v = RCC_xexpr(S);
              RCC_expect(S, ';');
              if (v->op == RCC_N_XOVL) v = RCC_xrval(S, v);
              if (v->ty->kind != RCC_VOID) {
                  if (!RCC_xisclass(v->ty) || RCC_xvc(v)) v = RCC_xprval(S, RCC_xrval(S, v), RCC_xdecayty(S, v->ty));
                  slot = RCC_newslot(S, RCC_sizeof(S, v->ty), RCC_alignof(S, v->ty));
                  RCC_xgeninto(S, v, RCC_adr(RCC_slotaddr(S, slot), 0));
              } else RCC_xfullexpr(S, v);
          } else { RCC_xstmt(S); v = NULL; }
      }
      RCC_next(S);
      RCC_xclose(S, &b);
      r = v && slot ? RCC_endregion(S, g, RCC_slotnode(S, v->ty, slot), v->ty) : RCC_endregion(S, g, NULL, RCC_VOID_T(S));
    }
    RCC_expect(S, ')');
    return r;
}

/* ---- this, and captured names ---- */

static RCC_Node *RCC_xownthis(RCC_State *S) { /* the function's own first parameter */
    RCC_Decl *d = S->x->fn.thisd;
    RCC_Node *n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
    n->u.d = d;
    return n;
}

static RCC_Node *RCC_xcapnode(RCC_State *S, RCC_Cap *c, uint32_t loc) {
    RCC_Type *ct = S->x->fn.thisd->ty, *t = c->f->ty;
    RCC_Node *o = RCC_xownthis(S), *r;
    if (RCC_xisptr(ct)) o = RCC_xderef(S, o, ct = ct->base, 1);
    else { /* [x](this auto &self) */
        o = RCC_xuse(S, S->x->fn.thisd, loc);
        ct = o->ty;
        if (ct->uq != S->x->c.lam->cls->ty->uq) { o = RCC_xbaselv(S, o, S->x->c.lam->cls->ty, loc); ct = RCC_xqual(S, S->x->c.lam->cls->ty, RCC_xcv(ct)); }
    }
    r = RCC_node(S, RCC_N_MEMBER, t->ref ? RCC_xptr(S, t->base) : RCC_xqual(S, t, RCC_xcv(ct)), o, RCC_num(S, S->t_size, c->f->off));
    r->u.fld = c->f;
    r->sub2 = 1;
    r->loc = loc;
    if (t->ref) r = RCC_xderef(S, r, t->base, 1);
    return r;
}

static RCC_Node *RCC_xthis(RCC_State *S, uint32_t loc) {
    RCC_Node *n;
    int i;
    if (S->x->c.thisn) { n = RCC_alloc(S, &S->tmp, sizeof *n); *n = *S->x->c.thisn; n->next = NULL; return n; }
    if (S->x->c.lam) {
        RCC_Lam *l = S->x->c.lam;
        if (S->x->fn.thisd) for (i = 0; i < l->ncap; i++) if (l->cap[i].isthis) {
            n = RCC_xcapnode(S, &l->cap[i], loc);
            return l->cap[i].isthis == 2 ? RCC_xaddr(S, n, NULL) : RCC_xrval(S, n); /* *this was copied */
        }
    } else if (S->x->fn.thisd) return RCC_xrval(S, RCC_xownthis(S));
    if (!S->x->c.uneval && S->x->c.lam) RCC_error(S, loc, "'this' is not captured");
    return RCC_num(S, RCC_xptr(S, S->x->c.thisty), 0);
}

/* The lambda's own copy of d, or its reference to it. */
static RCC_Node *RCC_xfindcap(RCC_State *S, const RCC_Decl *d) {
    RCC_Lam *l = S->x->c.lam;
    int i;
    if (l && S->x->fn.thisd) for (i = 0; i < l->ncap; i++) if (l->cap[i].from == d || (l->cap[i].old == d && d)) return RCC_xcapnode(S, &l->cap[i], S->tok.loc);
    return NULL;
}

/* Is the local variable d one of an enclosing function? Then *n is how the
   current one gets at it. */
static int RCC_xiscapture(RCC_State *S, RCC_Decl *d, RCC_Node **n) {
    if (d->leaffn == S->fnid) return 0;
    if (S->x->c.uneval) return 0;
    if ((*n = RCC_xfindcap(S, d)) != NULL) return 1;
    if (d->cbuf && !(S->x->fn.inceval && !d->ty->ref && (S->x->amp == RCC_POS(S) - 1 || ((S->tok.k == ')' || S->tok.k == ',') && (RCC_POS(S)[-2].k == '(' || RCC_POS(S)[-2].k == ','))))) { /* an argument may be bound to a reference */ *n = RCC_xconstnode(S, d); if (*n) { (*n)->loc = S->tok.loc; return 1; } }
    if (S->x->fn.inceval) { /* it has an address, but no known value */
        int s = d->outslot;
        RCC_Node *p;
        RCC_Type *o = d->ty->ref && !d->cbuf ? d->ty->base : NULL; /* P2280: a reference is to some object */
        if (o && (o->kind == RCC_FUNC || (o->kind == RCC_ARRAY && o->len < 0) || !RCC_xcompletety(S, o))) o = NULL;
        if (o) {
            if (d->outfn != S->fnid) {
                d->outfn = S->fnid;
                d->outslot = s = RCC_newslot(S, RCC_sizeof(S, o) + 1, RCC_alignof(S, o));
                S->f->slot[s].esc = 78;
            }
            *n = RCC_slotnode(S, o, s);
            (*n)->sub2 = 1;
            return 1;
        }
        if (d->outfn != S->fnid) {
            d->outfn = S->fnid;
            d->outslot = s = RCC_newslot(S, d->ty->ref ? 8 : RCC_sizeof(S, d->ty) + 1, d->ty->ref ? 8 : RCC_alignof(S, d->ty));
            p = d->cbuf && !d->ty->ref ? RCC_xconstnode(S, d) : NULL;
            if (p && S->cur) RCC_genstore(S, RCC_adr(RCC_slotaddr(S, s), 0), d->ty->uq, RCC_gen(S, p)); else S->f->slot[s].esc = 77;
        }
        p = RCC_slotnode(S, d->ty->ref ? RCC_xptr(S, d->ty->base) : d->ty, s);
        p->sub2 = 1;
        *n = d->ty->ref ? RCC_xderef(S, p, d->ty->base, 1) : p;
        return 1;
    }
    RCC_error(S, S->tok.loc, "'%s' belongs to an enclosing function and is not captured", d->name ? d->name->name : "variable");
    return 0;
}

/* decltype((x)) in a lambda that has a copy of x: like the member that holds the copy. */
static RCC_Node *RCC_xascaptured(RCC_State *S, RCC_Node *n) {
    const RCC_Lam *l = S->x->c.lam;
    const RCC_Node *v = n->op == RCC_N_DEREF ? n->a : n;
    RCC_Type *t;
    int i, whole = v->op == RCC_N_MEMBER && !v->u.fld->ty->ref && !v->u.fld->mut;
    const RCC_Fn *f = S->x->fn.thisd ? &S->x->fn : S->x->fnstk;
    while (f && !f->thisd) f = f->prev;
    if (!l || !f) return n;
    if (whole) { /* a member of a captured *this */
        while (v->op == RCC_N_MEMBER && v->a) v = v->a;
        for (i = 0; i < l->ncap && !(l->cap[i].isthis && RCC_xisclass(l->cap[i].f->ty)); i++) {}
        if (i == l->ncap || v->op != RCC_N_DEREF || v->a->op != RCC_N_VAR || v->a->u.d->name != S->x->y_this) return n;
    } else if (v->op != RCC_N_VAR || v->u.d->kind != RCC_D_LOCAL || (n != v && !v->u.d->ty->ref) || v->u.d->lc == S->x->c.lc) return n;
    if (!whole) {
        for (i = 0; i < l->ncap && l->cap[i].from != v->u.d; i++) {}
        if (i < l->ncap ? l->cap[i].byref : l->dflt != '=') return n;
    }
    t = RCC_xnoref(f->thisd->ty);
    if (RCC_xisptr(t)) t = t->base;
    if (!(RCC_xcv(t) & RCC_CONST)) return n;
    return RCC_xderef(S, RCC_num(S, RCC_xptr(S, n->ty), 0), RCC_xqual(S, n->ty, RCC_CONST), 1);
}

/* ---- lambda expressions ---- */

/* The parameters of a generic lambda, whose types "auto" are given by la. */
/* The new variables of the captures can be named from the parameters on. */
static void RCC_xbindcaps(RCC_State *S) {
    const RCC_Scp *s = S->x->c.sc;
    const RCC_Lam *l;
    int i;
    while (s && s->kind != RCC_S_CLASS) s = s->up;
    if (!s || (l = s->cls->lam) == NULL) return;
    for (i = 0; i < l->ncap + l->npacks; i++) { /* they may hide what they were made from */
        RCC_Decl *d = i < l->ncap ? l->cap[i].own == 1 ? l->cap[i].from : NULL : l->packs[i - l->ncap];
        if (!d || !d->name) continue;
        d->lc = S->x->c.lc;
        RCC_bind(S, d->name, d, 0);
    }
    S->x->serial++;
}

static void RCC_xlambdafn(RCC_State *S, RCC_Dcl *dc, RCC_Decl *a, RCC_Decl *t, const RCC_Targ *args, int n, int dep) {
    RCC_La la = S->x->la;
    int base = S->nscope;
    S->level++;
    RCC_xbindcaps(S);
    memset(dc, 0, sizeof *dc);
    memset(&S->x->la, 0, sizeof la);
    S->x->la.a = args;
    S->x->la.n = n;
    S->x->la.dep = (uint8_t)dep;
    S->x->la.armed = 1;
    dc->id.y = S->x->y_call;
    dc->id.sp = 0;
    dc->member = 1;
    dc->loc = t ? t->loc : S->tok.loc;
    S->x->lamparm = 1;
    if (S->tok.k == '(') dc->ty = RCC_xsuffix(S, S->x->t_auto, dc, a, 1);
    else dc->ty = RCC_xfunc(S, RCC_accept(S, RCC_T_ARROW) ? RCC_xtypeid(S) : S->x->t_auto, NULL, 0, 0, 0);
    S->x->lamparm = 0;
    S->x->la = la;
    RCC_unbind(S, base);
    S->level--;
    dc->ty = RCC_xfunc(S, dc->ty->base, dc->ty->params, dc->ty->variadic, a->mut || a->is_static ? 0 : RCC_CONST, dc->ty->scoped);
}

static void RCC_xaddcap(RCC_State *S, RCC_Lam *l, RCC_Sym *y, RCC_Decl *from, int byref, int isthis, RCC_Type *t, RCC_Node *init, uint32_t loc) {
    RCC_Cap *c;
    RCC_GROW(S, l->cap, l->ncap, l->ccap);
    c = &l->cap[l->ncap++];
    memset(c, 0, sizeof *c);
    c->y = y;
    c->from = from;
    c->byref = (uint8_t)byref;
    c->isthis = (uint8_t)isthis;
    c->init = init;
    c->f = RCC_xaddfield(S, l->cls, NULL, t, loc);
    c->f->bitw = -1;
}

static int RCC_xhascap(const RCC_Lam *l, const RCC_Decl *d) { int i; for (i = 0; i < l->ncap; i++) if (l->cap[i].from == d) return 1; return 0; }

/* The type of the captured variable, seen from here. */
static void RCC_xcapvar(RCC_State *S, RCC_Lam *l, RCC_Sym *y, RCC_Decl *d, int byref, uint32_t loc) {
    RCC_Type *t;
    if (d->kind == RCC_D_BIND) { /* the element alone, not the object around it */
        if (d->alt->kind != RCC_D_LOCAL) return;
        if (byref && d->fld && d->fld->bitw >= 0) d = d->alt; /* there are no references to bit-fields */
    } else if (d->kind != RCC_D_LOCAL) return;
    if (RCC_xhascap(l, d)) return;
    if (!d->ty || RCC_xhasauto(d->ty)) RCC_error(S, loc, "'%s' is used in its own initializer", y->name);
    t = RCC_xnoref(d->ty);
    if (t->kind == RCC_FUNC) byref = 1;
    if (byref && d->kind == RCC_D_LOCAL && d->leaffn != S->fnid && RCC_xfindcap(S, d)) t = RCC_xfindcap(S, d)->ty; /* the copy in the closure around may be const */
    if (S->x->c.pred && byref) t = RCC_xqual(S, t, RCC_CONST);
    RCC_xaddcap(S, l, y, d, byref, 0, byref ? RCC_xref(S, t, 1) : t, NULL, loc);
}

/* Is y the name of a parameter? pars is the '(' of the parameters, or NULL. */
static int RCC_xisparm(RCC_State *S, RCC_Tok *pars, const RCC_Sym *y) {
    RCC_Tok *p, *q, *e, *end;
    if (!pars) return 0;
    for (p = pars + 1, end = pars + pars->len; p < end; p = e + 1) {
        e = RCC_xelemend(S, p);
        for (q = p + 1; q < e && q->k != '='; q += q->k == '(' || q->k == '[' ? q->len + 1 : 1)
            if (q->k == RCC_T_ID && q->u.id == y && q[-1].k != RCC_T_SCOPE && (q + 1 == e || q[1].k == '=' || q[1].k == '[')) return 1;
    }
    return 0;
}

/* Can a lambda here capture the local variable d, or this if d is NULL? Not if a lambda
   around it does not; then the name in its body may be that of something else. */
static int RCC_xcanreach(RCC_State *S, const RCC_Decl *d) {
    const RCC_Lam *l = S->x->c.lam;
    int i;
    if (!l || !S->x->fn.thisd) return 1;
    if (d) return d->leaffn == S->fnid || d->cbuf || S->x->fn.inceval || RCC_xfindcap(S, d) != NULL;
    for (i = 0; i < l->ncap && !l->cap[i].isthis; i++) {}
    return i < l->ncap || S->x->c.thisn != NULL;
}

/* If a variable is declared at d, in the body of a lambda that starts at body: the end of where
   it hides others, which is the block, or the statement whose parentheses it is in. Otherwise,
   or if the declaration is not as simple as "T x", NULL. */
static RCC_Tok *RCC_xhides(RCC_Tok *body, RCC_Tok *d) {
    RCC_Tok *q = d - 1, *open, *e;
    int next = d[1].k;
    if (q->k != RCC_T_ID && q->k != RCC_K_auto && q->k != RCC_K_bool && !(q->k >= RCC_K_char && q->k <= RCC_K_unsigned)) return NULL;
    while (q[-1].k == RCC_T_SCOPE && q[-2].k == RCC_T_ID) q -= 2;
    if (q[-1].k == RCC_K_const) q--;
    if (q[-1].k != ';' && q[-1].k != '{' && q[-1].k != '}' && q[-1].k != '(') return NULL;
    for (open = q - 1; (open->k != '{' && open->k != '(' && open->k != '[') || open + open->len < d; open--) if (open <= body) return NULL;
    e = open + open->len;
    if (open->k == '(') {
        if (next != '=' && next != ':' && next != ',' && next != ')' && next != '{') return NULL;
        if (next == ':') for (q = d + 1; q < e; q++) if (q->k == RCC_T_ID && q->u.id == d->u.id) return NULL; /* what a loop goes through is outside */
        for (q = e + 1; q->k != '{' && q->k != ';' && q->k != '=' && q->k != ',' && q->k != ')' && q->k != '}' && q->k != RCC_T_EOF; q++) if (q->k == '(' || q->k == '[') q += q->len;
        if (q->k == '{') e = q + q->len;
        else if (q->k == ';') e = q;
    } else if (open->k != '{' || (next != '=' && next != ';' && next != '{' && next != '(')) return NULL;
    return e;
}

/* Captures what the parameters and the body mention, except for the parameters themselves. */
static void RCC_xautocap(RCC_State *S, RCC_Lam *l, RCC_Tok *pars, RCC_Tok *body) {
    RCC_Decl *d;
    RCC_Tok *p = pars ? pars : body, *e = body + body->len, *q;
    struct { const RCC_Sym *y; const RCC_Tok *e; } hid[16]; /* names that stand for something else up to e */
    int i, dots, nhid = 0;
    for (; p < e; p++) {
        if (p->k == RCC_K_this) {
            if (S->x->c.thisty && l->dflt && RCC_xcanreach(S, NULL)) { for (i = 0; i < l->ncap && !l->cap[i].isthis; i++) {} if (i == l->ncap) RCC_xaddcap(S, l, NULL, NULL, 0, 1, RCC_xptr(S, S->x->c.thisty), NULL, p->loc); }
            continue;
        }
        if (p->k != RCC_T_ID && p->k != RCC_K_operator) continue;
        if (p[-1].k == '.' || p[-1].k == RCC_T_ARROW) continue;
        if (p->k == RCC_T_ID && p[-1].k != RCC_T_SCOPE && (d = RCC_xlocal(S, p->u.id)) != NULL) {
            if (RCC_xisparm(S, pars, p->u.id) || RCC_xhascap(l, d)) continue;
            for (i = 0; i < nhid && !(hid[i].y == p->u.id && p < hid[i].e); i++) {}
            if (i < nhid) continue;
            if (p > body && nhid < 16 && (q = RCC_xhides(body, p)) != NULL) { hid[nhid].y = p->u.id; hid[nhid++].e = q; continue; }
            dots = d->kind == RCC_D_PACK;
            for (i = 0; i < (dots ? d->nelem : 1); i++) {
                RCC_Decl *v = dots ? d->elems[i] : d;
                if (v->kind != RCC_D_LOCAL && v->kind != RCC_D_BIND) continue;
                if (v->kind == RCC_D_LOCAL && v->cbuf && !v->crel && l->dflt == '=' && !(p[-1].k == '&' && p[-2].k != RCC_T_ID && p[-2].k != ')' && p[-2].k != ']' && p[-2].k != RCC_T_NUM)) continue; /* only its value matters */
                if (v->kind == RCC_D_LOCAL && (!v->ty || RCC_xhasauto(v->ty))) continue; /* being initialized: this is another one, or an error */
                if (v->kind == RCC_D_LOCAL && !RCC_xcanreach(S, v)) continue;
                RCC_xcapvar(S, l, p->u.id, v, l->dflt == '&', p->loc);
            }
            continue;
        }
        if (S->x->c.thisty && RCC_xisclass(S->x->c.thisty)) { /* a member of the class means this->member */
            RCC_Look k;
            for (i = 0; i < l->ncap && !l->cap[i].isthis; i++) {}
            if (i < l->ncap || p->k != RCC_T_ID || !RCC_xcanreach(S, NULL)) continue;
            if (p[1].k == RCC_T_SCOPE) continue;
            if (RCC_xlookin(S, RCC_xclsof(S->x->c.thisty)->sc, p->u.id, &k) && ((k.d && k.d->kind == RCC_D_FIELD) || k.fn)) RCC_xaddcap(S, l, NULL, NULL, 0, 1, RCC_xptr(S, S->x->c.thisty), NULL, p->loc);
        }
    }
}

/* What a capture is initialized with, in the function around the lambda. */
static RCC_Node *RCC_xcapinit(RCC_State *S, RCC_Cap *c, uint32_t loc) {
    RCC_Node *n;
    RCC_Type *t = c->f->ty;
    if (c->isthis == 1) return RCC_xthis(S, loc);
    if (c->isthis == 2) n = RCC_xderef(S, RCC_xthis(S, loc), S->x->c.thisty, 1);
    else n = RCC_xuse(S, c->from, loc);
    if (t->ref) return RCC_xconvert(S, n, t, 0, "capture");
    if (t->kind == RCC_ARRAY) return RCC_xcopyarray(S, n, RCC_I_DIRECT, loc);
    return RCC_xconvert(S, n, RCC_xuq(S, t), RCC_I_DIRECT, "capture");
}

/* Lets a closure without captures convert to a function pointer: op is its operator(). */
static void RCC_xinvoker(RCC_State *S, RCC_Cls *c, RCC_Decl *op, uint32_t loc) {
    RCC_Decl *cv, *iv, a;
    RCC_Dcl dc;
    RCC_Type *ft = RCC_xfunc(S, op->ty->base, op->ty->params, op->ty->variadic, 0, op->ty->scoped);
    memset(&dc, 0, sizeof dc);
    memset(&a, 0, sizeof a);
    iv = op->stat ? op : RCC_xnewdecl(S, RCC_D_FUNC, RCC_intern(S, "_FUN"), ft);
    if (iv != op) {
    iv->sc = c->sc;
    iv->stat = iv->is_static = iv->is_inline = 1;
    iv->defined = 1;
    iv->sp = RCC_SP_INVOKER;
    iv->alt = op;
    iv->autoret = op->autoret;
    iv->parms = op->parms->next;
    }
    dc.id.y = S->x->y_conv;
    dc.id.sp = RCC_SP_CONV;
    dc.loc = loc;
    dc.ty = RCC_xfunc(S, RCC_xptr(S, ft), NULL, 0, RCC_CONST, 1);
    cv = RCC_xdeclfn(S, c->sc, &dc, &a, 1);
    cv->linkc = 0;
    cv->defined = 1;
    cv->is_inline = cv->cexpr = 1;
    cv->alt = iv;
    cv->implicit = 1;
    cv->autoret = op->autoret;
}

/* The same for a generic lambda, when the pointer type t is wanted. */
static void RCC_xlamconv(RCC_State *S, RCC_Cls *c, const RCC_Type *t) {
    RCC_Name *e;
    RCC_Decl *op;
    RCC_Node *args = NULL, **pa = &args;
    RCC_Field *p;
    int n = 0;
    if (!c->lam->generic || c->lam->ncap || c->lam->dflt || !RCC_xisptr(t) || t->base->kind != RCC_FUNC) return;
    e = RCC_xentry(S, c->sc, S->x->y_call, 0);
    for (p = t->base->params; p; p = p->next, n++) { *pa = RCC_xfakenode(S, p->ty); pa = &(*pa)->next; }
    op = e && e->fn && e->fn->d->tm && !e->fn->d->xobj ? RCC_xdeduce(S, e->fn->d, NULL, 0, args, n, NULL, NULL, 0) : NULL;
    if (!op || op->alt) return;
    RCC_xneedret(S, op);
    op->alt = op;
    RCC_xinvoker(S, c, op, op->loc);
}

static RCC_Node *RCC_xlambda(RCC_State *S) {
    RCC_Tok *open = RCC_POS(S), *p, *body, *pars = NULL, *head = NULL;
    RCC_Lam *l;
    RCC_Cls *c;
    RCC_Decl **memo, *op, a;
    RCC_Dcl dc;
    RCC_Node *r, *e, **pe;
    RCC_Cx cx;
    int i, generic = 0, first, k;
    uint32_t loc = S->tok.loc;
    /* find the parts */
    p = open + open->len + 1;
    if (p->k == '<') {
        RCC_XSINCE(p->loc, 2020, "a lambda expression with template parameters");
        head = p;
        p = RCC_xangle(p);
        if (p && p->k == RCC_K_requires) p = RCC_xreqend(p + 1);
        if (!p) RCC_error(S, loc, "invalid lambda expression");
    }
    RCC_XSINCE(loc, 2011, "a lambda expression");
    if (p->k == '[' && p[1].k == '[') { RCC_XSINCE(p->loc, 2023, "an attribute before the parameters of a lambda expression"); while (p->k == '[' && p[1].k == '[') p += p->len + 1; }
    if (p->k == '(') { pars = p; p += p->len + 1; }
    else if (p->k != '{') RCC_XSINCE(p->loc, 2023, "a lambda expression without '()'");
    for (body = p; body->k != '{'; body++) {
        if (body->k == '(' || body->k == '[') body += body->len;
        if (body->k == ';' || body->k == RCC_T_EOF) RCC_error(S, loc, "invalid lambda expression");
        if (body->k == RCC_K_decltype) body += body[1].len + 1;
        if (body->k == RCC_K_requires) body = RCC_xreqend(body + 1) - 1;
    }
    if (S->x->c.dep) { RCC_xseek(S, body); RCC_xskip(S); return RCC_xdepnode(S); }
    memo = RCC_xmemo(S, open);
    first = !*memo;
    if (first) {
        RCC_Scp *sc = RCC_xfnscope(S);
        c = RCC_xnewclass(S, RCC_STRUCT, NULL, sc);
        c->lambda = 1;
        c->evalblk = S->x->evalblk;
        S->x->evalblk = 0;
        c->d->sc = sc;
        c->d->loc = loc;
        c->d->building = 1;
        *memo = c->d;
        l = c->lam = RCC_alloc(S, &S->perm, sizeof *l);
        l->cls = c;
        l->othis = S->x->c.thisty;
        l->up = S->x->c.lam;
    } else { c = RCC_xclsof((*memo)->ty); l = c->lam; }
    /* the captures */
    r = RCC_node(S, RCC_N_XAGG, c->ty, NULL, NULL);
    r->loc = loc;
    pe = &r->b;
    RCC_next(S);
    i = 0;
    if ((S->tok.k == '=' || S->tok.k == '&') && (RCC_LA(S, 1) == ',' || RCC_LA(S, 1) == ']')) { l->dflt = (uint8_t)S->tok.k; RCC_next(S); RCC_accept(S, ','); if (l->dflt == '=' && S->tok.k == RCC_K_this) RCC_XSINCE(S->tok.loc, 2020, "[=, this]"); }
    while (S->tok.k != ']') {
        RCC_Tok *st = RCC_POS(S), *en = NULL;
        int n = RCC_xexpand(S, &en), old = S->x->c.pidx;
        RCC_Decl *pk = NULL;
        if (n < 0 && st[st->k == '&'].k == RCC_T_ELLIPSIS) { /* a pack of new variables */
            RCC_Tok *q = st + (st->k == '&') + 1;
            RCC_XSINCE(st->loc, 2020, "a pack in a capture");
            en = RCC_xelemend(S, q);
            n = RCC_xpackn(S, q, en);
            if (n < 0 || q->k != RCC_T_ID) RCC_error(S, st->loc, "expected the initializer of a pack");
            if (first) {
                pk = RCC_newdecl(S, RCC_D_PACK, q->u.id, NULL);
                pk->elems = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *pk->elems);
                { RCC_Decl **v = RCC_alloc(S, &S->perm, (size_t)(l->npacks + 1) * sizeof *v); if (l->npacks) memcpy(v, l->packs, (size_t)l->npacks * sizeof *v); l->packs = v; }
                l->packs[l->npacks++] = pk;
            }
        }
        for (k = 0; k < (n < 0 ? 1 : n); k++) {
            int ref = 0;
            RCC_Sym *y;
            RCC_Look lk;
            if (n >= 0) { RCC_xseek(S, st); S->x->c.pidx = k; }
            if (S->tok.k == '*') { RCC_XSINCE(S->tok.loc, 2017, "a capture of *this"); RCC_next(S); RCC_expect(S, RCC_K_this); if (first) RCC_xaddcap(S, l, NULL, NULL, 0, 2, RCC_xuq(S, S->x->c.thisty), NULL, loc); continue; }
            if (S->tok.k == RCC_K_this && !S->x->c.thisty) RCC_error(S, S->tok.loc, "there is no 'this' here");
            if (RCC_accept(S, RCC_K_this)) { if (first) RCC_xaddcap(S, l, NULL, NULL, 0, 1, RCC_xptr(S, S->x->c.thisty), NULL, loc); continue; }
            if (RCC_accept(S, '&')) ref = 1;
            RCC_accept(S, RCC_T_ELLIPSIS);
            if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected a name to capture");
            y = S->tok.u.id;
            RCC_next(S);
            if (S->tok.k == '=' || S->tok.k == '(' || S->tok.k == '{') { /* a new variable */
                RCC_XSINCE(S->tok.loc, n >= 0 ? 2020 : 2014, "a capture with an initializer");
                RCC_Type *t = ref ? RCC_xref(S, S->x->t_auto, 1) : S->x->t_auto;
                RCC_Node *v = RCC_xparseinit(S, &t, loc);
                RCC_Decl *d;
                if (first) {
                    d = RCC_xnewdecl(S, RCC_D_LOCAL, y, t);
                    d->leaffn = -1;
                    RCC_xaddcap(S, l, y, d, ref, 3, t, NULL, loc);
                    l->cap[l->ncap - 1].isthis = 0;
                    l->cap[l->ncap - 1].own = 1 + (pk != NULL);
                    if (pk) pk->elems[pk->nelem++] = d;
                }
                { int q, cnt = 0; for (q = 0; q < l->ncap; q++) if (l->cap[q].own && cnt++ == i) l->cap[q].init = v; }
                i++;
                continue;
            }
            if (!RCC_xlookup(S, y, &lk) || !lk.d) RCC_error(S, loc, "'%s' is not declared", y->name);
            if (lk.d->kind == RCC_D_PACK) lk.d = RCC_xpackelem(S, lk.d);
            if (first) RCC_xcapvar(S, l, y, lk.d, ref, loc);
        }
        S->x->c.pidx = old;
        if (n >= 0) RCC_xseek(S, en);
        if (S->tok.k != ']') RCC_expect(S, ',');
    }
    if (!first) { /* the function is compiled again: find the new variables */
        int q, k2;
        for (q = 0; q < l->ncap; q++) {
            RCC_Look lk;
            RCC_Cap *cp = &l->cap[q];
            if (cp->own || cp->isthis || !RCC_xlookup(S, cp->y, &lk) || !lk.d) continue;
            if (lk.d->kind == RCC_D_PACK) {
                for (i = k2 = 0; k2 < q; k2++) i += l->cap[k2].y == cp->y;
                if (i >= lk.d->nelem) continue;
                lk.d = lk.d->elems[i];
            }
            if (lk.d->kind == RCC_D_BIND && cp->from->kind != RCC_D_BIND) lk.d = lk.d->alt;
            if (lk.d != cp->from) { cp->old = cp->from; cp->from = lk.d; }
        }
    }
    if (first) {
        if (l->dflt) RCC_xautocap(S, l, pars, body);
        c->ty->rec->align = 0;
        RCC_xfinish(S, c);
        c->d->building = 0;
        /* the call operator */
        if (pars) for (p = pars + 1; p < pars + pars->len; p++) { if (p->k == '(' && p[-1].k == RCC_K_decltype) p += p->len; if (p->k == RCC_K_auto) generic++; }
        if (generic) RCC_XSINCE(pars->loc, 2014, "'auto' in the parameters of a lambda expression");
        if (generic || head) {
            RCC_Tmpl *tm;
            memset(&a, 0, sizeof a);
            RCC_xenter(S, &cx, c->sc, head ? head : pars);
            S->x->c.dep = 1;
            if (head) { tm = RCC_xtparms(S); RCC_xattrs(S, NULL); }
            else { tm = RCC_alloc(S, &S->perm, sizeof *tm); tm->p = RCC_alloc(S, &S->perm, sizeof *tm->p); }
            tm->kind = RCC_TM_FUNC;
            tm->lambda = 1;
            tm->tok = RCC_POS(S);
            tm->body = body;
            tm->sc = c->sc;
            RCC_xlambdafn(S, &dc, &a, NULL, NULL, 0, 1);
            RCC_xabbreviated(S, tm, &dc);
            RCC_xrestorecx(S, &cx);
            op = RCC_xnewdecl(S, RCC_D_FUNC, S->x->y_call, dc.ty);
            op->tm = tm;
            tm->d = op;
            op->meth = !a.is_static;
            op->stat = a.is_static;
            op->sc = c->sc;
            op->loc = loc;
            if (op->meth) RCC_xaddthis(S, op, c);
            RCC_xfillfn(S, op, &dc, &a);
            op->cexpr = op->is_inline = 1;
            op->lam = l;
            RCC_xaddname(S, c->sc, op, op->name);
            RCC_xordinal(S, c->d);
            l->generic = 1;
        } else {
            memset(&a, 0, sizeof a);
            RCC_xenter(S, &cx, c->sc, pars ? pars : NULL);
            S->x->c.thisty = l->othis;
            if (pars) RCC_xlambdafn(S, &dc, &a, NULL, NULL, 0, 0);
            else {
                memset(&dc, 0, sizeof dc);
                dc.id.y = S->x->y_call;
                dc.loc = loc;
                dc.isfn = dc.member = 1;
                RCC_xseek(S, open + open->len + 1);
                for (; S->tok.k != '{'; RCC_next(S)) if (S->tok.k == RCC_T_ARROW) break; else if (S->tok.k == RCC_K_mutable) a.mut = 1; else if (S->tok.k == RCC_K_static) { RCC_XSINCE(S->tok.loc, 2023, "a static lambda expression"); a.is_static = 1; }
                dc.ty = S->x->t_auto;
                if (S->tok.k == RCC_T_ARROW) { int base = S->nscope; S->level++; RCC_xbindcaps(S); RCC_next(S); dc.ty = RCC_xtypeid(S); RCC_unbind(S, base); S->level--; }
                dc.ty = RCC_xfunc(S, dc.ty, NULL, 0, a.mut ? 0 : RCC_CONST, 0);
            }
            RCC_xrestorecx(S, &cx);
            a.kind = 0;
            op = RCC_xdeclfn(S, c->sc, &dc, &a, 1);
            op->linkc = 0;
            RCC_xordinal(S, c->d);
            op->btok = body;
            op->defined = 1;
            op->cexpr = op->is_inline = 1;
            op->inclass = 1;
            op->lam = l;
            if (!l->ncap && !l->dflt && !op->xobj) RCC_xinvoker(S, c, op, loc);
        }
    }
    for (i = 0; i < l->ncap; i++) { /* the closure object */
        RCC_Cap *q = &l->cap[i];
        e = RCC_node(S, RCC_N_XELT, q->f->ty, q->own ? q->init : RCC_xcapinit(S, q, loc), NULL);
        q = &l->cap[i];
        if (q->f->ty->ref) e->a = RCC_xaddr(S, e->a, q->f->ty);
        e->u.i = q->f->off;
        *pe = e;
        pe = &e->next;
    }
    RCC_xseek(S, body);
    RCC_xskip(S);
    return r;
}
