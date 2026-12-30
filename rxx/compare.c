/* C++20 comparisons: <=> on built-in types, and comparison operators that the
   compiler writes. */

/* The token of the comparison operator y, or 0. */
static int RCC_xcmpop(RCC_State *S, const RCC_Sym *y) {
    static const uint8_t k[] = {RCC_T_CMP3, RCC_T_EQ, RCC_T_NE, '<', '>', RCC_T_LE, RCC_T_GE};
    size_t i;
    for (i = 0; i < sizeof k; i++) if (RCC_xopname(S, k[i]) == y) return k[i];
    return 0;
}

/* The type std::partial_ordering, weak_ordering or strong_ordering. */
static RCC_Type *RCC_xordering(RCC_State *S, int i, uint32_t loc) {
    static const char *const names[] = {"partial_ordering", "weak_ordering", "strong_ordering"};
    RCC_Look l;
    if (!S->x->std || !RCC_xlookin(S, S->x->std, RCC_intern(S, names[i]), &l) || !l.tag || !RCC_xcomplete(S, l.tag->ty)) RCC_error(S, loc, "'<=>' needs '#include <compare>'");
    return l.tag->ty;
}

/* The value t::name. */
static RCC_Node *RCC_xordval(RCC_State *S, RCC_Type *t, const char *name, uint32_t loc) {
    RCC_Look l;
    if (!RCC_xisclass(t) || !RCC_xlookin(S, RCC_xclsof(t)->sc, RCC_intern(S, name), &l) || !l.d) RCC_error(S, loc, "'%s' has no member '%s'", RCC_xtystr(S, t), name);
    return RCC_xuse(S, l.d, loc);
}

/* The literal 0, which orderings are compared with. */
static RCC_Node *RCC_xlit0(RCC_State *S) {
    RCC_Node *n = RCC_num(S, RCC_INT_T(S), 0);
    n->sub = 7;
    return n;
}

/* c ? a : b, where a and b are objects of one class. */
static RCC_Node *RCC_xchoose(RCC_State *S, RCC_Node *c, RCC_Node *a, RCC_Node *b) {
    RCC_Node *n = RCC_node(S, RCC_N_COND, a->ty, c, a);
    n->c = b;
    n->sub2 = 1;
    return n;
}

/* a <=> b on built-in types */
static RCC_Node *RCC_xspaceship(RCC_State *S, RCC_Node *a, RCC_Node *b, uint32_t loc) {
    RCC_Node *n, *v[2];
    RCC_Type *t;
    int i, s[2], flo;
    a = v[0] = RCC_xoperand(S, a);
    b = v[1] = RCC_xoperand(S, b);
    flo = RCC_isflo(a->ty) || RCC_isflo(b->ty);
    for (i = 0; i < 2; i++) if (RCC_xisclass(v[i]->ty) || v[i]->ty->kind == RCC_VOID || v[i]->ty->xk == RCC_XK_MEMPTR || v[i]->ty->xk == RCC_XK_NULLPTR) RCC_xbadops(S, RCC_T_CMP3, a, b, loc);
    if ((a->ty->uq == S->x->t_bool) != (b->ty->uq == S->x->t_bool)) RCC_xbadops(S, RCC_T_CMP3, a, b, loc);
    if (!flo && RCC_isint(a->ty) && RCC_isint(b->ty) && a->ty->uq != b->ty->uq) { /* no negative number may turn into a positive one */
        t = RCC_common(S, a->ty, b->ty);
        for (i = 0; i < 2 && RCC_isunsigned(S, t); i++) if (!RCC_isunsigned(S, v[i]->ty) && !(v[i]->op == RCC_N_CONST && v[i]->u.i >= 0)) RCC_error(S, loc, "'<=>' would convert '%s' to '%s'", RCC_xtystr(S, v[i]->ty), RCC_xtystr(S, t));
    }
    for (i = 0; i < 2; i++) s[i] = S->f ? RCC_newslot(S, RCC_sizeof(S, v[i]->ty), RCC_alignof(S, v[i]->ty)) : 0;
#define RCC_W(k) RCC_xbuiltinop(S, k, RCC_slotnode(S, a->ty->uq, s[0]), RCC_slotnode(S, b->ty->uq, s[1]), loc)
    t = RCC_xordering(S, flo ? 0 : 2, loc);
    n = RCC_xordval(S, t, "greater", loc);
    if (flo) n = RCC_xchoose(S, RCC_W('>'), n, RCC_xordval(S, t, "unordered", loc));
    n = RCC_xchoose(S, RCC_W('<'), RCC_xordval(S, t, "less", loc), n);
    n = RCC_xchoose(S, RCC_W(RCC_T_EQ), RCC_xordval(S, t, flo ? "equivalent" : "equal", loc), n);
#undef RCC_W
    n = RCC_xprval(S, n, t->uq);
    for (i = 1; i >= 0; i--) { n = RCC_node(S, RCC_N_XLET, n->ty, v[i], n); n->u.i = s[i]; }
    n->loc = loc;
    return n;
}

