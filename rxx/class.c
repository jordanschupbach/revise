/* Classes: definition, layout, implicit members, vtables, type information.
   Everything follows the Itanium C++ ABI. */


/* ---- definition ---- */

static RCC_Cls *RCC_xnewclass(RCC_State *S, int kind, RCC_Sym *name, RCC_Scp *up) {
    RCC_Type *t = RCC_xnewtype(S, kind);
    RCC_Cls *c = RCC_alloc(S, &S->perm, sizeof *c);
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_TYPEDEF, name, t), *self;
    t->rec = RCC_alloc(S, &S->perm, sizeof *t->rec);
    t->rec->cls = c;
    t->td = d;
    c->ty = t;
    c->d = d;
    c->isunion = kind == RCC_UNION;
    c->sc = RCC_xnewscope(S, RCC_S_CLASS, up, name);
    c->sc->cls = c;
    c->sc->d = d;
    d->ns = c->sc;
    if (name) { /* the name of the class is a member of it */
        self = RCC_xnewdecl(S, RCC_D_TYPEDEF, name, t);
        self->implicit = 1;
        self->sc = c->sc;
        RCC_xentry(S, c->sc, name, 1)->d = self;
    }
    { RCC_Scp *s; for (s = up; s; s = s->up) if (s->kind == RCC_S_CLASS && s->cls->intmpl) c->intmpl = 1; }
    return c;
}

/* A class declared in a function remembers the names around it. */
static void RCC_xsnapshot(RCC_State *S, RCC_Scp *s) {
    int i, n = 0;
    s->lc = S->x->c.lc;
    s->infn = S->x->c.infn;
    if (!s->infn) { s->ofvar = S->x->c.ofvar; s->ofmem = S->x->c.ofmem; }
    s->pidx = S->x->c.pidx;
    s->snap = RCC_alloc(S, &S->perm, (size_t)(S->nscope + 1) * sizeof *s->snap);
    for (i = 0; i < S->nscope; i++) {
        RCC_Decl *d = S->scope[i].kind ? NULL : S->scope[i].sym->decl;
        if (!d || !RCC_xvisible(S, d)) continue;
        if (d->tmplt) { RCC_Decl *e = RCC_alloc(S, &S->perm, sizeof *e); *e = *d; e->tmplt = 0; e->lc = s->lc; d = e; } /* its scope comes and goes */
        s->snap[n++] = d;
    }
    s->nsnap = n;
}

/* The scope for things that belong to the function being compiled. */
static RCC_Scp *RCC_xfnscope(RCC_State *S) {
    RCC_Scp *s = RCC_xnewscope(S, RCC_S_TPARM, S->x->c.sc, NULL);
    RCC_xsnapshot(S, s);
    return s;
}

static RCC_Type *RCC_xclassspec(RCC_State *S, RCC_Decl *a) {
    RCC_Decl b, *d = NULL;
    RCC_Id id;
    RCC_Cls *c = NULL;
    int kind = S->tok.k == RCC_K_union ? RCC_UNION : RCC_STRUCT, isclass = S->tok.k == RCC_K_class, def, fwd;
    uint32_t loc;
    RCC_Name *n;
    int packed;
    RCC_Decl **memo = NULL;
    RCC_Tok *fmemo = NULL;
    memset(&b, 0, sizeof b);
    memset(&id, 0, sizeof id);
    RCC_next(S);
    packed = RCC_xattrs(S, &b) & RCC_A_PACKED;
    loc = S->tok.loc;
    if (S->tok.k == RCC_T_ID || S->tok.k == RCC_T_SCOPE) {
        int k = RCC_LA(S, 1);
        if (S->tok.k == RCC_T_ID && (k != RCC_T_SCOPE && k != '<')) { id.y = S->tok.u.id; RCC_next(S); }
        else {
            RCC_xid(S, &id, RCC_ID_DECL, NULL, NULL);
            if (id.dep) return RCC_xdepname(S, id.q, id.y, id.args, id.nargs);
            if (id.sp == RCC_SP_CTOR) { id.ty = id.q; }
        }
    }
    def = S->tok.k == '{' || S->tok.k == ':' || (S->tok.k == RCC_T_ID && S->tok.u.id == S->x->y_final && (RCC_LA(S, 1) == '{' || RCC_LA(S, 1) == ':'));
    fwd = def || (S->tok.k == ';' && a && !a->isfriend);
    if (id.ty) {
        if (id.ty->dep) return id.ty;
        c = RCC_xclsof(id.ty);
        if (!c) RCC_error(S, loc, "'%s' is not a class", RCC_xtystr(S, id.ty));
    } else if (id.qual) {
        d = id.l.tag ? id.l.tag : id.l.d;
        if (!d) RCC_error(S, loc, "'%s' is not declared there", id.y->name);
        c = d->ty ? RCC_xclsof(d->ty) : NULL;
        if (!c) RCC_error(S, loc, "'%s' is not a class", id.y->name);
    } else if (id.y) {
        if (fwd) { /* declares it here */
            if (S->x->c.local) { d = RCC_xlocal(S, id.y); if (d && (d->scope != S->level || !RCC_xistag(d))) d = NULL; }
            else { n = RCC_xentry(S, S->x->c.sc, id.y, 0); d = n ? n->tag : NULL; }
        } else {
            d = RCC_xlooktag(S, id.y);
            if (d && d->kind == RCC_D_TMPL) RCC_error(S, loc, "'%s' needs template arguments", id.y->name);
        }
        if (d && d->ty && d->ty->dep) return d->ty;
        c = d && d->ty ? RCC_xclsof(d->ty) : NULL;
    }
    if (def && S->x->c.local && !S->x->c.dep) { /* functions may be compiled twice, with the same classes */
        memo = RCC_xmemo(S, RCC_POS(S));
        if (*memo && (*memo)->ty->rec->complete) {
            RCC_Scp *o = (*memo)->sc;
            if (id.y) RCC_xbindlocal(S, *memo);
            (*memo)->sc = o;
            while (S->tok.k != '{') RCC_next(S);
            RCC_xskip(S);
            RCC_xattrs(S, a ? a : &b);
            return (*memo)->ty;
        }
    }
    if (!c && fwd && !def && id.y && S->x->c.local && !S->x->c.dep) { /* the same for "struct X;" */
        fmemo = RCC_POS(S);
        d = *RCC_xmemo(S, fmemo);
        if (d) { RCC_Scp *o = d->sc; RCC_xbindlocal(S, d); d->sc = o; return d->ty; }
    }
    if (!c) {
        RCC_Scp *up = S->x->c.sc, *old = up;
        int local = S->x->c.local;
        if (!fwd) { /* struct X *p; declares X in the namespace or block */
            while (up->kind == RCC_S_CLASS) up = up->up;
            if (up->kind == RCC_S_TPARM && !local) while (up->kind != RCC_S_NS) up = up->up;
        }
        n = id.y && !local && up->fsc ? RCC_xentry(S, up->fsc, id.y, 0) : NULL;
        if (n && n->tag) { /* only a friend declaration has named it so far */
            d = n->tag;
            c = RCC_xclsof(d->ty);
            if (!a || !a->isfriend) { n->tag = NULL; RCC_xaddname(S, up, d, id.y); }
            goto known;
        }
        S->x->c.sc = up;
        if (local) S->x->c.sc = RCC_xfnscope(S);
        c = RCC_xnewclass(S, kind, id.y, S->x->c.sc);
        d = c->d;
        d->loc = loc;
        S->x->c.sc = old;
        if (local) d->sc = c->sc->up;
        if (!id.y) RCC_xordinal(S, d);
        if (local) {
            RCC_xdiscr(S, d);
            if (fmemo) *RCC_xmemo(S, fmemo) = d;
            if (id.y) {
                RCC_Scp *o = d->sc;
                RCC_Decl *v = id.y->decl;
                RCC_xbindlocal(S, d);
                d->sc = o;
                if (v && v->scope == S->level && !RCC_xistag(v) && RCC_xvisible(S, v)) RCC_bind(S, id.y, v, 0); /* a variable hides it */
            }
        }
        else if (id.y) {
            d->sc = up;
            if (a && a->isfriend && !def) { /* no lookup finds it before a real declaration */
                if (!up->fsc) up->fsc = RCC_xnewscope(S, RCC_S_NS, NULL, NULL);
                RCC_xaddname(S, up->fsc, d, id.y);
            } else RCC_xaddname(S, up, d, id.y);
        }
    }
known:
    d = c->d;
    if (packed) c->packed = 1;
    if (b.tags) d->tags = b.tags;
    if (b.align > d->align) d->align = b.align;
    if (b.weak || b.hidden) d->hidden |= b.hidden;
    if (S->x->expl && !S->x->c.local) { c->intmpl = 0; if (S->tok.k == ';') c->expl = 1; } /* an explicit specialization is a class like any other */
    if (def) {
        if (c->ty->rec->complete || c->d->building || c->lazy) RCC_xredef(S, loc, RCC_xtystr(S, c->ty));
        c->dflacc = (uint8_t)isclass;
        c->d->start = RCC_POS(S);
        if (a && id.y && !id.qual && !id.ty && !S->x->c.local && !S->x->c.dep && !a->isfriend && c->intmpl && !c->lazy) {
            RCC_Tok *e = RCC_xclassbrace(c->d->start);
            if (e->k == '{' && e[e->len + 1].k == ';') { /* only read when it is needed */
                c->lazy = c->d->start;
                RCC_xseek(S, e + e->len + 1);
                return c->ty;
            }
        }
        if (d->sc && S->x->c.sc != d->sc && d->sc->kind != RCC_S_TPARM && id.qual) { /* struct A::B { ... } */
            RCC_Cx k;
            RCC_Tok *e;
            RCC_xenter(S, &k, d->sc, RCC_POS(S));
            RCC_xclassbody(S, c);
            e = RCC_POS(S);
            RCC_xrestorecx(S, &k);
            RCC_xseek(S, e);
        } else RCC_xclassbody(S, c);
        memset(&b, 0, sizeof b);
        b.align = a ? a->align : 0;
        RCC_xattrs(S, a ? a : &b);
        if (memo) *RCC_xmemo(S, c->d->start) = c->d;
    }
    return c->ty;
}

/* What the user wrote: which special member function is this? */
static void RCC_xclassify(RCC_State *S, RCC_Cls *c, RCC_Decl *d) {
    RCC_Field *p = RCC_xownparms(d);
    RCC_Type *t = p ? p->ty : NULL;
    if (d->sp == RCC_SP_DTOR) { c->dtor = d; c->udtor = 1; return; }
    if (d->sp == RCC_SP_CTOR) {
        c->ctors = 1;
        if (d->tm) return;
        if (!p || p->def) { if (!d->ty->variadic || !p) d->ck = 9; }
        if (p && (!p->next || p->next->def) && t->ref && t->base->uq == c->ty) d->ck = t->ref == 1 ? 10 : 11;
        if (d->ck == 9) c->uctor = 1;
        if (d->ck == 10) c->ucopy = 1;
        if (d->ck == 11) c->umove = 1;
        return;
    }
    if (d->name == S->x->y_asg && !d->tm && p && !p->next) {
        if (t->ref == 2 && t->base->uq == c->ty) { d->ck = 11; d->sp = RCC_SP_MOVEASG; c->umasg = 1; }
        else if (RCC_xnoref(t)->uq == c->ty) { d->ck = 10; d->sp = RCC_SP_COPYASG; c->ucasg = 1; }
    }
}

/* The virtual function of c or its bases that d overrides. */
static RCC_Decl *RCC_xoverridden(RCC_Cls *c, const RCC_Decl *d) {
    int i;
    RCC_Decl *r;
    for (i = 0; i < c->nown; i++) {
        r = c->own[i];
        if (d->sp == RCC_SP_DTOR ? r->sp == RCC_SP_DTOR : r->name == d->name && r->sp != RCC_SP_DTOR && RCC_xsamesig(r->ty, d->ty, 1) && (d->sp != RCC_SP_CONV || r->ty->base == d->ty->base)) return r;
    }
    for (i = 0; i < c->nbase; i++) if (RCC_xclsof(c->base[i].ty)->dyn && (r = RCC_xoverridden(RCC_xclsof(c->base[i].ty), d)) != NULL) return r;
    return NULL;
}

static void RCC_xaddvirtual(RCC_State *S, RCC_Cls *c, RCC_Decl *d) {
    int i;
    RCC_Decl *o = NULL;
    for (i = 0; i < c->nbase && !o; i++) if (RCC_xclsof(c->base[i].ty)->dyn) o = RCC_xoverridden(RCC_xclsof(c->base[i].ty), d);
    if (o) {
        if (o->final_) RCC_error(S, d->loc, "'%s' overrides a final function", RCC_xdeclstr(S, d));
        if (d->contok) RCC_error(S, d->loc, "contracts on a virtual function");
        if (!d->implicit && (o->imm ? !d->imm : d->imm && !S->x->nrefl)) RCC_error(S, d->loc, "'%s' overrides a function that is%s 'consteval'", RCC_xdeclstr(S, d), o->imm ? "" : " not");
        d->virt = 1;
    } else if (d->ovr) RCC_error(S, d->loc, "'%s' does not override anything", RCC_xdeclstr(S, d));
    if (!d->virt) return;
    c->dyn = 1;
    RCC_GROW(S, c->own, c->nown, c->cown);
    c->own[c->nown++] = d;
}

static RCC_Field *RCC_xaddfield(RCC_State *S, RCC_Cls *c, RCC_Sym *name, RCC_Type *t, uint32_t loc) {
    RCC_Field *f = RCC_alloc(S, &S->perm, sizeof *f);
    f->name = name;
    f->ty = t;
    f->bitw = -1;
    f->loc = loc;
    if (!c->lastfld) c->lastfld = &c->ty->rec->fields;
    *c->lastfld = f;
    c->lastfld = &f->next;
    return f;
}

static RCC_Decl *RCC_xfielddecl(RCC_State *S, RCC_Cls *c, RCC_Field *f, RCC_Decl *in) {
    RCC_Decl *d = RCC_xnewdecl(S, RCC_D_FIELD, f->name, f->ty);
    RCC_Name *n = RCC_xentry(S, c->sc, f->name, 0);
    if (n && ((n->d && n->d->kind != RCC_D_TYPEDEF) || (n->fn && RCC_xnameless(S, d)))) {
        if (!RCC_xnameless(S, d)) RCC_error(S, f->loc, "'%s' is already a member", f->name->name);
        d->twice = 1;
    }
    d->sc = c->sc;
    d->fld = f;
    d->alt = in;
    d->loc = f->loc;
    RCC_xaddname(S, c->sc, d, f->name);
    return d;
}

/* Makes the members of an anonymous union members of the class around it. */
static void RCC_xanonymous(RCC_State *S, RCC_Cls *c, RCC_Cls *u, RCC_Decl *in) {
    RCC_Field *f;
    for (f = u->ty->rec->fields; f; f = f->next) {
        if (f->name) { RCC_Decl *d = RCC_xfielddecl(S, c, f, in); d->implicit = 1; }
        else if (RCC_xisclass(f->ty) && !f->isbase) {
            RCC_Decl *d = RCC_xnewdecl(S, RCC_D_FIELD, NULL, f->ty);
            d->sc = u->sc;
            d->fld = f;
            d->alt = in;
            RCC_xanonymous(S, c, RCC_xclsof(f->ty), d);
        }
    }
}

static void RCC_xstaticmember(RCC_State *S, RCC_Cls *c, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d;
    RCC_Type *t = a->cexpr ? RCC_xqual(S, dc->ty, RCC_CONST) : dc->ty;
    d = RCC_xnewdecl(S, RCC_D_VAR, dc->id.y, t);
    d->sc = c->sc;
    d->loc = dc->loc;
    d->inclass = 1;
    d->align = a->align;
    d->tls = a->tls;
    d->linkc = 0;
    d->cexpr = a->cexpr;
    d->imm = a->imm;
    { RCC_Scp *s; for (s = c->sc; s; s = s->up) if (s->anon || s->infn) d->is_static = 1; }
    RCC_xaddname(S, c->sc, d, dc->id.y);
    if (a->cexpr || a->is_inline) { d->inlvar = 1; d->defined |= 1; }
    if (S->tok.k == '=' || S->tok.k == '{' || S->tok.k == '(') { d->btok = d->start = RCC_POS(S); RCC_xskipinit(S); }
}

/* A comparison operator of c: does c need an implicit ==? */
static void RCC_xnotecmp(RCC_State *S, RCC_Cls *c, RCC_Decl *d) {
    if (S->std < 2020 || !d->name) return;
    if (d->name == RCC_xopname(S, RCC_T_EQ)) c->haseq = 1;
    if (d->ck == RCC_CK_CMP) { d->is_inline = d->cexpr = 1; if (d->name == RCC_xopname(S, RCC_T_CMP3)) c->cmp3 = d; }
}

static RCC_Decl *RCC_xfriend(RCC_State *S, RCC_Cls *c, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d;
    RCC_Scp *ns = c->sc, *hide;
    if (!dc->id.y) RCC_error(S, dc->loc, "expected the name of a friend");
    RCC_xaddfriend(S, c, dc->id.qual ? dc->id.sc : NULL, dc->id.y, NULL);
    if (dc->id.qual) { RCC_xfnrest(S, RCC_xnewdecl(S, RCC_D_FUNC, NULL, dc->ty)); return NULL; } /* only access */
    while (ns->kind != RCC_S_NS) ns = ns->up;
    if (dc->id.hasargs) return NULL;
    d = RCC_xdeclfn(S, ns, dc, a, 0);
    if (d->implicit == 2) {
        hide = c->sc->fsc;
        if (!hide) { hide = c->sc->fsc = RCC_xnewscope(S, RCC_S_NS, ns, NULL); }
        RCC_xaddname(S, hide, d, d->name);
        if (!ns->fsc) ns->fsc = RCC_xnewscope(S, RCC_S_NS, NULL, NULL);
        RCC_xaddname(S, ns->fsc, d, d->name);
    }
    if (S->tok.k == '{' || S->tok.k == RCC_K_try) {
        d->ns = c->sc;
        d->is_inline = 1;
        d->parms = dc->parms;
        d->elems = dc->packs;
        d->nelem = dc->npacks;
    }
    RCC_xfnrest(S, d);
    RCC_xnotecmp(S, c, d);
    return d;
}

static int RCC_xmethod(RCC_State *S, RCC_Cls *c, RCC_Dcl *dc, RCC_Decl *a) {
    RCC_Decl *d = RCC_xdeclfn(S, c->sc, dc, a, 1);
    int body;
    d->ovr = dc->ovr;
    d->final_ = dc->final_;
    d->virt = a->virt;
    if (a->virt && a->cexpr) RCC_XSINCE(dc->loc, 2020, "a virtual 'constexpr' function");
    d->linkc = 0;
    if (a->is_static && dc->id.y == S->x->y_call) RCC_XSINCE(dc->loc, 2023, "a static 'operator()'");
    if (a->expl && dc->id.sp == RCC_SP_CONV) RCC_XSINCE(dc->loc, 2011, "'explicit' on a conversion function");
    RCC_xclassify(S, c, d);
    if (d->reqtok) { RCC_XSINCE(d->loc, 2020, "a requires-clause"); c->hasreq = 1; }
    body = RCC_xfnrest(S, d);
    RCC_xnotecmp(S, c, d);
    d->inclass = (d->defined & 1) != 0;
    if (d->inclass) d->is_inline = 1;
    if (d->cexpr && d->sp == RCC_SP_CTOR) c->constexprctor = 1;
    RCC_xaddvirtual(S, c, d);
    return body;
}

static int RCC_xaccdecl(RCC_Tok *p) { /* A::x; */
    int q = 0;
    for (;; p++) {
        if (p->k == RCC_T_ID && p[1].k == '<') { p = RCC_xangle(p + 1); if (!p) return 0; p--; }
        else if (p->k != RCC_T_ID) return 0;
        if (p[1].k != RCC_T_SCOPE) return q && p[1].k == ';';
        q = 1;
        p++;
        if (p[1].k == RCC_K_operator) { while (p->k != ';' && p->k != '{' && p->k != RCC_T_EOF && !(p->k == '(' && p[1].k != ')')) p++; return p->k == ';'; }
    }
}

/* friend A, B..., C; The current token is the first type. Returns 0 if this is something else. */
static int RCC_xfriendlist(RCC_State *S, RCC_Cls *c) {
    RCC_Tok *p = RCC_POS(S), *e = RCC_xelemend(S, p), *q;
    RCC_Decl a;
    int i, n, old = S->x->c.pidx;
    if (e->k != ',' && !(e->k == ';' && e[-1].k == RCC_T_ELLIPSIS)) return 0;
    for (q = p; q < e; q++) if (q->k == '(' && q[-1].k != RCC_K_decltype) return 0; else if (q->k == '(') q += q->len;
    RCC_XSINCE(p->loc, 2026, "more than one type in a friend declaration");
    S->x->c.noacc = 1;
    do {
        p = RCC_POS(S);
        n = RCC_xexpand(S, &e);
        for (i = 0; i < (n < 0 ? 1 : n); i++) {
            if (n >= 0) { RCC_xseek(S, p); S->x->c.pidx = i; }
            memset(&a, 0, sizeof a);
            a.isfriend = 1;
            RCC_xfriendtype(S, c, RCC_xdeclspec(S, &a));
        }
        if (n >= 0) { S->x->c.pidx = old; RCC_xseek(S, e); }
        RCC_accept(S, RCC_T_ELLIPSIS);
    } while (RCC_accept(S, ','));
    S->x->c.noacc = 0;
    RCC_expect(S, ';');
    return 1;
}

static void RCC_xmember(RCC_State *S, RCC_Cls *c, int *acc) {
    RCC_Decl a, b;
    RCC_Dcl dc;
    RCC_Type *base;
    int k = S->tok.k, first = 1;
    RCC_Tok *st = RCC_POS(S);
    switch (k) {
    case ';': RCC_next(S); return;
    case RCC_K_public: case RCC_K_private: case RCC_K_protected:
        *acc = k == RCC_K_public ? 0 : k == RCC_K_protected ? 2 : 1;
        RCC_next(S);
        RCC_expect(S, ':');
        return;
    case RCC_K__Static_assert: RCC_xstaticassert(S); return;
    case RCC_K_consteval: if (RCC_LA(S, 1) == '{') { RCC_xevalblock(S); return; } break;
    case RCC_K_using: RCC_xusing(S); return;
    case RCC_K_template: RCC_xtemplate(S); return;
    case RCC_K___extension__: RCC_next(S); return;
    }
    if (k == RCC_T_ID && RCC_xaccdecl(st)) { /* like "using A::x;" */
        RCC_xuntil(S, S->tok.loc, 2003, 1, "a declaration of access without 'using'");
        RCC_xusingname(S);
        RCC_expect(S, ';');
        return;
    }
    memset(&a, 0, sizeof a);
    RCC_xattrs(S, &a);
    if (S->tok.k == RCC_K_friend) { /* friend class X; friend X; */
        RCC_Tok *p = RCC_POS(S) + 1;
        a.isfriend = 1;
        RCC_xseek(S, p);
        if (RCC_xfriendlist(S, c)) return;
        RCC_xseek(S, p - 1);
        if (p->k == RCC_K_class || p->k == RCC_K_struct || p->k == RCC_K_union) {
            for (; p->k != ';' && p->k != '(' && p->k != '{'; p++) {}
            if (p->k == ';') { RCC_next(S); S->x->c.noacc = 1; RCC_xfriendtype(S, c, RCC_xclassspec(S, &a)); S->x->c.noacc = 0; RCC_expect(S, ';'); return; }
        }
    }
    if (a.isfriend) S->x->c.noacc = 1;
    { uint32_t loc = S->tok.loc; base = RCC_xdeclspec(S, &a); if (S->tok.k == ';' && a.isfriend) RCC_xfriendtype(S, c, base); S->x->c.noacc = 0; if (S->tok.k == ';' && a.isfriend) RCC_XSINCE(loc, 2011, "a friend type without 'class'"); }
    if (S->tok.k == ';') {
        RCC_Cls *u = base ? RCC_xclsof(base) : NULL;
        if (u && !u->d->name && u->ty->rec->complete && !a.isfriend) { /* an anonymous union */
            RCC_Field *f = RCC_xaddfield(S, c, NULL, base, S->tok.loc);
            RCC_Decl *d = RCC_xnewdecl(S, RCC_D_FIELD, NULL, base);
            f->acc = (uint8_t)*acc;
            d->sc = c->sc;
            d->fld = f;
            RCC_xanonymous(S, c, u, d);
        }
        RCC_next(S);
        return;
    }
    for (;; first = 0) {
        b = a;
        if (S->tok.k == ':') { memset(&dc, 0, sizeof dc); dc.ty = base; dc.loc = S->tok.loc; }
        else RCC_xdeclarator(S, base, &dc, &b);
        RCC_xattrs(S, &b);
        if (b.vecsize) { dc.ty = RCC_xvecof(S, dc.ty, b.vecsize, dc.loc); b.vecsize = 0; }
        if (dc.nauto && first) { RCC_xabbrev(S, st); return; }
        if (dc.id.sp == 200) { RCC_xguide(S, &dc, &b, NULL); return; }
        if (b.kind >= 100) RCC_xtypedefs(S, &dc, &b);
        else if (dc.ty->kind == RCC_FUNC && !dc.ty->dep) {
            if (!dc.isfn) { RCC_Field **pf = &dc.parms, *p, *q; for (p = dc.ty->params; p; p = p->next) { q = RCC_alloc(S, &S->perm, sizeof *q); *q = *p; q->next = NULL; q->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, q->ty); *pf = q; pf = &q->next; } }
            if (b.isfriend) { RCC_xfriend(S, c, &dc, &b); if (S->tok.k != ';' && S->tok.k != ',') return; }
            else if (RCC_xmethod(S, c, &dc, &b) && first) return;
        } else if (b.isfriend) {
        } else if (b.is_static) {
            RCC_xstaticmember(S, c, &dc, &b);
        } else {
            RCC_Field *f;
            if (dc.ty->kind == RCC_VOID || dc.ty->xk == RCC_XK_AUTO) RCC_error(S, dc.loc, "member '%s' has an invalid type", dc.id.y ? dc.id.y->name : "");
            if (RCC_xisclass(dc.ty) && !RCC_xcomplete(S, dc.ty)) RCC_error(S, dc.loc, "'%s' is incomplete", RCC_xtystr(S, dc.ty));
            if (dc.ty->kind == RCC_ARRAY) { RCC_Type *e = dc.ty; while (e->kind == RCC_ARRAY) e = e->base; if (RCC_xisclass(e) && !RCC_xcomplete(S, e)) RCC_error(S, dc.loc, "'%s' is incomplete", RCC_xtystr(S, e)); }
            f = RCC_xaddfield(S, c, dc.id.y, dc.ty, dc.loc);
            f->acc = (uint8_t)*acc;
            f->mut = b.mut;
            f->nua = b.nua;
            if (b.align > (f->ty->dep ? 1 : RCC_alignof(S, f->ty))) { if (b.align > c->d->align) c->d->align = b.align; f->npack = b.align; }
            if (f->name) RCC_xfielddecl(S, c, f, NULL);
            if (S->tok.k == ':' ) {
                int64_t w;
                RCC_next(S);
                w = RCC_xconstexpr(S);
                if (w < 0 || w > 1 << 28 || (!w && f->name)) RCC_error(S, dc.loc, "invalid width of bit-field");
                if (!f->ty->dep && w > RCC_sizeof(S, f->ty) * 8) { /* the rest is padding; aligned like the largest type that fits */
                    int64_t n = (w + 7) / 8, z = RCC_sizeof(S, f->ty);
                    int al = n >= 8 ? 8 : n >= 4 ? 4 : n >= 2 ? 2 : 1;
                    f->npack = al;
                    if (al > c->d->align) c->d->align = al;
                    f = RCC_xaddfield(S, c, NULL, RCC_xarray(S, S->x->t_char, n - z, NULL), dc.loc);
                } else f->bitw = (int)w;
            }
            if (S->tok.k == '=' || S->tok.k == '{') RCC_XSINCE(S->tok.loc, f->bitw >= 0 ? 2020 : 2011, "an initializer for a member");
            if (S->tok.k == '=' || S->tok.k == '{') { f->def = RCC_POS(S); c->hasnsdmi = 1; RCC_xskipinit(S); }
        }
        if (!RCC_accept(S, ',')) break;
    }
    RCC_expect(S, ';');
}