/* a <=> b as an r, which == and < can stand in for. */
static RCC_Node *RCC_xsynth3(RCC_State *S, RCC_Node *a, RCC_Node *b, RCC_Type *r, uint32_t loc) {
    RCC_Node *n, *m;
    RCC_Soft s;
    int part;
    if (!r) return RCC_xoper(S, RCC_T_CMP3, a, b, loc);
    if (RCC_TRY(S, s)) {
        n = RCC_xconvert(S, RCC_xoper(S, RCC_T_CMP3, a, b, loc), r->uq, RCC_I_DIRECT, "comparison");
        RCC_xsoftout(S, &s, 0);
        return n;
    }
    RCC_xsoftout(S, &s, 1);
    part = r->uq == RCC_xordering(S, 0, loc)->uq;
    n = RCC_xordval(S, r, "greater", loc);
    if (part) n = RCC_xchoose(S, RCC_xbool(S, RCC_xoper(S, '<', b, a, loc)), n, RCC_xordval(S, r, "unordered", loc));
    m = RCC_xbool(S, RCC_xoper(S, '<', a, b, loc));
    n = RCC_xchoose(S, m, RCC_xordval(S, r, "less", loc), n);
    n = RCC_xchoose(S, RCC_xbool(S, RCC_xoper(S, RCC_T_EQ, a, b, loc)), RCC_xordval(S, r, part || r->uq == RCC_xordering(S, 1, loc)->uq ? "equivalent" : "equal", loc), n);
    return RCC_xprval(S, n, r->uq);
}

typedef struct { RCC_Decl *d; int op, dry, cat, no; } RCC_Cmp; /* cat: the weakest ordering so far; no: where "not equal" goes */

/* Compares one part of two objects. */
static void RCC_xcmppart(RCC_State *S, RCC_Cmp *c, RCC_Node *l, RCC_Node *r) {
    uint32_t loc = c->d->loc;
    RCC_Node *n;
    int i;
    if (l->ty->kind == RCC_ARRAY) {
        int s = 0, top = 0, body, end = 0;
        RCC_Node *x = RCC_num(S, S->t_size, 0);
        if (!c->dry) {
            s = RCC_newslot(S, 8, 8);
            RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_iconst(S, RCC_I64, 0), 0);
            top = RCC_newblk(S);
            body = RCC_newblk(S);
            end = RCC_newblk(S);
            RCC_jmp(S, top);
            RCC_start(S, top);
            RCC_gencond(S, RCC_binary(S, '<', RCC_slotnode(S, S->t_size, s), RCC_num(S, S->t_size, l->ty->len), loc), body, end);
            RCC_start(S, body);
            x = RCC_slotnode(S, S->t_size, s);
        }
        RCC_xcmppart(S, c, RCC_xsubscript(S, l, x, loc), RCC_xsubscript(S, r, c->dry ? x : RCC_slotnode(S, S->t_size, s), loc));
        if (c->dry) return;
        RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_bin(S, RCC_ADD, RCC_I64, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), RCC_iconst(S, RCC_I64, 1)), 0);
        RCC_jmp(S, top);
        RCC_start(S, end);
        return;
    }
    if (c->op == RCC_T_EQ) {
        n = RCC_xbool(S, RCC_xoper(S, RCC_T_EQ, l, r, loc));
        if (c->dry) return;
        i = RCC_newblk(S);
        RCC_xcondjmp(S, n, i, c->no);
        RCC_start(S, i);
        return;
    }
    n = RCC_xsynth3(S, l, r, c->d->autoret ? NULL : c->d->ty->base, loc);
    if (c->dry) {
        for (i = 0; i < 3 && n->ty->uq != RCC_xordering(S, i, loc)->uq; i++) {}
        if (i == 3) RCC_error(S, loc, "'<=>' of a part is a '%s'", RCC_xtystr(S, n->ty));
        if (i < c->cat) c->cat = i;
    } else {
        RCC_Decl *v = RCC_xhidden(S, c->d->ty->base->uq, loc);
        int ret = RCC_newblk(S), next = RCC_newblk(S);
        RCC_xinitlocal(S, v, n, S->x->fn.cl);
        RCC_xcondjmp(S, RCC_xoper(S, RCC_T_NE, RCC_xvarnode(S, v, loc), RCC_xlit0(S), loc), ret, next);
        RCC_start(S, ret);
        RCC_xreturn(S, RCC_xvarnode(S, v, loc), loc);
        RCC_start(S, next);
    }
}