static void RCC_xaddbase(RCC_State *S, RCC_Cls *c, int virt, int acc, uint32_t loc) {
    RCC_Id id;
    RCC_Cls *b;
    RCC_Base *v;
    int i;
    RCC_Tok *st = RCC_POS(S);
    if (S->tok.k == RCC_K_typename) RCC_next(S);
    if (!RCC_xid(S, &id, RCC_ID_TYPENAME, NULL, NULL) || (!id.ty && !id.dep)) RCC_error(S, loc, "expected a base class");
    if (id.dep) RCC_error(S, loc, "base class depends on a template parameter");
    id.ty = id.ty->uq;
    b = RCC_xclsof(id.ty);
    if (!b) RCC_error(S, loc, "'%s' is not a class", RCC_xtystr(S, id.ty));
    if (!RCC_xcomplete(S, id.ty)) RCC_error(S, loc, "base class '%s' is incomplete", RCC_xtystr(S, id.ty));
    if (b->final) RCC_error(S, loc, "'%s' is final", RCC_xtystr(S, id.ty));
    for (i = 0; i < c->nbase; i++) if (c->base[i].ty == id.ty) RCC_error(S, loc, "'%s' is a base twice", RCC_xtystr(S, id.ty));
    v = RCC_alloc(S, &S->perm, (size_t)(c->nbase + 1) * sizeof *v);
    if (c->nbase) memcpy(v, c->base, (size_t)c->nbase * sizeof *v);
    c->base = v;
    v += c->nbase++;
    v->ty = id.ty;
    for (; st < RCC_POS(S); st++) { RCC_Decl *d = st->k == RCC_T_ID ? RCC_xlocal(S, st->u.id) : NULL; if (d && d->tmplt) v->dep = 1; }
    v->virt = (uint8_t)virt;
    v->acc = (uint8_t)acc;
    if (acc || b->nonpub) c->nonpub = 1;
    v->f = RCC_xaddfield(S, c, NULL, id.ty, loc);
    v->f->isbase = 1;
}

/* From after the name to the closing brace. */
static void RCC_xclassbody(RCC_State *S, RCC_Cls *c) {
    int acc, dflt = c->dflacc;
    uint8_t noacc = S->x->c.noacc, defer = S->x->c.defer;
    RCC_Scp *old = S->x->c.sc;
    uint8_t local = S->x->c.local;
    RCC_Node *th = S->x->c.thisn;
    RCC_Type *tt = S->x->c.thisty;
    int un = S->x->c.uneval, expl = S->x->expl;
    c->d->building = 1;
    S->x->expl = 0; /* "template <>" does not extend to the members */
    if (S->tok.k == RCC_T_ID) { RCC_XSINCE(S->tok.loc, 2011, "'final'"); c->final = 1; RCC_next(S); }
    c->sc->up = c->sc->up ? c->sc->up : old;
    if (RCC_accept(S, ':')) {
        int nacc = S->x->nacc;
        S->x->c.defer = 1; /* what follows may use what the bases allow */
        do {
            RCC_Tok *st = RCC_POS(S), *e;
            int n = RCC_xexpand(S, &e), i, o = S->x->c.pidx;
            for (i = 0; i < (n < 0 ? 1 : n); i++) {
                int virt = 0;
                acc = dflt;
                if (n >= 0) { RCC_xseek(S, st); S->x->c.pidx = i; }
                RCC_xattrs(S, NULL);
                for (;; RCC_next(S)) {
                    if (S->tok.k == RCC_K_virtual) virt = 1;
                    else if (S->tok.k == RCC_K_public) acc = 0;
                    else if (S->tok.k == RCC_K_private) acc = 1;
                    else if (S->tok.k == RCC_K_protected) acc = 2;
                    else break;
                }
                RCC_xaddbase(S, c, virt, acc, S->tok.loc);
            }
            if (n >= 0) { S->x->c.pidx = o; RCC_xseek(S, e); }
        } while (RCC_accept(S, ','));
        S->x->c.sc = c->sc;
        RCC_xaccdone(S, NULL, nacc);
    }
    S->x->c.sc = c->sc;
    S->x->c.local = 0;
    S->x->c.uneval = 0;
    S->x->c.noacc = S->x->c.defer = 0;
    S->x->c.thisn = NULL;
    S->x->c.thisty = c->ty;
    S->x->serial++;
    RCC_expect(S, '{');
    acc = dflt;
    while (S->tok.k != '}') {
        if (S->tok.k == RCC_T_EOF) RCC_expect(S, '}');
        c->curacc = acc;
        RCC_xmember(S, c, &acc);
    }
    if (c->cmp3) RCC_ximpliciteq(S, c);
    c->curacc = 0;
    S->x->c.noacc = noacc;
    S->x->c.defer = defer;
    RCC_next(S);
    S->x->c.sc = old;
    S->x->c.local = local;
    S->x->c.thisn = th;
    S->x->c.thisty = tt;
    S->x->c.uneval = (uint8_t)un;
    S->x->expl = expl;
    S->x->serial++;
    { RCC_Decl a; memset(&a, 0, sizeof a); if (RCC_xattrs(S, &a) & RCC_A_PACKED) c->packed = 1; if (a.align > c->d->align) c->d->align = a.align; }
    RCC_xfinish(S, c);
    c->d->building = 0;
    S->x->serial++;
}

static int RCC_xcomplete(RCC_State *S, RCC_Type *t) {
    RCC_Cls *c = RCC_xclsof(t);
    if (!c) return RCC_complete(t);
    if (!c->ty->rec->complete && !c->d->building) {
        if (c->lazy) {
            RCC_Cx k;
            RCC_Soft *soft = S->x->soft;
            S->x->soft = NULL;
            RCC_xenter(S, &k, c->d->sc, c->lazy);
            c->lazy = NULL;
            RCC_xclassbody(S, c);
            RCC_xrestorecx(S, &k);
            S->x->soft = soft;
        } else if (c->d->from && !c->expl) RCC_xinstcls(S, c);
        else if (c->intmpl && c->d->name && c->d->sc && c->d->sc->kind == RCC_S_CLASS) { /* template<class T> struct A<T>::B { ... }; */
            RCC_Scp *s;
            RCC_Tok *ot;
            RCC_Cx k;
            RCC_Soft *soft = S->x->soft;
            const RCC_Oml *o = RCC_xomlfor(S, c->d->sc->cls, c->d->name, 1, &s, &ot, NULL);
            if (o) {
                S->x->soft = NULL;
                RCC_xenter(S, &k, s, ot);
                RCC_xclassspec(S, NULL);
                RCC_xrestorecx(S, &k);
                S->x->soft = soft;
            }
        }
    }
    return c->ty->rec->complete;
}

/* For traits: completes the class behind arrays, if it can be. */
static int RCC_xcompletety(RCC_State *S, RCC_Type *t) {
    while (t->kind == RCC_ARRAY && t->len >= 0) t = t->base;
    if (t->kind == RCC_VOID || (t->kind == RCC_ARRAY && t->len < 0) || t->kind == RCC_FUNC) return 0;
    return RCC_xisclass(t) ? RCC_xcomplete(S, t) : 1;
}

/* ---- layout ---- */

static int RCC_xhit(RCC_Cls *c, RCC_Type *t, int64_t off) { /* another empty object of the same type there? */
    int i;
    for (i = 0; i < c->nemp; i++) if (c->emp[i].ty == t && c->emp[i].off == off) return 1;
    return 0;
}

static void RCC_xaddempty(RCC_State *S, RCC_Cls *c, RCC_Type *t, int64_t off) {
    if (c->nemp >= c->cemp) {
        int cap = c->cemp * 2 + 4;
        void *v = RCC_alloc(S, &S->perm, (size_t)cap * sizeof *c->emp);
        if (c->nemp) memcpy(v, c->emp, (size_t)c->nemp * sizeof *c->emp);
        c->emp = v;
        c->cemp = cap;
    }
    c->emp[c->nemp].ty = t;
    c->emp[c->nemp++].off = off;
}

/* Visits the empty objects inside a t at off: checks (add 0) or records them.
   base: as a base class, that is without virtual bases. */
static int RCC_xempties(RCC_State *S, RCC_Cls *c, RCC_Type *t, int64_t off, int add, int base) {
    RCC_Cls *b;
    int i, n;
    while (t->kind == RCC_ARRAY) t = t->base;
    b = RCC_xclsof(t);
    n = !b ? 0 : base ? b->nempnv : b->nemp;
    for (i = 0; i < n; i++) {
        if (add) RCC_xaddempty(S, c, b->emp[i].ty, off + b->emp[i].off);
        else if (RCC_xhit(c, b->emp[i].ty, off + b->emp[i].off)) return 1;
    }
    return 0;
}

/* Places a base class subobject; returns its offset. */
static int64_t RCC_xplace(RCC_State *S, RCC_Cls *c, RCC_Cls *b) {
    int64_t o;
    int al = c->packed ? 1 : b->nvalign;
    if (b->empty) {
        o = 0;
        if (RCC_xempties(S, c, b->ty, 0, 0, 1)) for (o = RCC_ALIGN(c->dsize, (int64_t)al); RCC_xempties(S, c, b->ty, o, 0, 1); o += al) {}
        if (o + b->ty->rec->size > c->ty->rec->size) c->ty->rec->size = o + b->ty->rec->size;
    } else {
        for (o = RCC_ALIGN(c->dsize, (int64_t)al); RCC_xempties(S, c, b->ty, o, 0, 1); o += al) {}
        c->dsize = o + b->nvsize;
        if (c->dsize > c->ty->rec->size) c->ty->rec->size = c->dsize;
    }
    if (al > c->ty->rec->align) c->ty->rec->align = al;
    RCC_xempties(S, c, b->ty, o, 1, 1);
    return o;
}

/* Collects the virtual bases, in the order of the hierarchy. */
static void RCC_xvbases(RCC_State *S, RCC_Cls *c, RCC_Cls *in) {
    int i, k;
    for (i = 0; i < in->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(in->base[i].ty);
        if (in->base[i].virt) {
            for (k = 0; k < c->nvb && c->vb[k].ty != b->ty; k++) {}
            if (k == c->nvb) {
                RCC_Base *v = RCC_alloc(S, &S->perm, (size_t)(c->nvb + 1) * sizeof *v);
                if (c->nvb) memcpy(v, c->vb, (size_t)c->nvb * sizeof *v);
                c->vb = v;
                v[c->nvb].ty = b->ty;
                v[c->nvb++].off = -1;
            }
        }
        RCC_xvbases(S, c, b);
    }
}

/* The order in which they are constructed: bases before what derives from them. */
static void RCC_xvborder(RCC_Cls *c, RCC_Cls *in, int *v, int *n) {
    int i, k, q;
    for (i = 0; i < in->nbase; i++) {
        RCC_xvborder(c, RCC_xclsof(in->base[i].ty), v, n);
        if (!in->base[i].virt) continue;
        for (k = 0; c->vb[k].ty != in->base[i].ty; k++) {}
        for (q = 0; q < *n && v[q] != k; q++) {}
        if (q == *n) v[(*n)++] = k;
    }
}

static int64_t RCC_xvbof(const RCC_Cls *c, const RCC_Cls *vb) { /* where a virtual base is in a complete c */
    int i;
    for (i = 0; i < c->nvb; i++) if (c->vb[i].ty == vb->ty) return c->vb[i].off;
    return 0;
}

/* Is c a standard-layout class? */
static int RCC_xstdlayout(RCC_Cls *c) {
    RCC_Field *f;
    int i, acc = -1, data = 0;
    if (c->dyn || c->nvb) return 0;
    for (f = c->ty->rec->fields; f; f = f->next) {
        RCC_Type *t = f->ty;
        if (f->isbase) continue;
        while (t->kind == RCC_ARRAY) t = t->base;
        if (t->ref || (acc >= 0 && f->acc != acc) || (RCC_xclsof(t) && !RCC_xstdlayout(RCC_xclsof(t)))) return 0;
        if (acc < 0) for (i = 0; i < c->nbase; i++) if (c->base[i].ty == t->uq) return 0;
        acc = f->acc;
        data = 1;
    }
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (!RCC_xstdlayout(b) || (!b->empty && data)) return 0;
        data |= !b->empty;
    }
    return 1;
}

static int64_t RCC_xcommoninit(RCC_State *S, RCC_Cls *a, RCC_Cls *b, int *all);

/* Are a and b layout-compatible? */
static int RCC_xsamelayout(RCC_State *S, RCC_Type *a, RCC_Type *b) {
    RCC_Cls *c, *d;
    RCC_Field *f, *g;
    int all = 0, n = 0;
    a = RCC_xuq(S, a);
    b = RCC_xuq(S, b);
    if (a == b) return 1;
    if (a->kind == RCC_ARRAY && b->kind == RCC_ARRAY) return a->len == b->len && RCC_xsamelayout(S, a->base, b->base);
    if (a->isenum && b->isenum) return a->kind == b->kind;
    if (!RCC_xisclass(a) || !RCC_xisclass(b) || !RCC_xcomplete(S, a) || !RCC_xcomplete(S, b)) return 0;
    c = RCC_xclsof(a);
    d = RCC_xclsof(b);
    if (c->isunion != d->isunion || !RCC_xstdlayout(c) || !RCC_xstdlayout(d)) return 0;
    if (!c->isunion) { RCC_xcommoninit(S, c, d, &all); return all; }
    for (f = a->rec->fields; f; f = f->next, n++) { /* each member has its like */
        for (g = b->rec->fields; g && (g->bitw != f->bitw || !RCC_xsamelayout(S, f->ty, g->ty)); g = g->next) {}
        if (!g) return 0;
    }
    for (g = b->rec->fields; g; g = g->next) n--;
    return !n;
}

/* The members of a standard-layout class are all in one class. */
static RCC_Field *RCC_xmembers(RCC_Cls *c) {
    RCC_Field *f;
    int i;
    for (;;) {
        for (f = c->ty->rec->fields; f && f->isbase; f = f->next) {}
        for (i = 0; !f && i < c->nbase && RCC_xclsof(c->base[i].ty)->empty; i++) {}
        if (f || i == c->nbase) return f;
        c = RCC_xclsof(c->base[i].ty);
    }
}

/* Is the first member of c, or one of the first ones in unions, a t? */
static int RCC_xfirstis(RCC_State *S, RCC_Cls *c, RCC_Type *t) {
    RCC_Field *f = RCC_xmembers(c);
    for (; f; f = f->next) {
        if (f->name ? RCC_xuq(S, f->ty) == t : RCC_xisclass(f->ty) && RCC_xstdlayout(RCC_xclsof(f->ty)) && RCC_xfirstis(S, RCC_xclsof(f->ty), t)) return 1;
        if (!c->isunion && (f->name || f->bitw < 0)) return 0;
    }
    return 0;
}

/* The size of the common initial sequence of a and b, and whether it is all of both. */
static int64_t RCC_xcommoninit(RCC_State *S, RCC_Cls *a, RCC_Cls *b, int *all) {
    RCC_Field *f = RCC_xmembers(a), *g = RCC_xmembers(b);
    int64_t end = 0;
    for (; f && g; f = f->next, g = g->next) {
        if (f->isbase || g->isbase) break;
        if (f->bitw != g->bitw || f->off != g->off || f->nua || g->nua || !RCC_xsamelayout(S, f->ty, g->ty)) break;
        end = f->off + (f->name || !RCC_xisclass(f->ty) ? 1 : RCC_sizeof(S, f->ty));
    }
    if (all) *all = !f && !g && RCC_sizeof(S, a->ty) == RCC_sizeof(S, b->ty);
    return end;
}

/* Tells apart things in one function that have the same name. */
static void RCC_xdiscr(RCC_State *S, RCC_Decl *d) {
    RCC_Name *n;
    if (!d->name || !S->x->c.infn) return;
    n = RCC_xentry(S, (RCC_Scp *)(void *)S->x->c.infn, d->name, 1); /* not a scope, just a key */
    d->vidx = n->d ? n->d->vidx + 1 : 0;
    n->d = d;
}

static int RCC_xnearlyempty(RCC_Cls *c) {
    int i;
    for (i = 0; i < c->nempnv; i++) if (c->emp[i].off) return 0;
    return c->dyn && c->nvsize == 8;
}

/* The base b was placed at off: so were the virtual bases whose vtable
   pointer it, or a base in it, shares. */
static void RCC_xclaim(RCC_Cls *c, RCC_Cls *b, int64_t off) {
    int i;
    if (b->pvirt) for (i = 0; i < c->nvb; i++) if (c->vb[i].ty == b->pbase->ty && c->vb[i].off < 0) { c->vb[i].off = off; RCC_xclaim(c, b->pbase, off); }
    for (i = 0; i < b->nbase; i++) if (!b->base[i].virt) RCC_xclaim(c, RCC_xclsof(b->base[i].ty), off + b->base[i].off);
}

/* Do some of the bases of in share the vtable pointer of the virtual base b? */
static int RCC_xsharesvp(RCC_Cls *in, const RCC_Cls *b) {
    int i;
    for (i = 0; i < in->nbase; i++) {
        RCC_Cls *o = RCC_xclsof(in->base[i].ty);
        if ((o->pvirt && o->pbase == b) || RCC_xsharesvp(o, b)) return 1;
    }
    return 0;
}

/* Does a t contain pointers to data members? Their null value is not zero. */
static int RCC_xhasmp(const RCC_Type *t) {
    while (t->kind == RCC_ARRAY) t = t->base;
    return t->rec && t->rec->cls ? t->rec->cls->hasmp : t->xk == RCC_XK_MEMPTR && t->kind != RCC_STRUCT;
}

static void RCC_xlayout(RCC_State *S, RCC_Cls *c) {
    RCC_Rec *r = c->ty->rec;
    RCC_Field *f, *fields = r->fields, *bases = NULL, **pf;
    int i, k, pod;
    int64_t save;
    r->align = 1;
    r->size = 0;
    c->empty = !c->dyn && !c->isunion;
    for (f = r->fields; f; f = f->next) if (!f->isbase && f->bitw != 0 && !(f->nua && RCC_xisclass(f->ty) && RCC_xclsof(f->ty)->empty)) c->empty = 0;
    for (i = 0; i < c->nbase; i++) if (!RCC_xclsof(c->base[i].ty)->empty) c->empty = 0;
    RCC_xvbases(S, c, c);
    if (c->dyn) { /* which base shares its vtable pointer? */
        for (i = 0; i < c->nbase && !c->pbase; i++) if (!c->base[i].virt && RCC_xclsof(c->base[i].ty)->dyn) c->pbase = RCC_xclsof(c->base[i].ty);
        if (!c->pbase) {
            RCC_Cls *first = NULL;
            for (i = 0; i < c->nvb; i++) {
                RCC_Cls *b = RCC_xclsof(c->vb[i].ty);
                if (!RCC_xnearlyempty(b)) continue;
                if (!first) first = b;
                if (!RCC_xsharesvp(c, b)) { c->pbase = b; break; }
            }
            if (!c->pbase) c->pbase = first;
            if (c->pbase) c->pvirt = 1;
        }
        if (c->pbase) {
            RCC_Cls *p = c->pbase;
            c->dsize = r->size = p->nvsize;
            r->align = p->nvalign;
            RCC_xempties(S, c, p->ty, 0, 1, 1);
            if (c->pvirt) for (i = 0; i < c->nvb; i++) if (c->vb[i].ty == p->ty) { c->vb[i].off = 0; RCC_xclaim(c, p, 0); }
        } else { c->dsize = r->size = 8; r->align = c->packed ? 1 : S->pack && S->pack < 8 ? S->pack : 8; }
    }
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt) continue;
        if (b == c->pbase && !c->pvirt) c->base[i].off = 0;
        else c->base[i].off = RCC_xplace(S, c, b);
        c->base[i].f->off = c->base[i].off;
        RCC_xclaim(c, b, c->base[i].off);
    }
    /* the members, by the rules of C */
    for (pf = &bases; fields && fields->isbase; fields = fields->next) pf = &fields->next;
    bases = r->fields;
    for (f = fields; f; f = f->next) c->hasmp |= RCC_xhasmp(f->ty);
    for (i = 0; i < c->nbase; i++) c->hasmp |= RCC_xclsof(c->base[i].ty)->hasmp;
    r->fields = fields;
    save = r->size;
    r->size = c->dsize;
    c->laid = 2;
    RCC_layout(S, c->ty, c->packed, 0);
    r->complete = 0;
    c->dsize = r->flex ? r->size : c->dsize;
    if (r->size < save) r->size = save;
    if (r->size < c->dsize) r->size = c->dsize;
    if (r->size < c->mintail) r->size = c->mintail;
    *pf = fields;
    if (bases && bases->isbase) r->fields = bases;
    if (c->d->align > r->align) r->align = c->d->align;
    c->nvsize = c->dsize;
    c->nvalign = r->align;
    c->nempnv = c->nemp;
    for (k = 0; k < 2; k++) for (i = 0; i < c->nvb; i++) if (c->vb[i].off < 0 && (k || !RCC_xsharesvp(c, RCC_xclsof(c->vb[i].ty)))) { c->vb[i].off = RCC_xplace(S, c, RCC_xclsof(c->vb[i].ty)); RCC_xclaim(c, RCC_xclsof(c->vb[i].ty), c->vb[i].off); }
    for (i = 0; i < c->nbase; i++) if (c->base[i].virt) c->base[i].f->off = RCC_xvbof(c, RCC_xclsof(c->base[i].ty));
    if (c->empty || !r->size) { /* every object has an address of its own */
        if (!r->size) r->size = 1;
        if (c->empty) { RCC_xaddempty(S, c, c->ty, 0); c->nempnv = c->nemp; }
    }
    r->size = RCC_ALIGN(r->size, (int64_t)r->align);
    /* the tail of a plain old class is never used for something else */
    pod = !c->nbase && !c->dyn && !c->uprov && !c->ntdtor && !c->hasnsdmi;
    for (f = r->fields; f && pod; f = f->next) if (f->acc) pod = 0;
    for (f = r->fields; f && pod; f = f->next) { RCC_Type *t = f->ty; RCC_Cls *m; while (t->kind == RCC_ARRAY) t = t->base; m = RCC_xclsof(t); if (m && !m->stdlay) pod = 0; if (t->ref) pod = 0; }
    c->stdlay = (uint8_t)pod;
    if (pod) c->nvsize = c->dsize = r->size;
    c->laid = 1;
}

/* Called by RCC_layout for each member and at the end. */
/* Members with [[no_unique_address]]: an empty one takes no room, then the
   result is 1; of others the tail may be used again. */
static int RCC_xoverlap(RCC_State *S, RCC_Type *t, RCC_Field *f, int64_t off, int64_t *size) {
    RCC_Cls *c = t->rec->cls, *m = RCC_xclsof(f->ty);
    int al;
    if (!m || c->laid != 2) return 0;
    if (!m->empty) { *size = m->dsize; return 0; }
    al = RCC_alignof(S, f->ty);
    f->off = 0;
    if (RCC_xempties(S, c, f->ty, 0, 0, 0)) for (f->off = RCC_ALIGN(off, (int64_t)al); RCC_xempties(S, c, f->ty, f->off, 0, 0); f->off += al) {}
    RCC_xempties(S, c, f->ty, f->off, 1, 0);
    if (f->off + RCC_sizeof(S, f->ty) > c->mintail) c->mintail = f->off + RCC_sizeof(S, f->ty);
    if (al > t->rec->align) t->rec->align = al;
    return 1;
}

static int64_t RCC_xplacefield(RCC_State *S, RCC_Type *t, RCC_Field *f, int64_t off, int al) {
    RCC_Cls *c = t->rec->cls;
    if (!c || c->laid != 2) return off;
    if (f->npack > al) off = RCC_ALIGN(off, (int64_t)f->npack);
    while (RCC_xempties(S, c, f->ty, off, 0, 0)) off += al;
    RCC_xempties(S, c, f->ty, off, 1, 0);
    return off;
}

/* ---- virtual functions ---- */

/* Does the function m, called through a slot that promises type to, need its
   result adjusted? Returns the path if so. */
static int RCC_xcovariant(RCC_State *S, RCC_Type *from, RCC_Type *to, RCC_Path *p) {
    if (from == to || from->kind != RCC_PTR || to->kind != RCC_PTR || from->base->uq == to->base->uq) return 0;
    if (!RCC_xisclass(from->base) || !RCC_xisclass(to->base) || !RCC_xbase(S, from->base, to->base, p)) return 0;
    return p->off || p->virt;
}

static void RCC_xslots(RCC_State *S, RCC_Cls *c) {
    int n = 0, i, k;
    RCC_Cls *p = c->pbase;
    if (p) n = p->nvf;
    c->vf = RCC_alloc(S, &S->perm, (size_t)(n + c->nown * 2 + 1) * sizeof *c->vf);
    if (n) memcpy(c->vf, p->vf, (size_t)n * sizeof *c->vf);
    c->nvf = n;
    for (i = 0; i < c->nown; i++) {
        RCC_Decl *d = c->own[i];
        int have = 0;
        RCC_Path w;
        for (k = 0; k < n; k++) {
            RCC_Decl *o = c->vf[k].d;
            if (d->sp == RCC_SP_DTOR ? o->sp != RCC_SP_DTOR : o->sp == RCC_SP_DTOR || o->name != d->name || !RCC_xsamesig(o->ty, d->ty, 1)) continue;
            c->vf[k].d = d;
            if (d->sp == RCC_SP_DTOR || !RCC_xcovariant(S, d->ty->base, c->vf[k].ret, &w)) have = 1;
        }
        if (have) continue;
        c->vf[c->nvf].d = d;
        c->vf[c->nvf].ret = d->ty->base;
        c->vf[c->nvf++].adj = d->sp == RCC_SP_DTOR;
        if (d->sp == RCC_SP_DTOR) { c->vf[c->nvf].d = d; c->vf[c->nvf].ret = d->ty->base; c->vf[c->nvf++].adj = 3; }
    }
}