/* Goes through what a defaulted comparison does. */
static void RCC_xcmpwalk(RCC_State *S, RCC_Cmp *m) {
    RCC_Decl *d = m->d;
    RCC_Field *p, *f;
    RCC_Node *l, *r, *n;
    RCC_Cls *c;
    int i;
    for (p = d->ty->params; p && p->next; p = p->next) {}
    if (!p || !RCC_xisclass(RCC_xnoref(p->ty))) RCC_error(S, d->loc, "a defaulted comparison needs a class");
    c = RCC_xclsof(RCC_xnoref(p->ty));
    RCC_xcomplete(S, c->ty);
    if (m->dry) {
        RCC_Type *t = d->meth ? RCC_xqual(S, c->ty, d->ty->fq & 3) : RCC_xnoref(d->ty->params->ty), *u = RCC_xnoref(p->ty);
        l = RCC_xderef(S, RCC_num(S, RCC_xptr(S, t), 0), t, 1);
        r = RCC_xderef(S, RCC_num(S, RCC_xptr(S, u), 0), u, 1);
    } else {
        p = RCC_xparms(d);
        l = d->meth || d->xobj ? RCC_xself(S, c) : RCC_xvarnode(S, p->d, d->loc);
        if (!d->meth) p = p->next;
        r = RCC_xvarnode(S, p->d, d->loc);
    }
    if (m->op != RCC_T_EQ && m->op != RCC_T_CMP3) {
        if (m->op == RCC_T_NE) n = RCC_node(S, RCC_N_LNOT, S->x->t_bool, RCC_xbool(S, RCC_xoper(S, RCC_T_EQ, l, r, d->loc)), NULL);
        else n = RCC_xoper(S, m->op, RCC_xoper(S, RCC_T_CMP3, l, r, d->loc), RCC_xlit0(S), d->loc);
        if (!m->dry) RCC_xreturn(S, n, d->loc);
        return;
    }
    if (c->isunion && c->ty->rec->fields) RCC_error(S, d->loc, "a union cannot be compared");
    if (!m->dry) m->no = RCC_newblk(S);
    for (i = 0; i < c->nbase; i++) {
        RCC_Type *b = c->base[i].ty;
        RCC_xcmppart(S, m, RCC_xbaselv(S, l, RCC_xqual(S, b, RCC_xcv(l->ty)), d->loc), RCC_xbaselv(S, r, RCC_xqual(S, b, RCC_xcv(r->ty)), d->loc));
    }
    for (f = c->ty->rec->fields; f; f = f->next) {
        RCC_Name *e;
        if (f->isbase || (!f->name && f->bitw >= 0)) continue;
        if (!f->name || f->ty->ref) RCC_error(S, d->loc, "an anonymous member or a reference cannot be compared");
        e = RCC_xentry(S, c->sc, f->name, 0);
        RCC_xcmppart(S, m, RCC_xfieldof(S, l, e->d, d->loc), RCC_xfieldof(S, r, e->d, d->loc));
    }
    if (m->dry) return;
    if (m->op == RCC_T_EQ) {
        RCC_xreturn(S, RCC_num(S, S->x->t_bool, 1), d->loc);
        RCC_start(S, m->no);
        RCC_xreturn(S, RCC_num(S, S->x->t_bool, 0), d->loc);
    } else RCC_xreturn(S, RCC_xordval(S, RCC_xordering(S, 2, d->loc), "equal", d->loc), d->loc);
}