static int RCC_xvslot(RCC_State *S, RCC_Cls *c, RCC_Decl *d) {
    int i, r = -1;
    RCC_Path w;
    for (i = 0; i < c->nvf; i++) if (c->vf[i].d == d && c->vf[i].adj != 3 && (d->sp == RCC_SP_DTOR || !RCC_xcovariant(S, d->ty->base, c->vf[i].ret, &w))) r = i;
    if (r < 0) RCC_error(S, d->loc, "virtual function without an entry");
    return r;
}

/* Where the offset of a virtual base is stored, relative to the address point. */
typedef struct { const RCC_Cls *vb[256]; int64_t at[256]; int n; int64_t next; const RCC_Decl *seen[512]; int nseen; int64_t val[1024]; } RCC_VOffs;

static int RCC_xcontains(RCC_Cls *l, RCC_Cls *c, int64_t off, const RCC_Cls *x, int64_t xoff) {
    int i;
    if (c == x && off == xoff) return 1;
    for (i = 0; i < c->nbase; i++) { RCC_Cls *b = RCC_xclsof(c->base[i].ty); if (RCC_xcontains(l, b, c->base[i].virt ? RCC_xvbof(l, b) : off + c->base[i].off, x, xoff)) return 1; }
    return 0;
}

/* The function that a call of md on its subobject x really reaches, in an
   object c at off, whose virtual bases are where l puts them. */
static RCC_Decl *RCC_xfinal(RCC_State *S, RCC_Cls *l, RCC_Cls *c, int64_t off, RCC_Decl *md, const RCC_Cls *x, int64_t xoff, int64_t *where) {
    int i;
    RCC_Decl *best = NULL, *d;
    int64_t w;
    if (!RCC_xcontains(l, c, off, x, xoff)) return NULL;
    for (i = 0; i < c->nown; i++) {
        d = c->own[i];
        if (d == md || (md->sp == RCC_SP_DTOR ? d->sp == RCC_SP_DTOR : d->sp != RCC_SP_DTOR && d->name == md->name && RCC_xsamesig(d->ty, md->ty, 1))) { *where = off; return d; }
    }
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        d = b->dyn ? RCC_xfinal(S, l, b, c->base[i].virt ? RCC_xvbof(l, b) : off + c->base[i].off, md, x, xoff, &w) : NULL;
        if (d && (!best || (d != best && RCC_xbase(S, d->sc->cls->ty, best->sc->cls->ty, NULL)))) { best = d; *where = w; }
    }
    return best;
}

static void RCC_xvcalls(RCC_State *S, RCC_VOffs *o, RCC_Cls *l, RCC_Cls *m, int64_t moff, RCC_Cls *c, int64_t off, int64_t voff) {
    int i, k;
    if (c->pbase && !c->pvirt) RCC_xvcalls(S, o, l, m, moff, c->pbase, off, voff);
    for (i = 0; i < c->nown; i++) {
        RCC_Decl *d = c->own[i], *f;
        int64_t w = 0;
        for (k = 0; k < o->nseen; k++) { const RCC_Decl *e = o->seen[k]; if (d->sp == RCC_SP_DTOR ? e->sp == RCC_SP_DTOR : e->sp != RCC_SP_DTOR && e->name == d->name && RCC_xsamesig(e->ty, d->ty, 1)) break; }
        if (k < o->nseen || o->nseen >= 512) continue;
        o->seen[o->nseen++] = d;
        f = RCC_xfinal(S, l, m, moff, d, c, off, &w);
        o->val[-o->next / 8 - 3] = f ? w - voff : 0;
        o->next -= 8;
    }
    for (i = 0; i < c->nbase; i++) if (!c->base[i].virt && RCC_xclsof(c->base[i].ty) != c->pbase && RCC_xclsof(c->base[i].ty)->dyn) RCC_xvcalls(S, o, l, m, moff, RCC_xclsof(c->base[i].ty), off + c->base[i].off, voff);
}

static void RCC_xvbaseoffs(RCC_VOffs *o, RCC_Cls *l, RCC_Cls *c, int64_t off) {
    int i, k;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt) {
            for (k = 0; k < o->n && o->vb[k] != b; k++) {}
            if (k == o->n && o->n < 256) { o->vb[o->n] = b; o->at[o->n++] = o->next; o->val[-o->next / 8 - 3] = RCC_xvbof(l, b) - off; o->next -= 8; }
        }
        RCC_xvbaseoffs(o, l, b, off);
    }
}

/* The offsets in front of the address point of c's vtable. m, moff: the class
   whose functions count; l: the class that places virtual bases. */
static void RCC_xvoffs(RCC_State *S, RCC_VOffs *o, RCC_Cls *l, RCC_Cls *m, int64_t moff, RCC_Cls *c, int virt, int64_t off) {
    if (c->pbase) RCC_xvoffs(S, o, l, m, moff, c->pbase, c->pvirt, off);
    RCC_xvbaseoffs(o, l, c, off);
    if (virt) RCC_xvcalls(S, o, l, m, moff, c, off, off);
}

static int64_t RCC_xvboff(RCC_State *S, RCC_Cls *c, RCC_Cls *vb) {
    int i;
    if (!c->vbo) {
        RCC_VOffs *o = RCC_xrealloc(S, NULL, sizeof *o);
        memset(o, 0, sizeof *o);
        o->next = -24;
        RCC_xvoffs(S, o, c, c, 0, c, 0, 0);
        c->vbo = RCC_alloc(S, &S->perm, (size_t)(c->nvb + 1) * sizeof *c->vbo);
        for (i = 0; i < c->nvb; i++) { int k; for (k = 0; k < o->n; k++) if (o->vb[k]->ty == c->vb[i].ty) c->vbo[i] = o->at[k]; }
        free(o);
    }
    for (i = 0; i < c->nvb; i++) if (c->vb[i].ty == vb->ty) return c->vbo[i];
    return 0;
}

/* ---- vtables ---- */

enum { RCC_VE_NUM, RCC_VE_RTTI, RCC_VE_FN, RCC_VE_TAB };
typedef struct { int kind, variant; int64_t v; RCC_Decl *d; RCC_Type *ret; } RCC_VEnt; /* FN: v adjusts 'this'; TAB: v is an offset in d */
typedef struct { RCC_Cls *c; int64_t off; int at, sec; } RCC_APt; /* address point of a subobject */
typedef struct RCC_VTab { RCC_VEnt *e; int n, cap; RCC_APt *ap; int nap, cap2; } RCC_VTab;


static void RCC_xvent(RCC_State *S, RCC_VTab *t, int kind, int64_t v, RCC_Decl *d, int variant, RCC_Type *ret) {
    if (t->n == t->cap) { int cap = t->cap * 2 + 8; RCC_VEnt *e = RCC_alloc(S, &S->perm, (size_t)cap * sizeof *e); if (t->n) memcpy(e, t->e, (size_t)t->n * sizeof *e); t->e = e; t->cap = cap; }
    t->e[t->n].kind = kind;
    t->e[t->n].v = v;
    t->e[t->n].d = d;
    t->e[t->n].variant = variant;
    t->e[t->n++].ret = ret;
}

static void RCC_xapoint(RCC_State *S, RCC_VTab *t, RCC_Cls *c, int64_t off, int at, int sec) {
    if (t->nap == t->cap2) { int cap = t->cap2 * 2 + 4; RCC_APt *e = RCC_alloc(S, &S->perm, (size_t)cap * sizeof *e); if (t->nap) memcpy(e, t->ap, (size_t)t->nap * sizeof *e); t->ap = e; t->cap2 = cap; }
    t->ap[t->nap].c = c;
    t->ap[t->nap].off = off;
    t->ap[t->nap].at = at;
    t->ap[t->nap++].sec = sec;
}

/* The offset in bytes of the address point for the subobject c at off. */
static int64_t RCC_xapat(RCC_VTab *t, const RCC_Cls *c, int64_t off) {
    int i;
    for (i = 0; i < t->nap; i++) if (t->ap[i].c == c && t->ap[i].off == off) return t->ap[i].at * (int64_t)8;
    return 16;
}



static void RCC_xvtsecond(RCC_State *S, RCC_VB *b, RCC_Cls *c, int morally, int64_t off) {
    int i;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *k = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt || !k->dyn) continue;
        if (b->m != b->l && !morally && !k->nvb) continue; /* construction vtables only cover what differs */
        if (k == c->pbase && !c->pvirt) RCC_xvtsecond(S, b, k, morally, off);
        else RCC_xvtabs(S, b, k, morally, 0, off + c->base[i].off);
    }
}

static void RCC_xvtabs(RCC_State *S, RCC_VB *b, RCC_Cls *c, int morally, int virt, int64_t off) {
    RCC_VOffs *o = NULL;
    RCC_VTab *t = b->t;
    RCC_Cls *p;
    int i, at;
    if (c->nvb || virt) {
        o = RCC_xrealloc(S, NULL, sizeof *o);
        memset(o, 0, sizeof *o);
        o->next = -24;
        RCC_xvoffs(S, o, b->l, b->m, b->moff, c, virt, off);
        for (i = (int)(-o->next / 8) - 4; i >= 0; i--) RCC_xvent(S, t, RCC_VE_NUM, o->val[i], NULL, 0, NULL);
        free(o);
    }
    RCC_xvent(S, t, RCC_VE_NUM, b->moff - off, NULL, 0, NULL);
    RCC_xvent(S, t, RCC_VE_RTTI, 0, NULL, 0, NULL);
    at = t->n;
    for (i = 0; i < c->nvf; i++) {
        int64_t w = off;
        RCC_Decl *d = RCC_xfinal(S, b->l, b->m, b->moff, c->vf[i].d, c->vf[i].d->sc->cls, off, &w);
        if (!d) { /* the function belongs to a primary base that is elsewhere: look by position */
            RCC_Cls *k = c;
            for (; !d && k; k = k->pbase) d = RCC_xfinal(S, b->l, b->m, b->moff, c->vf[i].d, k, off, &w);
            if (!d) { d = c->vf[i].d; w = off; }
        }
        RCC_xvent(S, t, RCC_VE_FN, w - off, d, d->sp == RCC_SP_DTOR ? (int)c->vf[i].adj : 0, c->vf[i].ret);
    }
    for (p = c;;) {
        RCC_xapoint(S, t, p, off, at, 0);
        if (!p->pbase) break;
        if (p->pvirt) { if (RCC_xvbof(b->l, p->pbase) != off) break; if (b->nprim < 64) b->prim[b->nprim++] = p->pbase; }
        p = p->pbase;
    }
    RCC_xvtsecond(S, b, c, morally, off);
}

static void RCC_xvtvirt(RCC_State *S, RCC_VB *b, RCC_Cls *c) {
    int i, k;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *v = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt && v->dyn) {
            for (k = 0; k < b->nprim && b->prim[k] != v; k++) {}
            if (k == b->nprim) {
                for (k = 0; k < b->nseen && b->seen[k] != v; k++) {}
                if (k == b->nseen && k < 64) { b->seen[b->nseen++] = v; RCC_xvtabs(S, b, v, 1, 1, RCC_xvbof(b->l, v)); }
            }
        }
        if (v->nvb) RCC_xvtvirt(S, b, v);
    }
}

/* The vtables of m as they are while m is the part at moff of an l. */
static RCC_VTab *RCC_xbuildvt(RCC_State *S, RCC_Cls *m, int64_t moff, RCC_Cls *l) {
    RCC_VB b;
    if (m == l && m->vtab) return m->vtab;
    memset(&b, 0, sizeof b);
    b.t = RCC_alloc(S, &S->perm, sizeof *b.t);
    b.m = m;
    b.l = l;
    b.moff = moff;
    RCC_xvtabs(S, &b, m, 0, 0, moff);
    RCC_xvtvirt(S, &b, m);
    if (m == l) m->vtab = b.t;
    return b.t;
}

/* A variable or function whose link name is known. */
static RCC_Decl *RCC_xspecial(RCC_State *S, const char *name, int kind, RCC_Type *t, int sp) {
    RCC_Sym *y = RCC_intern(S, name);
    RCC_Name *n = RCC_xentry(S, S->x->abi, y, 1);
    RCC_Decl *d = n->d;
    if (d) return d;
    d = RCC_xnewdecl(S, kind, y, t);
    d->foreign = 0;
    d->sc = S->x->abi;
    d->linkc = 1;
    d->sp = (uint8_t)sp;
    n->d = d;
    return d;
}


static int RCC_xlocaltype(RCC_State *S, const RCC_Type *t) { /* is it unknown to other files? */
    const RCC_Field *p;
    for (; t; t = t->base) {
        if (t->xk == RCC_XK_MEMPTR && RCC_xlocaltype(S, t->cls)) return 1;
        if (t->kind == RCC_FUNC) for (p = t->params; p; p = p->next) if (RCC_xlocaltype(S, p->ty)) return 1;
        if (t->td && (t->isenum || RCC_xisclass(t))) return RCC_xinternal(S, t->td);
    }
    return 0;
}