/* Finds out whether a defaulted comparison is possible, what it returns and
   whether it may throw: d->cmpst is 2 then, otherwise 1. */
static void RCC_xcheckcmp(RCC_State *S, RCC_Decl *d) {
    RCC_Cmp m;
    RCC_Soft s;
    RCC_Type *volatile t = NULL;
    int th = S->x->c.throws;
    if (d->cmpst || !d->dflt || d->ck != RCC_CK_CMP) return;
    d->cmpst = 1;
    m.d = d;
    m.op = RCC_xcmpop(S, d->name);
    m.dry = 1;
    m.cat = 2;
    m.no = 0;
    if (RCC_TRY(S, s)) {
        RCC_Cx k;
        RCC_xenter(S, &k, d->ns ? d->ns : d->sc, NULL);
        RCC_xpushfn(S);
        RCC_xevalfn(S);
        S->x->c.uneval = 1;
        S->x->c.throws = 0;
        RCC_xcmpwalk(S, &m);
        if (S->x->c.throws) d->cmpst = 2;
        t = m.op == RCC_T_CMP3 ? RCC_xordering(S, m.cat, d->loc) : S->x->t_bool;
        RCC_xdropfn(S);
        RCC_xpopfn(S);
        RCC_xrestorecx(S, &k);
        RCC_xsoftout(S, &s, 0);
    } else RCC_xsoftout(S, &s, 1);
    S->x->c.throws = th;
    if (!t) d->del = 1;
    if (d->autoret) {
        d->ty = RCC_xfunc(S, t ? t : RCC_INT_T(S), d->ty->params, 0, d->ty->fq, d->ty->scoped);
        d->autoret = 0;
    }
}

static void RCC_xsynthcmp(RCC_State *S, RCC_Decl *d) {
    RCC_Cmp m;
    memset(&m, 0, sizeof m);
    m.d = d;
    m.op = RCC_xcmpop(S, d->name);
    RCC_xcmpwalk(S, &m);
}

/* A class with a defaulted <=> gets == as well. */
static void RCC_ximpliciteq(RCC_State *S, RCC_Cls *c) {
    RCC_Decl a, *d = c->cmp3, *e;
    RCC_Dcl dc;
    RCC_Field *p, *q, **pq = &dc.parms;
    memset(&a, 0, sizeof a);
    memset(&dc, 0, sizeof dc);
    dc.loc = d->loc;
    dc.id.y = RCC_xopname(S, RCC_T_EQ);
    { RCC_Name *n = RCC_xentry(S, c->sc, dc.id.y, 0); if (c->haseq || (n && n->fn)) return; }
    for (p = RCC_xparms(d); p; p = p->next) {
        q = RCC_alloc(S, &S->perm, sizeof *q);
        *q = *p;
        q->next = NULL;
        q->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, p->ty);
        *pq = q;
        pq = &q->next;
    }
    dc.ty = RCC_xfunc(S, S->x->t_bool, dc.parms, 0, d->ty->fq, d->ty->scoped);
    dc.req = d->reqtok;
    dc.xobj = a.is_static = d->xobj;
    e = d->meth || d->xobj ? RCC_xdeclfn(S, c->sc, &dc, &a, 1) : RCC_xfriend(S, c, &dc, &a);
    e->reqst = d->reqst;
    e->ck = RCC_CK_CMP;
    e->dflt = e->is_inline = e->cexpr = e->implicit = 1;
    e->inclass = d->inclass;
    e->defined |= 1;
    e->virt = d->virt;
    if (d->meth) RCC_xaddvirtual(S, c, e);
}

/* May "a == b" be written the other way around, or as "a != b"? Not if there
   is a matching !=, as programs from before C++20 have. */
static int RCC_xrewritable(RCC_State *S, const RCC_Decl *d) {
    RCC_Name *n = d->sc ? RCC_xentry(S, d->sc, RCC_xopname(S, RCC_T_NE), 0) : NULL;
    RCC_Fl *f;
    for (f = n ? n->fn : NULL; f; f = f->next)
        if (f->d->ty && !f->d->tm == !d->tm && (!d->tm || f->d->tm->np == d->tm->np) && RCC_xsamesig(f->d->ty, d->ty, 1)) return 0;
    return 1;
}