static int RCC_xlocalargs(RCC_State *S, const RCC_Targ *a, int n) {
    for (; n--; a++) {
        if (a->k == RCC_A_TYPE && RCC_xlocaltype(S, a->ty)) return 1;
        if ((a->k == RCC_A_ADDR || a->k == RCC_A_TMPL) && a->d && RCC_xinternal(S, a->d)) return 1;
        if (a->k == RCC_A_PACK && RCC_xlocalargs(S, a->pack, a->n)) return 1;
    }
    return 0;
}


/* Does this name mean something only in this file? */
static int RCC_xinternal(RCC_State *S, RCC_Decl *d) {
    RCC_Scp *s;
    int r = d->is_static && !(d->sc && d->sc->kind == RCC_S_CLASS);
    if (d->intl) return d->intl == 2;
    d->intl = 1;
    for (s = d->sc; s && !r; s = s->up) {
        if (s->anon) r = 1;
        if (s->kind == RCC_S_CLASS) { r = RCC_xinternal(S, s->cls->d); break; }
        if (s->infn) { r = !RCC_xisweak(S, s->infn) || RCC_xinternal(S, s->infn); break; }
        if (s->ofvar) { r = !RCC_xisweak(S, s->ofvar) || RCC_xinternal(S, s->ofvar); break; }
        if (s->kind == RCC_S_NS && d->ns && d->ns->cls && d->ns->cls->lambda) r = 1; /* nothing gives it a name */
    }
    if (!r && d->targs) r = RCC_xlocalargs(S, d->targs, d->ntargs);
    d->intl = (uint8_t)(1 + r);
    return r;
}

/* May other files contain the same definition? */
/* "extern template": does another file or the library have it? Functions that
   are always inline are in no library, nor are those with "= default" in the class. */
static int RCC_xelsewhere(RCC_State *S, const RCC_Decl *d) {
    if (d->extinst) return d->extinst == 1;
    if (d->foreign && !RCC_xisweak(S, (RCC_Decl *)d)) return 1;
    return d->sc && d->sc->kind == RCC_S_CLASS && d->sc->cls->d->extinst == 1 && !(d->kind == RCC_D_VAR && d->cexpr) && !d->implicit && !(d->dflt && d->inclass) && !d->from && !(d->forced & 1);
}

static int RCC_xisweak(RCC_State *S, RCC_Decl *d) {
    (void)S;
    if (d->weak) return 1;
    if (d->kind == RCC_D_FUNC) return d->is_inline || d->implicit == 1 || (d->from && !d->tmplt) || (d->meth && d->sc->cls->intmpl && !d->tmplt) || (d->stat && d->sc->cls && d->sc->cls->intmpl && !d->tmplt);
    if (d->kind == RCC_D_VAR) return d->inlvar || (d->from && !d->tmplt) || (d->sc && d->sc->kind == RCC_S_CLASS && d->sc->cls->intmpl && !d->tmplt);
    return 1;
}

/* The function whose definition decides which file has the vtable. */
static RCC_Decl *RCC_xkeyfn(RCC_Cls *c) {
    int i;
    for (i = 0; i < c->nown; i++) if (!c->own[i]->pure && !c->own[i]->is_inline && !c->own[i]->implicit) return c->own[i];
    return NULL;
}

/* 0: another file has the vtable and type information; 1: weak; 2: only here */
static int RCC_xvtmode(RCC_State *S, RCC_Cls *c) {
    RCC_Decl *k;
    if (RCC_xinternal(S, c->d)) return 1;
    if (!c->dyn) return 1;
    if (c->d->extinst == 1) return 0;
    if (c->d->foreign && !c->intmpl && RCC_xkeyfn(c) && RCC_xkeyfn(c)->foreign) return 0;
    if (c->intmpl && !c->d->tmplt) return 1;
    k = RCC_xkeyfn(c);
    if (!k) return 1;
    return k->defined & 1 ? 2 : 0;
}

static void RCC_xsetmode(RCC_State *S, RCC_Decl *d, RCC_Cls *c) {
    int m = RCC_xvtmode(S, c);
    if (RCC_xinternal(S, c->d)) d->is_static = 1;
    else if (m == 1 || (m == 2 && S->os == RCC_WINDOWS)) d->weak = 1; /* there, every file with a use may have a copy */
}

static RCC_Decl *RCC_xvtable(RCC_State *S, RCC_Cls *c) {
    if (!c->vt) {
        c->vt = RCC_xspecial(S, RCC_xmangletype(S, "_ZTV", c->ty), RCC_D_VAR, S->t_voidp, RCC_SP_VTABLE);
        c->vt->ns = c->sc;
        RCC_xsetmode(S, c->vt, c);
    }
    return c->vt;
}

static RCC_Decl *RCC_xvtt(RCC_State *S, RCC_Cls *c) {
    if (!c->vtt) {
        c->vtt = RCC_xspecial(S, RCC_xmangletype(S, "_ZTT", c->ty), RCC_D_VAR, S->t_voidp, RCC_SP_VTT);
        c->vtt->ns = c->sc;
        RCC_xsetmode(S, c->vtt, c);
    }
    return c->vtt;
}

/* The vtable of the base c at off during the construction of an l. */
static RCC_Decl *RCC_xconstrvt(RCC_State *S, RCC_Cls *c, int64_t off, RCC_Cls *l) {
    const char *a = RCC_xmangletype(S, "_ZTC", l->ty), *b = RCC_xmangletype(S, "", c->ty);
    RCC_Decl *d = RCC_xspecial(S, RCC_fmt(S, "%s%lld_%s", a, (long long)off, b), RCC_D_VAR, S->t_voidp, RCC_SP_CVTABLE);
    d->ns = c->sc;
    d->val = off;
    d->alt = l->d;
    RCC_xsetmode(S, d, l);
    return d;
}

/* ---- the table of vtables ---- */

typedef struct { RCC_VTab *t; RCC_Cls *l; const RCC_Cls *seen[64]; int nseen; } RCC_VT2;

static int RCC_xonce(const RCC_Cls **v, int *n, const RCC_Cls *c) {
    int i;
    for (i = 0; i < *n; i++) if (v[i] == c) return 0;
    if (*n < 64) v[(*n)++] = c;
    return 1;
}

static void RCC_xvttptr(RCC_State *S, RCC_VT2 *v, RCC_Cls *c, int64_t off, RCC_Cls *m, int64_t moff) {
    RCC_Decl *d = m == v->l ? RCC_xvtable(S, m) : RCC_xconstrvt(S, m, moff, v->l);
    RCC_xvent(S, v->t, RCC_VE_TAB, RCC_xapat(RCC_xbuildvt(S, m, moff, v->l), c, off), d, 0, NULL);
}

static void RCC_xvttsec(RCC_State *S, RCC_VT2 *v, RCC_Cls *c, int64_t off, int morally, RCC_Cls *m, int64_t moff, const RCC_Cls **seen, int *nseen) {
    int i;
    if (!c->nvb && !morally) return;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        int mo = morally, prim = 0;
        int64_t o;
        if (!b->dyn) continue;
        if (c->base[i].virt) { if (!RCC_xonce(seen, nseen, b)) continue; o = RCC_xvbof(v->l, b); mo = 1; }
        else { o = off + c->base[i].off; prim = b == c->pbase && !c->pvirt; }
        if (!prim && (b->nvb || mo)) {
            if (m == v->l) RCC_xapoint(S, v->t, b, o, v->t->n, 2);
            else RCC_xapoint(S, v->t, b, o, v->t->n, 3);
            RCC_xvttptr(S, v, b, o, m, moff);
        }
        RCC_xvttsec(S, v, b, o, mo, m, moff, seen, nseen);
    }
}

static void RCC_xvtt1(RCC_State *S, RCC_VT2 *v, RCC_Cls *c, int64_t off, int top) {
    const RCC_Cls *seen[64];
    int i, n = 0;
    if (!c->nvb) return;
    if (!top) RCC_xapoint(S, v->t, c, off, v->t->n, 1);
    RCC_xvttptr(S, v, c, off, c, off);
    for (i = 0; i < c->nbase; i++) if (!c->base[i].virt) RCC_xvtt1(S, v, RCC_xclsof(c->base[i].ty), off + c->base[i].off, 0);
    RCC_xvttsec(S, v, c, off, 0, c, off, seen, &n);
}

static void RCC_xvtt2(RCC_State *S, RCC_VT2 *v, RCC_Cls *c) {
    int i;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt && RCC_xonce(v->seen, &v->nseen, b)) RCC_xvtt1(S, v, b, RCC_xvbof(v->l, b), 0);
        if (b->nvb) RCC_xvtt2(S, v, b);
    }
}

static RCC_VTab *RCC_xbuildvtt(RCC_State *S, RCC_Cls *c) {
    RCC_VT2 v;
    if (c->vttab) return c->vttab;
    memset(&v, 0, sizeof v);
    v.t = c->vttab = RCC_alloc(S, &S->perm, sizeof *v.t);
    v.l = c;
    RCC_xvtt1(S, &v, c, 0, 1);
    RCC_xvtt2(S, &v, c);
    return v.t;
}

/* The place of a base in the table: sec 1 its own table, 2 its vtable pointer. */
static int64_t RCC_xvttat(RCC_State *S, RCC_Cls *c, const RCC_Cls *b, int64_t off, int sec) {
    RCC_VTab *t = RCC_xbuildvtt(S, c);
    int i;
    for (i = 0; i < t->nap; i++) if (t->ap[i].c == b && t->ap[i].off == off && t->ap[i].sec == sec) return t->ap[i].at * (int64_t)8;
    return 0;
}

/* ---- thunks and variants ---- */

/* Constructors and destructors exist in up to three forms: for a complete
   object, for a base (which leaves out virtual bases), and one that also frees. */
static RCC_Decl *RCC_xvariant(RCC_State *S, RCC_Decl *d, int v) {
    RCC_Decl *k;
    RCC_Cls *c;
    if (d->prim) d = d->prim;
    if (d->sp != RCC_SP_CTOR && d->sp != RCC_SP_DTOR) return d;
    c = d->sc->cls;
    if (v < 2 || (v == 2 && !c->nvb)) return d;
    if (!d->vars) d->vars = RCC_alloc(S, &S->perm, 4 * sizeof *d->vars);
    if (d->vars[v]) return d->vars[v];
    k = d->vars[v] = RCC_alloc(S, &S->perm, sizeof *k);
    *k = *d;
    k->variant = (uint8_t)v;
    k->prim = d;
    k->vars = NULL;
    k->link = k->named = 0;
    k->used = k->inst = 0;
    k->defined &= 3;
    k->asmname = NULL;
    k->cfn = NULL;
    if (v == 2) {
        RCC_Field *th = RCC_alloc(S, &S->perm, sizeof *th), *t = RCC_alloc(S, &S->perm, sizeof *t);
        *th = *d->parms;
        t->ty = S->t_voidp;
        t->bitw = -1;
        t->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, t->ty);
        t->next = th->next;
        th->next = t;
        k->parms = th;
    }
    return k;
}

static RCC_Decl *RCC_xthunk(RCC_State *S, RCC_Decl *d, int64_t adj, RCC_Type *ret) {
    RCC_Path w;
    int cov = d->sp != RCC_SP_DTOR && RCC_xcovariant(S, d->ty->base, ret, &w);
    const char *n = RCC_xmangle(S, d) + 2;
    RCC_Decl *k;
    if (!adj && !cov) return d;
#define RCC_NUM(x) (x) < 0 ? "n" : "", (long long)((x) < 0 ? -(x) : (x))
    if (cov) n = RCC_fmt(S, "_ZTch%s%lld_%c%s%lld_%s", RCC_NUM(adj), w.virt ? 'v' : 'h', RCC_NUM(w.off), n);
    else n = RCC_fmt(S, "_ZTh%s%lld_%s", RCC_NUM(adj), n);
#undef RCC_NUM
    k = RCC_xspecial(S, n, RCC_D_FUNC, d->ty, RCC_SP_THUNK);
    if (!k->alt) {
        k->alt = d;
        k->val = adj;
        k->init = NULL;
        k->ty = d->ty;
        k->parms = d->parms;
        k->ns = d->sc;
        k->under = cov ? ret : NULL;
        if (RCC_xinternal(S, d)) k->is_static = 1; else k->weak = 1;
    }
    return k;
}

/* ---- writing data ---- */

typedef struct { RCC_Buf b; RCC_Rel *r; int nr, cr; } RCC_Out;

static void RCC_xoutnum(RCC_State *S, RCC_Out *o, int64_t v, int size) { RCC_putint(S, &o->b, (uint64_t)v, size); }

static void RCC_xoutsym(RCC_State *S, RCC_Out *o, int sym, int64_t add) {
    RCC_GROW(S, o->r, o->nr, o->cr);
    o->r[o->nr].off = (uint32_t)o->b.n;
    o->r[o->nr].type = RCC_R_ABS64;
    o->r[o->nr].sh = 0;
    o->r[o->nr].sym = sym;
    o->r[o->nr++].add = add;
    RCC_putint(S, &o->b, 0, 8);
}

static void RCC_xoutdecl(RCC_State *S, RCC_Out *o, RCC_Decl *d, int64_t add) {
    RCC_xoutsym(S, o, RCC_link(S, d), add);
    S->lsym[d->link - 1].refd = 1;
    RCC_xneed(S, d);
}

/* Writes the contents of d and frees them. */
static void RCC_xemitout(RCC_State *S, RCC_Decl *d, RCC_Out *o, int sec, int al) {
    RCC_Sec *s = &S->sec[sec];
    RCC_LSym *y;
    size_t at = RCC_ALIGN(s->d.n, (size_t)al);
    int i;
    if (al > s->align) s->align = al;
    if (s->flags & RCC_S_BSS) s->d.n = at + o->b.n;
    else { RCC_padto(S, &s->d, at); RCC_put(S, &s->d, o->b.p, o->b.n); }
    for (i = 0; i < o->nr; i++) RCC_addrel(S, sec, at + o->r[i].off, o->r[i].type, o->r[i].sym, o->r[i].add);
    i = RCC_link(S, d);
    y = &S->lsym[i];
    y->sec = sec;
    y->val = at;
    y->size = o->b.n;
    free(o->b.p);
    free(o->r);
    d->defined |= 5;
}

/* The function that the entry e of a vtable refers to. */
static RCC_Decl *RCC_xventfn(RCC_State *S, const RCC_VEnt *e) {
    if (e->d->pure && !e->d->btok) return RCC_xruntime(S, "__cxa_pure_virtual", "n");
    if (e->d->del) return RCC_xruntime(S, "__cxa_deleted_virtual", "n");
    return RCC_xthunk(S, RCC_xvariant(S, e->d, e->variant), e->v, e->ret);
}

static void RCC_xemitvt(RCC_State *S, RCC_Decl *d, RCC_VTab *t, RCC_Cls *c) {
    RCC_Out o;
    int i;
    memset(&o, 0, sizeof o);
    for (i = 0; i < t->n; i++) {
        RCC_VEnt *e = &t->e[i];
        if (e->kind == RCC_VE_NUM) RCC_xoutnum(S, &o, e->v, 8);
        else if (e->kind == RCC_VE_RTTI) RCC_xoutdecl(S, &o, RCC_xtypeinfo(S, c->ty, 0), 0);
        else if (e->kind == RCC_VE_TAB) RCC_xoutdecl(S, &o, e->d, e->v);
        else RCC_xoutdecl(S, &o, RCC_xventfn(S, e), 0);
    }
    RCC_xemitout(S, d, &o, S->os == RCC_WINDOWS ? RCC_RODATA : RCC_DATA, 8);
}

/* ---- type information ---- */

static int RCC_xlibti(const RCC_Type *t) { /* does the library have it? */
    if (t->kind == RCC_PTR && !t->ref && t->xk != RCC_XK_NULLPTR) { t = t->base; if (t->quals & RCC_VOLATILE) return 0; if (t->kind == RCC_PTR && t->xk != RCC_XK_NULLPTR) return 0; t = t->uq; }
    return (t->kind <= RCC_LDOUBLE && !t->isenum && t->xk != RCC_XK_MEMPTR) || t->xk == RCC_XK_NULLPTR;
}

static RCC_Decl *RCC_xtypeinfo(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Decl *d;
    RCC_Cls *c;
    (void)loc;
    t = t->ref ? t->base->uq : t->uq;
    c = RCC_xclsof(t);
    if (c && c->ti) return c->ti;
    if (c) RCC_xcomplete(S, t);
    d = RCC_xspecial(S, RCC_xmangletype(S, "_ZTI", t), RCC_D_VAR, S->x->t_ti[0] ? S->x->t_ti[0] : S->t_voidp, RCC_SP_TYPEINFO);
    if (S->x->t_ti[0]) d->ty = S->x->t_ti[0];
    if (!d->under) {
        d->under = t;
        if (c) { c->ti = d; if (c->ty->rec->complete) RCC_xsetmode(S, d, c); else d->is_static = 1; }
        else if (RCC_xlocaltype(S, t)) d->is_static = 1;
        else if (!RCC_xlibti(t)) d->weak = 1;
    }
    return d;
}

static int RCC_xrepeats(RCC_Cls *c, const RCC_Cls **np, int *n, const RCC_Cls **vp, int *nv) {
    int i, k, fl = 0;
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (c->base[i].virt) { if (!RCC_xonce(vp, nv, b)) { fl |= 2; continue; } for (k = 0; k < *n; k++) if (np[k] == b) fl |= 1; }
        else { if (!RCC_xonce(np, n, b)) fl |= 1; for (k = 0; k < *nv; k++) if (vp[k] == b) fl |= 1; }
        fl |= RCC_xrepeats(b, np, n, vp, nv);
    }
    return fl;
}

static void RCC_xemitti(RCC_State *S, RCC_Decl *d) {
    RCC_Type *t = d->under;
    RCC_Cls *c = RCC_xclsof(t);
    RCC_Out o, s;
    RCC_Decl *nm;
    const char *vt, *str = RCC_xmangletype(S, "", t);
    int cat = RCC_xcat(t), i;
    memset(&o, 0, sizeof o);
    memset(&s, 0, sizeof s);
    if (RCC_xlibti(t) || (c && c->ty->rec->complete && !RCC_xvtmode(S, c))) return;
    vt = cat == RCC_C_PTR ? "19__pointer_type_info" : cat == RCC_C_ARRAY ? "17__array_type_info" : cat == RCC_C_FUNC ? "20__function_type_info" : cat == RCC_C_ENUM ? "16__enum_type_info"
       : cat == RCC_C_MEMPTR ? "29__pointer_to_member_type_info" : !c->nbase ? "17__class_type_info"
       : c->nbase == 1 && !c->base[0].virt && !c->base[0].acc && !c->base[0].off ? "20__si_class_type_info" : "21__vmi_class_type_info";
    RCC_xoutsym(S, &o, RCC_libsym(S, RCC_fmt(S, "_ZTVN10__cxxabiv1%sE", vt)), 16);
    nm = RCC_xspecial(S, RCC_xmangletype(S, "_ZTS", t), RCC_D_VAR, S->t_voidp, RCC_SP_TYPENAME);
    nm->is_static = d->is_static;
    nm->weak = d->weak;
    if (!(nm->defined & 4)) {
        if (d->is_static) RCC_put(S, &s.b, "*", 1);
        RCC_putz(S, &s.b, str);
        RCC_xemitout(S, nm, &s, RCC_RODATA, 1);
    }
    RCC_xoutsym(S, &o, RCC_link(S, nm), 0);
    if (cat == RCC_C_PTR || cat == RCC_C_MEMPTR) {
        RCC_Type *b = t->base;
        RCC_Cls *k;
        int q = RCC_xcv(b);
        if (b->kind == RCC_FUNC && b->scoped) { q |= 64; b = RCC_xfunc(S, b->base, b->params, b->variadic, b->fq, 0); }
        k = RCC_xclsof(b);
        if (k && !RCC_xcomplete(S, b)) q |= 8;
        if (cat == RCC_C_MEMPTR && !RCC_xcomplete(S, t->cls)) q |= 16;
        RCC_xoutnum(S, &o, q, 8);
        RCC_xoutdecl(S, &o, RCC_xtypeinfo(S, b, 0), 0);
        if (cat == RCC_C_MEMPTR) RCC_xoutdecl(S, &o, RCC_xtypeinfo(S, t->cls, 0), 0);
    } else if (c && c->nbase) {
        if (vt[4] == 's') RCC_xoutdecl(S, &o, RCC_xtypeinfo(S, c->base[0].ty, 0), 0);
        else {
            const RCC_Cls *a[64], *v[64];
            int na = 0, nv = 0;
            RCC_xoutnum(S, &o, RCC_xrepeats(c, a, &na, v, &nv), 4);
            RCC_xoutnum(S, &o, c->nbase, 4);
            for (i = 0; i < c->nbase; i++) {
                RCC_xoutdecl(S, &o, RCC_xtypeinfo(S, c->base[i].ty, 0), 0);
                RCC_xoutnum(S, &o, (c->base[i].virt ? RCC_xvboff(S, c, RCC_xclsof(c->base[i].ty)) : c->base[i].off) * 256 + (c->base[i].virt ? 1 : 0) + (c->base[i].acc ? 0 : 2), 8);
            }
        }
    }
    RCC_xemitout(S, d, &o, S->os == RCC_WINDOWS ? RCC_RODATA : RCC_DATA, 8);
}

/* Emits one of the tables above; called when something refers to it. */
static void RCC_xemittable(RCC_State *S, RCC_Decl *d) {
    RCC_Cls *c = d->ns ? d->ns->cls : NULL;
    if (d->defined & 4) return;
    switch (d->sp) {
    case RCC_SP_VTABLE:
        if (!RCC_xvtmode(S, c)) return;
        RCC_xemitvt(S, d, RCC_xbuildvt(S, c, 0, c), c);
        if (c->nvb && (RCC_xvtmode(S, c) == 2 || c->d->extinst == 2)) RCC_xneed(S, RCC_xvtt(S, c)); /* other files count on it */
        return;
    case RCC_SP_CVTABLE: if (RCC_xvtmode(S, d->alt->ns->cls)) RCC_xemitvt(S, d, RCC_xbuildvt(S, c, d->val, d->alt->ns->cls), c); return;
    case RCC_SP_VTT: if (RCC_xvtmode(S, c)) RCC_xemitvt(S, d, RCC_xbuildvtt(S, c), c); return;
    case RCC_SP_TYPEINFO: RCC_xemitti(S, d); return;
    }
}

/* ---- implicit members ---- */

static RCC_Decl *RCC_xfindck(RCC_State *S, RCC_Cls *c, int asg, int ck) {
    RCC_Name *n = RCC_xentry(S, c->sc, asg ? S->x->y_asg : S->x->y_ctor, 0);
    RCC_Fl *f;
    for (f = n ? n->fn : NULL; f; f = f->next) if (f->d->ck == ck && f->d->sc == c->sc) return f->d;
    return NULL;
}

static RCC_Decl *RCC_ximplicit(RCC_State *S, RCC_Cls *c, int sp, int ck, int del) {
    RCC_Scp *old = S->x->c.sc;
    int lc = S->x->linkc;
    RCC_Dcl dc;
    RCC_Decl a, *d;
    RCC_Field *p;
    int q;
    memset(&dc, 0, sizeof dc);
    memset(&a, 0, sizeof a);
    dc.loc = c->d->loc;
    dc.id.sp = (uint8_t)sp;
    dc.id.y = sp == RCC_SP_CTOR ? S->x->y_ctor : sp == RCC_SP_DTOR ? S->x->y_dtor : S->x->y_asg;
    if (ck >= 10) {
        p = dc.parms = RCC_alloc(S, &S->perm, sizeof *p);
        p->bitw = -1;
        q = RCC_CONST;
        for (p = c->ty->rec->fields; p && q; p = p->next) { /* X(X &) if a part can only be copied like that */
            RCC_Name *e = RCC_xisclass(p->ty) ? RCC_xentry(S, RCC_xclsof(p->ty)->sc, dc.id.y, 0) : NULL;
            RCC_Fl *f = e ? e->fn : NULL;
            int any = 0, con = 0;
            for (; f; f = f->next) if (f->d->ck == 10 && f->d->sc == RCC_xclsof(p->ty)->sc) { RCC_Type *u = RCC_xparms(f->d)->ty; any = 1; con |= !u->ref || (RCC_xcv(u->base) & RCC_CONST); }
            if (any && !con) q = 0;
        }
        p = dc.parms;
        p->ty = ck == 10 ? RCC_xref(S, q ? RCC_xqual(S, c->ty, q) : c->ty, 1) : RCC_xref(S, c->ty, 2);
        p->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, p->ty);
    }
    dc.ty = RCC_xfunc(S, sp == RCC_SP_CTOR || sp == RCC_SP_DTOR ? RCC_VOID_T(S) : RCC_xref(S, c->ty, 1), dc.parms, 0, 0, 0);
    S->x->c.sc = c->sc;
    S->x->linkc = 0;
    d = RCC_xdeclfn(S, c->sc, &dc, &a, 1);
    S->x->c.sc = old;
    S->x->linkc = lc;
    d->implicit = 1;
    d->is_inline = d->cexpr = 1;
    d->defined |= 1;
    d->ck = (uint8_t)ck;
    d->del = (uint8_t)del;
    d->inclass = 1;
    if (sp == RCC_SP_DTOR) c->dtor = d;
    return d;
}

/* Can a member of type t be initialized without arguments? */
static int RCC_xdefaultable(RCC_State *S, const RCC_Cls *in, RCC_Type *t, int isbase) {
    RCC_Soft s;
    volatile int ok = 0;
    while (t->kind == RCC_ARRAY) t = t->base;
    if (!RCC_xisclass(t)) return !(t->ref || t->quals & RCC_CONST);
    if (RCC_xclsof(t)->deldtor) return 0;
    if (!RCC_xentry(S, RCC_xclsof(t)->sc, S->x->y_ctor, 0) && RCC_xclsof(t)->isagg && !RCC_xclsof(t)->nbase) { RCC_Field *f; for (f = t->rec->fields; f; f = f->next) if (!f->def && f->name && !RCC_xdefaultable(S, RCC_xclsof(t), f->ty, 0)) return 0; return 1; }
    if (RCC_TRY(S, s)) {
        const RCC_Decl *d = RCC_xpickctor(S, RCC_xuq(S, t), NULL, RCC_I_DIRECT, 0);
        ok = !d->del && !RCC_xhidden1(in, RCC_xclsof(t), d, isbase);
        RCC_xsoftout(S, &s, 0);
    } else RCC_xsoftout(S, &s, 1);
    return ok;
}

static int RCC_xdeldefault(RCC_State *S, RCC_Cls *c) {
    RCC_Field *f;
    int i;
    for (f = c->ty->rec->fields; f; f = f->next) {
        if (f->def) continue;
        for (i = 0; f->isbase && c->abstract && i < c->nvb && c->vb[i].ty != f->ty; i++) {} /* the class derived from this one makes them */
        if (f->isbase && c->abstract && i < c->nvb) continue;
        if (!f->name && !f->isbase && !RCC_xisclass(f->ty)) continue;
        if (c->isunion && !f->name && !f->isbase) { if (RCC_xdeldefault(S, RCC_xclsof(f->ty))) return 1; continue; }
        if (c->isunion) { RCC_Cls *m = RCC_xclsof(f->ty); if (S->std >= 2026 || !m || !(m->ntdef || m->uctor)) continue; if (c->hasnsdmi) continue; return 1; }
        if (f->ty->quals & RCC_CONST && RCC_xisclass(f->ty) && RCC_xclsof(f->ty)->uctor) continue;
        if (!RCC_xdefaultable(S, c, f->ty, f->isbase)) return 1;
    }
    for (i = 0; !c->abstract && i < c->nvb; i++) if (!RCC_xdefaultable(S, c, c->vb[i].ty, 1)) return 1;
    return 0;
}

static void RCC_xdeclimplicit(RCC_State *S, RCC_Cls *c) {
    RCC_Decl *d;
    int plain = S->std >= 2020 && c->lambda && c->lam && !c->lam->ncap && !c->lam->dflt; /* a closure that can be made and assigned */
    if (c->declimp || !c->ty->rec->complete) return;
    c->declimp = 1;
    if (!c->lambda || plain) {
        if (!c->ctors || (c->inhdef && !RCC_xfindck(S, c, 0, 9))) { d = RCC_ximplicit(S, c, RCC_SP_CTOR, 9, 0); if (c->ty->rec->fields) d->del = (uint8_t)RCC_xdeldefault(S, c); }
        else if ((d = RCC_xfindck(S, c, 0, 9)) != NULL && d->dflt && !d->del && RCC_xdeldefault(S, c)) d->del = 1;
    }
    d = RCC_xfindck(S, c, 0, 10);
    if (!d) RCC_ximplicit(S, c, RCC_SP_CTOR, 10, c->delcopy); else if (d->dflt && c->delcopy) d->del = 1;
    d = RCC_xfindck(S, c, 0, 11);
    if (d) { if (d->dflt && c->delmove) d->del = 1; }
    else if (!c->ucopy && !c->ucasg && !c->umasg && !c->udtor && !c->delmove) RCC_ximplicit(S, c, RCC_SP_CTOR, 11, 0);
    d = RCC_xfindck(S, c, 1, 10);
    if (!d) RCC_ximplicit(S, c, RCC_SP_COPYASG, 10, c->delcasg || (c->lambda && !plain)); else if (d->dflt && c->delcasg) d->del = 1;
    d = RCC_xfindck(S, c, 1, 11);
    if (d) { if (d->dflt && c->delmasg) d->del = 1; }
    else if (!c->ucopy && !c->ucasg && !c->umove && !c->udtor && !c->delmasg && (!c->lambda || plain)) RCC_ximplicit(S, c, RCC_SP_MOVEASG, 11, 0);
    if (!c->dtor) RCC_ximplicit(S, c, RCC_SP_DTOR, 0, c->deldtor); else if (c->dtor->dflt && c->deldtor) c->dtor->del = 1;
}

static int RCC_xuserprov(const RCC_Decl *d) { return d && !(d->dflt && d->inclass) && !d->del && !d->implicit; }

/* Works out what can be known about a class once its body is complete. */
static void RCC_xfinish(RCC_State *S, RCC_Cls *c) {
    RCC_Field *f;
    RCC_Rec *r = c->ty->rec;
    RCC_Decl *cc, *mc, *ca, *ma;
    int i, sc = 0, sm = 0, sca = 0, sma = 0, delcc = 0, delmc = 0, delca = 0, delma = 0, vdtor = 0, priv = 0;
    if (c->hasreq) RCC_xeligible(S, c);
    for (i = 0; i < c->nbase; i++) {
        RCC_Cls *b = RCC_xclsof(c->base[i].ty);
        if (b->dyn || c->base[i].virt) c->dyn = 1;
        if (b->dtor && b->dtor->virt) vdtor = 1;
        if (c->base[i].acc || c->base[i].virt) priv = 1;
        if (b->hasref) c->hasref = 1;
    }
    if (vdtor && !c->dtor) {
        RCC_Decl *d = RCC_ximplicit(S, c, RCC_SP_DTOR, 0, 0);
        RCC_xaddvirtual(S, c, d);
    }
    for (f = r->fields; f; f = f->next) {
        RCC_Type *t = f->ty;
        RCC_Cls *m;
        if (f->bitw >= 0 && !f->name) continue;
        if (f->acc) priv = 1;
        if (t->ref) { c->hasref = 1; delca = delma = 1; if (t->ref == 2) delcc = 1; if (!f->def) c->ntdef = 1; continue; }
        while (t->kind == RCC_ARRAY) t = t->base;
        m = RCC_xclsof(t);
        if (c->isunion && m && (m->ntdef || m->ntcopy || m->ntcasg || m->ntdtor)) RCC_XSINCE(c->d->loc, 2011, "a union member with a constructor, destructor or assignment");
        if (t->quals & RCC_CONST) { if (!m) delca = delma = 1; else if (!f->isbase) { delca |= !m->ucasg; delma = delca; } }
        if (!m) continue;
        sc |= m->ntcopy; sm |= m->ntmove; sca |= m->ntcasg; sma |= m->ntmasg;
        if (S->std < 2026 || !c->isunion) c->ntdef |= m->ntdef;
        c->ntdtor |= m->ntdtor;
        if (m->dtor && RCC_xhidden1(c, m, m->dtor, f->isbase)) c->deldtor = delcc = delmc = 1;
        if (m->ucopy && RCC_xhidden1(c, m, RCC_xfindck(S, m, 0, 10), f->isbase)) delcc = 1;
        if (m->umove ? RCC_xhidden1(c, m, RCC_xfindck(S, m, 0, 11), f->isbase) : m->ucopy && RCC_xhidden1(c, m, RCC_xfindck(S, m, 0, 10), f->isbase)) delmc = 1;
        if (m->ucasg && RCC_xhidden1(c, m, RCC_xfindck(S, m, 1, 10), f->isbase)) delca = 1;
        if (m->umasg ? RCC_xhidden1(c, m, RCC_xfindck(S, m, 1, 11), f->isbase) : m->ucasg && RCC_xhidden1(c, m, RCC_xfindck(S, m, 1, 10), f->isbase)) delma = 1;
        delcc |= m->delcopy | m->deldtor; delmc |= m->delmove | m->deldtor; delca |= m->delcasg; delma |= m->delmasg;
        c->deldtor |= m->deldtor;
        if (c->isunion) { delcc |= m->ntcopy; delmc |= m->ntmove; delca |= m->ntcasg; delma |= m->ntmasg; if (S->std < 2026 || f->def) c->deldtor |= m->ntdtor; }
    }
    if (c->isunion) {
        const RCC_Decl *d = RCC_xfindck(S, c, 0, 9);
        if (S->std >= 2026 && c->ntdtor && (c->ctors ? !d || d->del || RCC_xuserprov(d) : c->hasnsdmi)) c->deldtor = 1; /* who knows which member it makes? */
        c->ntdtor = 0;
        sc = sm = sca = sma = 0;
    }
    if (c->hasnsdmi) c->ntdef = 1;
    if (c->dyn) { sc = sm = sca = sma = 1; c->ntdef = 1; }
    cc = RCC_xfindck(S, c, 0, 10); mc = RCC_xfindck(S, c, 0, 11); ca = RCC_xfindck(S, c, 1, 10); ma = RCC_xfindck(S, c, 1, 11);
    if (RCC_xuserprov(RCC_xfindck(S, c, 0, 9)) || (c->ctors && !RCC_xfindck(S, c, 0, 9))) c->ntdef = 1;
    if (c->dtor && (RCC_xuserprov(c->dtor) || c->dtor->virt)) c->ntdtor = 1;
    if (c->dtor && RCC_xuserprov(c->dtor)) c->deldtor = 0;
    if (c->dtor && c->dtor->del) c->deldtor = c->ntdtor = 1;
    c->vdtor = c->dtor && c->dtor->virt;
    if (c->dyn && RCC_xkeyfn(c)) { RCC_GROW(S, S->x->vts, S->x->nvts, S->x->cvts); S->x->vts[S->x->nvts++] = c; } /* its vtable may have to be here */
    /* copying and moving */
    c->ntcopy = cc && RCC_xuserprov(cc) ? 1 : sc;
    c->delcopy = cc ? cc->del || (cc->dflt && delcc) : delcc || c->umove || c->umasg;
    if (mc && !(mc->dflt && delmc)) { c->ntmove = RCC_xuserprov(mc) ? 1 : sm; c->delmove = mc->del; }
    else if (!mc && !c->ucopy && !c->ucasg && !c->umasg && !c->udtor && !delmc) { c->ntmove = sm; c->delmove = 0; }
    else { c->ntmove = c->ntcopy; c->delmove = c->delcopy; }
    c->ntcasg = ca && RCC_xuserprov(ca) ? 1 : sca;
    c->delcasg = ca ? ca->del || (ca->dflt && delca) : delca || c->umove || c->umasg;
    if (ma && !(ma->dflt && delma)) { c->ntmasg = RCC_xuserprov(ma) ? 1 : sma; c->delmasg = ma->del; }
    else if (!ma && !c->ucopy && !c->ucasg && !c->umove && !c->udtor && !delma) { c->ntmasg = sma; c->delmasg = 0; }
    else { c->ntmasg = c->ntcasg; c->delmasg = c->delcasg; }
    r->byref = c->ntdtor || (c->ntcopy && !c->delcopy) || (c->ntmove && !c->delmove) || (c->delcopy && c->delmove);
    /* an aggregate has no constructors, hidden members or virtual functions */
    c->uprov = (c->ucasg && RCC_xuserprov(ca)) || (c->umasg && RCC_xuserprov(ma));
    { RCC_Name *n = RCC_xentry(S, c->sc, S->x->y_ctor, 0); RCC_Fl *g; for (g = n ? n->fn : NULL; g; g = g->next) if (RCC_xuserprov(g->d)) c->uprov = 1; }
    c->isagg = !priv && !c->dyn && !c->lambda && (S->std >= 2017 || !c->nbase) && (S->std >= 2014 || !c->hasnsdmi);
    if (c->isagg) {
        RCC_Name *n = RCC_xentry(S, c->sc, S->x->y_ctor, 0);
        RCC_Fl *g;
        for (g = n ? n->fn : NULL; g; g = g->next) if (RCC_xuserprov(g->d) || g->d->expl || g->d->inherit || (S->std >= 2020 && !g->d->implicit)) c->isagg = 0;
    }
    if (c->dyn) {
        for (i = 0; i < c->nbase; i++) if (RCC_xclsof(c->base[i].ty)->abstract) c->abstract = 2;
        for (i = 0; i < c->nown; i++) if (c->own[i]->pure) c->abstract = 1;
    }
    S->pack = RCC_POS(S)[-1].fl >> 8; /* #pragma pack, as it was at the closing brace */
    RCC_xlayout(S, c);
    S->pack = 0;
    r->complete = 1;
    if (c->dyn) {
        RCC_xslots(S, c);
        if (c->abstract == 2) { /* are all pure functions of the bases overridden? */
            RCC_VTab *t = RCC_xbuildvt(S, c, 0, c);
            c->abstract = 0;
            for (i = 0; i < t->n; i++) if (t->e[i].kind == RCC_VE_FN && t->e[i].d->pure) c->abstract = 1;
        }
    }
}

/* The destructor of a class, or of the elements of an array of them. */
static RCC_Decl *RCC_xdtorof(RCC_State *S, RCC_Type *t) {
    RCC_Cls *c;
    while (t->kind == RCC_ARRAY) t = t->base;
    c = RCC_xclsof(t);
    if (!c || !RCC_xcomplete(S, t)) return NULL;
    RCC_xdeclimplicit(S, c);
    return c->dtor;
}

/* using Base::Base; */
static void RCC_xinheritctors(RCC_State *S, RCC_Cls *c, RCC_Type *base) {
    RCC_Fl *f;
    for (f = RCC_xctors(S, base); f; f = f->next) {
        RCC_Decl *b = f->d, *d;
        RCC_Field *p, *q, **pf;
        RCC_Fl *g;
        RCC_Name *n;
        if (b->ck >= 10 || (b->ck == 9 && !RCC_xparms(b) && (c->inhdef = 1))) continue;
        n = RCC_xentry(S, c->sc, S->x->y_ctor, 0);
        for (g = n ? n->fn : NULL; g; g = g->next) if (!b->tm && !g->d->tm && RCC_xsamesig(g->d->ty, b->ty, 0)) break;
        if (g) continue;
        d = RCC_alloc(S, &S->perm, sizeof *d);
        *d = *b;
        d->sc = c->sc;
        d->inherit = b;
        d->btok = NULL;
        d->link = 0;
        d->used = d->inst = 0;
        d->vars = NULL;
        d->asmname = NULL;
        d->implicit = 1;
        d->is_inline = 1;
        d->defined = 1;
        d->ck = 0;
        d->intl = 0;
        d->cfn = NULL;
        if (b->tm) { d->tm = RCC_alloc(S, &S->perm, sizeof *d->tm); *d->tm = *b->tm; d->tm->d = d; }
        else {
            pf = &d->parms;
            for (p = b->parms; p; p = p->next) {
                q = RCC_alloc(S, &S->perm, sizeof *q);
                *q = *p;
                q->next = NULL;
                q->d = RCC_newdecl(S, RCC_D_LOCAL, p->name, p->ty);
                if (p == b->parms) q->ty = q->d->ty = RCC_xptr(S, c->ty);
                *pf = q;
                pf = &q->next;
            }
        }
        RCC_xaddname(S, c->sc, d, S->x->y_ctor);
        d->acc = b->acc;
    }
}
