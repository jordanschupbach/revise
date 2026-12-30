/* Coroutines (C++20). A coroutine f becomes three functions:

   f          makes the frame, copies the parameters into it, constructs the
              promise and calls f.actor for the first time
   f.actor    the body, a function of the address of the frame. All its
              variables live in the frame. It begins with a jump to where the
              coroutine was suspended last
   f.destroy  tells f.actor to destroy everything that exists there
   f.drop     ends what f itself has to do with the frame, see below

   When the result of f is made from that of get_return_object() after the first
   call, the promise must still be there, though the coroutine may be over, also
   in another thread. So f and the coroutine both hold on to the frame, and the
   last one destroys it. Otherwise only the coroutine does.

   The frame starts as other compilers have it: the address of f.actor, or null
   at the final suspension point; the address of f.destroy; and the promise. */

struct RCC_Co {
    RCC_Decl *actor, *destroy, *drop;
    RCC_Type *pty, *hty;     /* the promise, and its coroutine_handle */
    int prom, frame, idx, mode, refs; /* slots; frame holds the address of the frame */
    int *res, nres, cres;    /* blocks: where to go on, by number */
    int final;               /* the number of the final suspension point */
    int fin, rel;            /* blocks: the end of the body; lets go of the frame */
    int (*own)[4]; int nown, cown; /* slots and values from calls of await_suspend, which stay out of the frame */
    RCC_Clean *body;         /* the clean-ups that are in force around the body */
    int isfinal, begun;      /* begun: a slot, set when await_resume() of the initial suspension is called */
    int64_t poff, idxoff, modeoff, refsoff, size;
    int64_t *parm;           /* the offsets of the parameters */
};

static int RCC_xhasco(RCC_State *S) { /* is <coroutine> there? */
    RCC_Look l;
    return S->x->std && RCC_xlookin(S, S->x->std, S->x->y_cotraits, &l);
}

/* Does the body of d make it a coroutine? */
static int RCC_xiscoro(RCC_State *S, const RCC_Decl *d) {
    const RCC_Tok *p = d->btok, *e;
    if (S->std < 2020 || !p || p->k != '{' || !RCC_xhasco(S)) return 0;
    for (e = p + p->len, p++; p < e; p++) {
        switch (p->k) {
        case RCC_K_co_await: case RCC_K_co_yield: case RCC_K_co_return: return 1;
        case '[': /* a lambda expression is a function of its own */
            if (p[1].k == '[') { p += p->len; break; } /* an attribute */
            if (p[-1].k == RCC_T_ID || p[-1].k == ')' || p[-1].k == ']' || p[-1].k == RCC_K_operator || p[-1].k == RCC_K_auto) break;
            if ((p[-1].k == '&' || p[-1].k == RCC_T_LAND) && (p[-2].k == RCC_K_auto || p[-2].k == RCC_K_const)) break; /* a structured binding */
            for (p += p->len; p < e && p->k != '{' && p->k != ';'; p++) if (p->k == '(') p += p->len;
            if (p->k == '{') p += p->len;
            break;
        case RCC_K_struct: case RCC_K_class: case RCC_K_union:
            while (p < e && p->k != '{' && p->k != ';' && p->k != '(' && p->k != '=' && p->k != ')' && p->k != ',' && p->k != '>') p++;
            if (p->k == '{') p += p->len;
            break;
        }
    }
    return 0;
}

/* std::name<args...> */
static RCC_Type *RCC_xstdspec(RCC_State *S, RCC_Sym *y, RCC_Targ *v, int n, uint32_t loc) {
    RCC_Look l;
    RCC_Tmpl *tm = NULL;
    RCC_Targ *w;
    RCC_Type *t;
    if (!S->x->std || !RCC_xlookin(S, S->x->std, y, &l) || (tm = RCC_xtemplof(&l)) == NULL) RCC_error(S, loc, "std::%s is not declared; coroutines need #include <coroutine>", y->name);
    w = RCC_alloc(S, &S->perm, (size_t)(tm->np + 1) * sizeof *w);
    if (!RCC_xcanon(S, tm, v, n, w, 0)) RCC_error(S, loc, "std::%s is not as expected", y->name);
    t = RCC_xspecialize(S, tm->d, w, tm->np, loc);
    if (!RCC_xisclass(t) || !RCC_xcomplete(S, t)) RCC_error(S, loc, "'%s' is incomplete", RCC_xtystr(S, t));
    return t;
}

static struct RCC_Co *RCC_xconew(RCC_State *S, RCC_Decl *d) {
    struct RCC_Co *co = RCC_alloc(S, &S->perm, sizeof *co);
    RCC_Targ *v;
    RCC_Field *p;
    RCC_Type *t;
    RCC_Look l;
    RCC_Decl *a;
    const char *name = d->asmname ? d->asmname : RCC_xmangle(S, d);
    int n = 0, i;
    if (d->ty->variadic) RCC_error(S, d->loc, "a coroutine cannot have '...' parameters");
    if (RCC_xhasauto(d->ty->base)) RCC_error(S, d->loc, "the return type of a coroutine cannot be deduced");
    if (d->cexpr && !d->lam) RCC_error(S, d->loc, "a coroutine cannot be constexpr");
    if (d->sp == RCC_SP_CTOR || d->sp == RCC_SP_DTOR || (d->sc == S->x->glob && d->name == S->x->y_main)) RCC_error(S, d->loc, "this function cannot be a coroutine");
    for (p = d->parms; p; p = p->next) n++;
    v = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *v);
    for (i = 0; i <= n; i++) v[i].k = RCC_A_TYPE;
    v[0].ty = d->ty->base;
    for (p = d->parms, i = 1; p; p = p->next, i++) v[i].ty = i == 1 && d->meth ? RCC_xref(S, p->ty->base, d->ty->fq & 8 ? 2 : 1) : p->ty;
    t = RCC_xstdspec(S, S->x->y_cotraits, v, n + 1, d->loc);
    memset(&l, 0, sizeof l);
    RCC_xlookin(S, RCC_xclsof(t)->sc, RCC_intern(S, "promise_type"), &l);
    a = l.d && l.d->kind == RCC_D_TYPEDEF ? l.d : l.tag;
    if (!a || !RCC_xisclass(a->ty)) RCC_error(S, d->loc, "'%s' has no type promise_type, which a coroutine that returns it needs", RCC_xtystr(S, d->ty->base));
    co->pty = a->ty->uq;
    if (!RCC_xcomplete(S, co->pty)) RCC_error(S, d->loc, "'%s' is incomplete", RCC_xtystr(S, co->pty));
    v = RCC_alloc(S, &S->perm, sizeof *v);
    v->k = RCC_A_TYPE;
    v->ty = co->pty;
    co->hty = RCC_xstdspec(S, S->x->y_cohandle, v, 1, d->loc);
    for (i = 0; i < 3; i++) {
        RCC_Field f;
        memset(&f, 0, sizeof f);
        f.ty = S->t_voidp;
        f.bitw = -1;
        a = RCC_xnewdecl(S, RCC_D_FUNC, RCC_intern(S, RCC_fmt(S, "%s.%s", name, i == 2 ? "drop" : i ? "destroy" : "actor")), RCC_xfunc(S, RCC_VOID_T(S), &f, 0, 0, 0));
        a->sc = S->x->abi;
        a->loc = d->loc;
        a->linkc = a->is_static = a->defined = a->noinl = 1;
        a->sp = RCC_SP_CORO;
        a->parms = a->ty->params;
        a->parms->d = RCC_newdecl(S, RCC_D_LOCAL, NULL, S->t_voidp);
        if (!i) { co->actor = a; continue; }
        a->alt = co->actor;
        a->co = co;
        if (i == 1) co->destroy = a; else co->drop = a;
    }
    co->parm = RCC_alloc(S, &S->perm, (size_t)(n + 1) * sizeof *co->parm);
    return co;
}

/* ---- the body ---- */

/* The variable in slot s, as an lvalue. */
static RCC_Node *RCC_xslotlv(RCC_State *S, RCC_Type *t, int s) {
    RCC_Node *n = RCC_slotnode(S, t, s);
    n->sub2 = 1;
    return n;
}

static RCC_Node *RCC_xpromise(RCC_State *S) { return RCC_xslotlv(S, S->x->fn.co->pty, S->x->fn.co->prom); }

/* a.name(args), which must exist */
static RCC_Node *RCC_xcallname(RCC_State *S, RCC_Node *a, const char *name, RCC_Node *args, uint32_t loc) {
    RCC_Node *n = RCC_xisclass(a->ty) && RCC_xcomplete(S, a->ty) ? RCC_xcallmem(S, a, RCC_intern(S, name), args, loc) : NULL;
    RCC_Look l;
    if (!n && RCC_xisclass(a->ty) && RCC_xlookin(S, RCC_xclsof(a->ty)->sc, RCC_intern(S, name), &l) && l.d && (l.d->kind == RCC_D_FIELD || l.d->kind == RCC_D_VAR)) { /* an object to call */
        a = l.d->kind == RCC_D_VAR ? RCC_xuse(S, l.d, loc) : RCC_xfieldof(S, a, l.d, loc);
        if (RCC_xisclass(a->ty)) n = RCC_xcallmem(S, a, S->x->y_call, args, loc);
        else n = RCC_xcallptr(S, RCC_xrval(S, a), a->ty->base, args, loc);
    }
    if (!n) RCC_error(S, loc, "'%s' has no member '%s', which this coroutine needs", RCC_xtystr(S, a->ty), name);
    return n;
}

static int RCC_xhasname(RCC_State *S, RCC_Type *t, const char *name) {
    RCC_Look l;
    return RCC_xlookin(S, RCC_xclsof(t)->sc, RCC_intern(S, name), &l) && (l.fn || l.d);
}

/* co_await n, after await_transform. */
static RCC_Node *RCC_xawaiter(RCC_State *S, RCC_Node *n, uint32_t loc) {
    struct RCC_Co *co = S->x->fn.co;
    RCC_Node *r, *h, *w, *a;
    RCC_Look l;
    int s;
    if (RCC_xoverloadable(n->ty) && (r = RCC_xuserop(S, S->x->y_coawait, n, NULL, 0, loc)) != NULL) n = r;
    if (!RCC_xisclass(n->ty)) RCC_error(S, loc, "a '%s' cannot be awaited", RCC_xtystr(S, n->ty));
    if (!RCC_xvc(n)) n = RCC_xtemp(S, n);
    s = RCC_newslot(S, 8, 8);
#define RCC_AWAITER() RCC_xderef(S, RCC_slotnode(S, RCC_xptr(S, n->ty), s), n->ty, 1)
    w = RCC_node(S, RCC_N_XAWAIT, RCC_VOID_T(S), RCC_xbool(S, RCC_xcallname(S, RCC_AWAITER(), "await_ready", NULL, loc)), NULL);
    w->loc = loc;
    memset(&l, 0, sizeof l);
    RCC_xlookin(S, RCC_xclsof(co->hty)->sc, RCC_intern(S, "from_address"), &l);
    if (!l.fn) RCC_error(S, loc, "std::coroutine_handle is not as expected");
    h = RCC_xcallfn(S, l.fn->d, NULL, RCC_slotnode(S, S->t_voidp, co->frame), loc, 0);
    a = RCC_xcallname(S, RCC_AWAITER(), "await_suspend", h, loc);
    if (RCC_xisclass(a->ty)) a = RCC_xcallname(S, a, "address", NULL, loc); /* a coroutine that goes on instead */
    else if (a->ty->kind != RCC_VOID && a->ty->uq != S->x->t_bool) RCC_error(S, loc, "await_suspend() must return void, bool or a coroutine_handle");
    w->b = a;
    w->sub = (uint8_t)co->isfinal;
    r = RCC_xcallname(S, RCC_AWAITER(), "await_resume", NULL, loc);
    if (!co->nres && !co->body->tr->n) {
        RCC_Node *b = RCC_node(S, RCC_N_ASSIGN, S->x->t_bool, RCC_xslotlv(S, S->x->t_bool, co->begun), RCC_num(S, S->x->t_bool, 1));
        r = RCC_node(S, RCC_N_COMMA, r->ty, b, r);
        co->body->tr->n = 1;
    }
#undef RCC_AWAITER
    r = RCC_node(S, RCC_N_COMMA, r->ty, w, r);
    r = RCC_node(S, RCC_N_XLET, r->ty, RCC_xaddr(S, n, RCC_xptr(S, n->ty)), r);
    r->u.i = s;
    r->loc = loc;
    return r;
}

/* co_await and co_yield at the current token */
static RCC_Node *RCC_xcoexpr(RCC_State *S) {
    uint32_t loc = S->tok.loc;
    int k = S->tok.k;
    struct RCC_Co *co = S->x->fn.co;
    RCC_Node *n;
    RCC_next(S);
    n = k == RCC_K_co_await ? RCC_xcastexpr(S) : S->tok.k == '{' ? RCC_xbraces(S) : RCC_xassign(S);
    if (S->x->c.dep || RCC_xisdep(n)) return RCC_xdepnode(S);
    if (!co || S->x->c.uneval) RCC_error(S, loc, RCC_xhasco(S) ? "'%s' cannot be used here" : "'%s' needs #include <coroutine>", k == RCC_K_co_await ? "co_await" : "co_yield");
    if (k == RCC_K_co_yield) n = RCC_xcallname(S, RCC_xpromise(S), "yield_value", n, loc);
    else if (RCC_xhasname(S, co->pty, "await_transform")) n = RCC_xcallname(S, RCC_xpromise(S), "await_transform", n, loc);
    return RCC_xawaiter(S, n, loc);
}

/* Leaves for another coroutine, whose frame is at v, without coming back. */
static void RCC_xtail(RCC_State *S, int v) {
    RCC_Ins r;
    int t = RCC_load(S, RCC_I64, v, 0, 0);
    memset(&r, 0, sizeof r);
    r.op = RCC_RET;
    r.fl = RCC_TAIL;
    r.b = S->f->narg;
    r.c = 2;
    RCC_newarg(S, v, S->arch == RCC_ARM64 ? 0 : S->os == RCC_WINDOWS ? 1 : 7, RCC_I64, 0);
    RCC_newarg(S, t, S->arch == RCC_ARM64 ? 9 : 0, RCC_I64, 0);
    RCC_use(S, v);
    RCC_use(S, t);
    RCC_raw(S, &r);
    S->cur = 0;
}

/* Suspends the coroutine, unless what it waits for is ready. */
static void RCC_xgenawait(RCC_State *S, RCC_Node *n) {
    struct RCC_Co *co = S->x->fn.co;
    int go = RCC_newblk(S), sus = RCC_newblk(S), res = RCC_newblk(S), out, gone, v, k;
    RCC_Clean *c, *all = S->x->fn.cl;
    int (*own)[4];
    if (!co) RCC_error(S, n->loc, "a coroutine cannot be suspended here"); /* only when tried as a constant */
    RCC_br(S, RCC_xfullexpr(S, n->a), go, sus);
    RCC_start(S, sus);
    RCC_GROW(S, co->res, co->nres, co->cres);
    co->res[co->nres++] = res;
    k = co->nres;
    if (n->sub) co->final = k;
    RCC_store(S, RCC_I32, RCC_slotaddr(S, co->idx), 0, RCC_iconst(S, RCC_I32, k), 0);
    /* from here on another thread may go on with it: leave the frame alone */
    RCC_GROW(S, co->own, co->nown, co->cown);
    own = &co->own[co->nown++];
    (*own)[0] = S->f->nslot;
    (*own)[2] = S->f->nins;
    v = RCC_xfullexpr(S, n->b);
    if (S->cur) {
        if (n->b->ty->kind == RCC_VOID) RCC_retval(S, NULL);
        else if (n->b->ty->uq == S->x->t_bool) {
            out = RCC_newblk(S);
            RCC_br(S, v, out, go);
            RCC_start(S, out);
            RCC_retval(S, NULL);
        } else RCC_xtail(S, v);
    }
    own = &co->own[co->nown - 1];
    (*own)[1] = S->f->nslot;
    (*own)[3] = S->f->nins;
    S->cur = 0;
    RCC_start(S, res);
    gone = RCC_newblk(S);
    RCC_br(S, RCC_load(S, RCC_I32, RCC_slotaddr(S, co->mode), 0, 0), gone, go);
    RCC_start(S, gone); /* it is being destroyed instead */
    for (c = all; c; c = c->up) {
        S->x->fn.cl = c->up;
        RCC_xrunclean(S, c, 1);
    }
    if (S->cur) RCC_jmp(S, co->rel);
    S->x->fn.cl = all;
    RCC_start(S, go);
}

/* co_return, with the value n or without one */
static void RCC_xcoreturn(RCC_State *S, RCC_Node *n, uint32_t loc) {
    struct RCC_Co *co = S->x->fn.co;
    RCC_Node *volatile r = NULL;
    RCC_Soft s;
    if (!co) RCC_error(S, loc, "'co_return' cannot be used here");
    if (n && n->ty->kind != RCC_VOID) {
        RCC_Node *mv = RCC_xleaving(S, n);
        if (mv && S->std >= 2023) n = mv;
        else if (mv) { /* moved, if possible */
            if (RCC_TRY(S, s)) { r = RCC_xcallname(S, RCC_xpromise(S), "return_value", mv, loc); RCC_xsoftout(S, &s, 0); }
            else { RCC_xsoftout(S, &s, 1); r = NULL; }
        }
        RCC_xfullexpr(S, r ? r : RCC_xcallname(S, RCC_xpromise(S), "return_value", n, loc));
    } else {
        if (n) RCC_xfullexpr(S, n);
        RCC_xfullexpr(S, RCC_xcallname(S, RCC_xpromise(S), "return_void", NULL, loc));
    }
    RCC_xunwindto(S, co->body);
    if (S->cur) RCC_jmp(S, co->fin);
    RCC_start(S, RCC_newblk(S));
}

/* The operator delete for a frame: with the size, if there is one with it in the class. */
static RCC_Decl *RCC_xcodelete(RCC_State *S, RCC_Type *t, uint32_t loc) {
    RCC_Decl *d = RCC_xfinddelete(S, S->x->y_delete, t, 0, 0, loc);
    RCC_Look l;
    RCC_Fl *f;
    if (d->sc->cls && RCC_xlookin(S, d->sc, S->x->y_delete, &l))
        for (f = l.fn; f; f = f->next) if (f->d->ty->params->next && f->d->ty->params->next->ty == S->t_size && !f->d->ty->params->next->next) return f->d;
    return d;
}

/* Everything that f.actor does; d is the coroutine. */
static void RCC_xcobody(RCC_State *S, RCC_Decl *d) {
    struct RCC_Co *co = S->x->fn.co;
    RCC_Fn *fn = &S->x->fn;
    RCC_Field *p;
    RCC_Clean *c, *all;
    RCC_Block b;
    RCC_Tok *body = RCC_POS(S);
    RCC_Decl *del;
    int size, dead, last, more;
    co->frame = co->actor->parms->d->slot;
    co->prom = RCC_newslot(S, RCC_sizeof(S, co->pty), RCC_alignof(S, co->pty));
    co->idx = RCC_newslot(S, 4, 4);
    co->mode = RCC_newslot(S, 4, 4);
    co->refs = RCC_newslot(S, 4, 4);
    co->fin = RCC_newblk(S);
    co->rel = RCC_newblk(S);
    for (p = d->parms; p; p = p->next) if (p->d) {
        p->d->vla = 0;
        p->d->slot = RCC_newslot(S, p->ty->ref ? 8 : RCC_sizeof(S, p->ty), p->ty->ref ? 8 : RCC_alignof(S, p->ty));
    }
    all = fn->cl;
    c = co->body = RCC_xtryin(S);
    co->begun = RCC_newslot(S, 1, 1);
    RCC_store(S, RCC_U8, RCC_slotaddr(S, co->begun), 0, RCC_iconst(S, RCC_I32, 0), 0);
    RCC_xfullexpr(S, RCC_xawaiter(S, RCC_xcallname(S, RCC_xpromise(S), "initial_suspend", NULL, d->loc), d->loc));
    b.base = S->nscope;
    RCC_xopen(S, &b, body);
    RCC_xblock(S);
    RCC_xclose(S, &b);
    if (S->cur && RCC_xhasname(S, co->pty, "return_void")) RCC_xfullexpr(S, RCC_xcallname(S, RCC_xpromise(S), "return_void", NULL, d->loc));
    fn->cl = all;
    if (S->cur) RCC_jmp(S, co->fin);
    /* catch (...) { unhandled_exception(); }: what that throws goes to the
       caller, and leaves the coroutine at its final suspension point */
    c->tr->ty = RCC_alloc(S, &S->tmp, sizeof *c->tr->ty);
    c->tr->blk = RCC_alloc(S, &S->tmp, sizeof *c->tr->blk);
    c->tr->blk[0] = RCC_newblk(S);
    c->tr->n = 1;
    RCC_start(S, c->tr->blk[0]);
    if (!fn->excslot) { fn->excslot = RCC_newslot(S, 8, 8); fn->selslot = RCC_newslot(S, 4, 4); }
    RCC_xcallv(S, RCC_xruntime(S, "__cxa_begin_catch", "pp"), RCC_slotnode(S, S->t_voidp, fn->excslot));
    fn->cl = NULL;
    RCC_xpush(S, RCC_CL_CATCH)->slot = fn->excslot;
    { /* what initial_suspend() throws goes to the caller */
        int go = RCC_newblk(S), out = RCC_newblk(S);
        RCC_Clean *at = fn->cl;
        RCC_br(S, RCC_load(S, RCC_U8, RCC_slotaddr(S, co->begun), 0, 0), go, out);
        RCC_start(S, out);
        RCC_store(S, RCC_I32, RCC_slotaddr(S, co->idx), 0, RCC_leaf(S, RCC_ICONST, RCC_I32, -3, 0), 0);
        RCC_store(S, RCC_I32, RCC_slotaddr(S, co->refs), 0, RCC_iconst(S, RCC_I32, 0), 0); /* so f.drop destroys the frame */
        at->up = all;
        RCC_xcallv(S, RCC_xruntime(S, "__cxa_rethrow", "n"), NULL);
        S->cur = 0;
        RCC_start(S, go);
        fn->cl = NULL;
        RCC_xpush(S, RCC_CL_CATCH)->slot = fn->excslot;
    }
    RCC_store(S, RCC_I64, RCC_load(S, RCC_I64, RCC_slotaddr(S, co->frame), 0, 0), 0, RCC_iconst(S, RCC_I64, 0), 0);
    RCC_store(S, RCC_I32, RCC_slotaddr(S, co->idx), 0, RCC_leaf(S, RCC_ICONST, RCC_I32, -2, 0), 0);
    RCC_xfullexpr(S, RCC_xcallname(S, RCC_xpromise(S), "unhandled_exception", NULL, d->loc));
    RCC_xpopclean(S, NULL);
    fn->cl = all;
    if (S->cur) RCC_jmp(S, co->fin);
    RCC_start(S, co->fin);
    RCC_store(S, RCC_I64, RCC_load(S, RCC_I64, RCC_slotaddr(S, co->frame), 0, 0), 0, RCC_iconst(S, RCC_I64, 0), 0);
    co->isfinal = 1;
    RCC_xfullexpr(S, RCC_xawaiter(S, RCC_xcallname(S, RCC_xpromise(S), "final_suspend", NULL, d->loc), d->loc));
    if (S->cur) RCC_jmp(S, co->rel);
    dead = RCC_newblk(S);
    last = RCC_newblk(S);
    more = RCC_newblk(S);
    RCC_start(S, co->rel);
    RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, RCC_load(S, RCC_I32, RCC_slotaddr(S, co->refs), 0, 0), RCC_iconst(S, RCC_I32, 1)), last, more);
    RCC_start(S, more);
    RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, RCC_atom(S, RCC_AT_ADD, RCC_I32, RCC_slotaddr(S, co->refs), RCC_iconst(S, RCC_I32, -1), 0), RCC_iconst(S, RCC_I32, 1)), last, dead);
    RCC_start(S, last); /* destroys the promise, the copies of the parameters and the frame */
    size = RCC_leaf(S, RCC_ICONST, RCC_I64, -1, 0); /* set at the end */
    del = RCC_xcodelete(S, co->pty, d->loc);
    c = RCC_xpush(S, RCC_CL_FREE);
    c->node = RCC_xdelcall(S, del, RCC_slotnode(S, S->t_voidp, co->frame), RCC_xval(S, size, S->t_size), 0, d->loc);
    for (p = d->parms; p; p = p->next) if (p->d && !p->ty->ref) RCC_xpushdtor(S, RCC_adr(RCC_slotaddr(S, p->d->slot), 0), p->ty, 0);
    RCC_xpushdtor(S, RCC_adr(RCC_slotaddr(S, co->prom), 0), co->pty, 0);
    RCC_xpopclean(S, NULL);
    if (S->cur) RCC_jmp(S, dead);
    RCC_start(S, dead);
    RCC_retval(S, NULL);
    RCC_GROW(S, co->res, co->nres + 1, co->cres);
    co->res[co->nres] = last;
    co->res[co->nres + 1] = dead;
}

/* ---- the frame ---- */

/* The end of the entry block: goes to where the coroutine was suspended. Returns
   the block that begins a new one. */
static int RCC_xcoentry(RCC_State *S) {
    struct RCC_Co *co = S->x->fn.co;
    int x = RCC_load(S, RCC_I32, RCC_slotaddr(S, co->idx), 0, 0), n = co->nres + 3, tab = RCC_poolget(S, n), i, first = RCC_newblk(S);
    S->f->pool[tab] = first;
    for (i = 1; i < n; i++) S->f->pool[tab + i] = co->res[i - 1];
    RCC_op(S, RCC_SWITCH, 0, x, 0, 0);
    S->f->blk[S->cur].tab = tab;
    S->f->blk[S->cur].ntab = n;
    S->cur = 0;
    return first;
}

static int64_t RCC_xcoroom(struct RCC_Co *co, int64_t size, int al) {
    int64_t at = RCC_ALIGN(co->size, (int64_t)al);
    co->size = at + size + !size;
    return at;
}

/* Moves everything that must outlast a suspension from the stack to the frame:
   the slots, and the values that are used in another block than their own. */
static void RCC_xcoframe(RCC_State *S, RCC_Decl *d) {
    struct RCC_Co *co = S->x->fn.co;
    RCC_Func *f = S->f;
    RCC_Fn *fn = &S->x->fn;
    int ns = f->nslot, ni = f->nins, nb = f->nblk, b, v, next, i, k, fp, *ops[8];
    int64_t *off = RCC_alloc(S, &S->tmp, (size_t)ns * sizeof *off);  /* of slots; 0: on the stack */
    int64_t *home = RCC_alloc(S, &S->tmp, (size_t)ni * sizeof *home); /* of values */
    struct { int v, slot, to; } *late = RCC_alloc(S, &S->tmp, (size_t)nb * sizeof *late), pend[32]; /* results of a call to save in the block after it */
    char *stay = RCC_alloc(S, &S->tmp, (size_t)(ni + ns) + 1);
    int al = RCC_alignof(S, co->pty), npend;
    RCC_Field *p;
    for (i = 0; i < co->nown; i++) {
        for (k = co->own[i][0]; k < co->own[i][1]; k++) stay[k] = 1;
        for (k = co->own[i][2]; k < co->own[i][3]; k++) stay[ns + k] = 1;
    }
    stay[co->frame] = stay[fn->excslot] = stay[fn->selslot] = 1;
    if (f->hasalloca) RCC_error(S, d->loc, "a coroutine cannot have arrays of variable length");
    co->size = 16;
    off[co->prom] = co->poff = RCC_xcoroom(co, RCC_sizeof(S, co->pty), al > 16 ? al : 16);
    for (i = 1; i < ns; i++) if (!off[i] && !stay[i]) off[i] = RCC_xcoroom(co, f->slot[i].size, f->slot[i].align > 0 ? f->slot[i].align : 1);
    co->idxoff = off[co->idx];
    co->modeoff = off[co->mode];
    co->refsoff = off[co->refs];
    for (p = d->parms, i = 0; p; p = p->next, i++) if (p->d) co->parm[i] = off[p->d->slot];
#define RCC_OPS(q, n) do { int j_; n = 0; if ((q)->a) ops[n++] = &(q)->a; \
        if ((q)->op != RCC_CALL && (q)->op != RCC_RET) { if ((q)->b) ops[n++] = &(q)->b; if ((q)->c) ops[n++] = &(q)->c; } (void)j_; } while (0)
    for (b = f->entry; b; b = f->blk[b].next)
        for (v = f->blk[b].first; v; v = f->ins[v].next) {
            RCC_Ins *q = &f->ins[v];
            int n, cnt = q->op == RCC_CALL || q->op == RCC_RET ? q->c : 0;
            RCC_OPS(q, n);
            for (i = 0; i < n + cnt; i++) {
                int x = i < n ? *ops[i] : f->arg[q->b + i - n].v;
                if (x > 0 && !RCC_isleaf(f->ins[x].op) && f->ins[x].bb != b && !home[x] && !stay[ns + x]) home[x] = RCC_xcoroom(co, f->ins[x].ty == RCC_LD ? 16 : 8, f->ins[x].ty == RCC_LD ? 16 : 8);
            }
        }
    for (b = f->entry; b; b = S->f->blk[b].next) {
        v = f->blk[b].first;
        f->blk[b].first = f->blk[b].last = 0;
        S->cur = b;
        fp = npend = 0;
        if (late[b].v || late[b].slot) pend[npend++] = late[b];
        for (; v; v = next) {
            int n, cnt, op = f->ins[v].op;
            next = f->ins[v].next;
            f->ins[v].next = 0;
            if (op != RCC_PARAM) for (i = 0; i < npend; i++) { /* save what was computed before */
                if (!fp) fp = RCC_load(S, RCC_I64, RCC_slotaddr(S, co->frame), 0, 0);
                if (pend[i].slot) RCC_copy(S, RCC_adr(fp, off[pend[i].to]), RCC_adr(RCC_slotaddr(S, pend[i].slot), 0), f->slot[pend[i].slot].size, 0);
                if (pend[i].v) RCC_store(S, f->ins[pend[i].v].ty, fp, home[pend[i].v], pend[i].v, 0);
            }
            if (op != RCC_PARAM) npend = 0;
            RCC_OPS(&f->ins[v], n);
            cnt = op == RCC_CALL || op == RCC_RET ? f->ins[v].c : 0;
            for (i = 0; i < n + cnt; i++) {
                int x, y = 0, which = 0;
                int *at;
                RCC_OPS(&f->ins[v], n);
                at = i < n ? ops[i] : &f->arg[f->ins[v].b + i - n].v;
                x = *at;
                if (x <= 0) continue;
                if (i < n) which = at == &f->ins[v].a ? 1 : at == &f->ins[v].b ? 2 : 3;
                if (f->ins[x].op == RCC_SLOT ? !off[f->ins[x].a] : !home[x] || f->ins[x].bb == b) continue;
                if (!fp) fp = RCC_load(S, RCC_I64, RCC_slotaddr(S, co->frame), 0, 0);
                if (f->ins[x].op != RCC_SLOT) y = RCC_load(S, f->ins[x].ty, fp, home[x], 0);
                else if (which == 1 && (op == RCC_LOAD || op == RCC_STORE || op == RCC_LEA)) { y = fp; f->ins[v].imm += off[f->ins[x].a] + f->ins[x].imm; }
                else y = RCC_addk(S, fp, off[f->ins[x].a] + f->ins[x].imm);
                f->ins[x].uses--;
                f->ins[y].uses++;
                if (which == 1) f->ins[v].a = y; else if (which == 2) f->ins[v].b = y; else if (which) f->ins[v].c = y; else f->arg[f->ins[v].b + i - n].v = y;
            }
            RCC_append(S, b, v);
            { int hv = v < ni && home[v] ? v : 0, hs = 0, to = 0;
              if (op == RCC_CALL && f->ins[v].imm && off[f->ins[v].imm - 1]) { /* a result in registers */
                  to = (int)f->ins[v].imm - 1;
                  hs = RCC_newslot(S, f->slot[to].size, f->slot[to].align);
                  f->ins[v].imm = hs + 1;
              }
              if (hv || hs) {
                  int s = next && f->ins[next].op == RCC_INVOKE ? f->blk[b].succ[0] : 0;
                  if (!s && npend == 32) RCC_error(S, d->loc, "too many parameters");
                  if (s) { late[s].v = hv; late[s].slot = hs; late[s].to = to; }
                  else { pend[npend].v = hv; pend[npend].slot = hs; pend[npend++].to = to; }
              } }
        }
    }
#undef RCC_OPS
    S->cur = 0;
    co->size = RCC_ALIGN(co->size, (int64_t)16);
    for (i = 1; i < f->nins; i++) if (f->ins[i].op == RCC_ICONST && f->ins[i].a < 0) { f->ins[i].imm = f->ins[i].a == -1 ? co->size : f->ins[i].a == -2 ? co->final : co->nres + 2; f->ins[i].a = 0; }
}

/* ---- the function that is called ---- */

/* The object of type t at offset off of the frame in slot s. */
static RCC_Node *RCC_xinframe(RCC_State *S, int s, int64_t off, RCC_Type *t, int vc) {
    return RCC_xderef(S, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, s), off, RCC_xptr(S, t)), t, vc);
}

static void RCC_xramp(RCC_State *S, RCC_Decl *d, struct RCC_Co *co) {
    RCC_Fn *fn = &S->x->fn;
    RCC_Type *t = d->ty->base;
    RCC_Look l;
    RCC_Field *p;
    RCC_Clean *c, *m;
    RCC_Decl *nw = NULL, *del;
    RCC_Node *n, *args = NULL, **pa = &args, *drop;
    RCC_Pass ret;
    int fs = RCC_newslot(S, 8, 8), i, fails = RCC_xhasname(S, co->pty, "get_return_object_on_allocation_failure"), v;
    uint32_t loc = d->loc;
#define RCC_FP() RCC_load(S, RCC_I64, RCC_slotaddr(S, fs), 0, 0)
    /* the memory: operator new may want the parameters too */
    for (p = d->parms, i = 0; p; p = p->next, i++) if (p->d) {
        *pa = i || !d->meth ? RCC_xuse(S, p->d, loc) : RCC_xderef(S, d->lam ? RCC_xownthis(S) : RCC_xthis(S, loc), p->ty->base, 1);
        pa = &(*pa)->next;
    }
    if (RCC_xlookin(S, RCC_xclsof(co->pty)->sc, S->x->y_new, &l) && l.fn) {
        RCC_CandIn *in;
        int cnt, cap, why;
        n = RCC_num(S, S->t_size, co->size);
        n->next = args;
        in = RCC_xcands(S, l.fn, l.cls, NULL, &cnt, &cap);
        nw = RCC_xbest(S, in, cnt, NULL, 0, n, RCC_xcount(n), 0, loc, &why);
        if (!nw) n->next = NULL;
        if (!nw) nw = RCC_xbest(S, in, cnt, NULL, 0, n, 1, 0, loc, &why);
        if (!nw) RCC_xnomatch(S, why, "operator new", in, cnt, n, loc);
    } else {
        n = RCC_num(S, S->t_size, co->size);
        if (fails) {
            RCC_Look k;
            if (!RCC_xlookin(S, S->x->std, RCC_intern(S, "nothrow"), &k) || !k.d) RCC_error(S, loc, "std::nothrow is not declared; it needs #include <new>");
            n->next = RCC_xuse(S, k.d, loc);
        }
        { int al = 0; nw = RCC_xfindnew(S, S->x->y_new, co->pty, 1, n, &al, loc); }
    }
    v = RCC_gen(S, RCC_xcallfn(S, nw, NULL, n, loc, 0));
    RCC_store(S, RCC_I64, RCC_slotaddr(S, fs), 0, v, 0);
    if (fails) {
        int ok = RCC_newblk(S), bad = RCC_newblk(S);
        RCC_br(S, RCC_bin(S, RCC_NE, RCC_I32, RCC_FP(), RCC_iconst(S, RCC_I64, 0)), ok, bad);
        RCC_start(S, bad);
        memset(&l, 0, sizeof l);
        RCC_xlookin(S, RCC_xclsof(co->pty)->sc, RCC_intern(S, "get_return_object_on_allocation_failure"), &l);
        RCC_xreturn(S, l.fn ? RCC_xcallfn(S, l.fn->d, NULL, NULL, loc, 0) : RCC_xcallmem(S, RCC_xuse(S, l.d, loc), S->x->y_call, NULL, loc), loc);
        S->cur = 0;
        RCC_start(S, ok);
    }
    m = fn->cl;
    if (fn->ehon) {
        del = RCC_xcodelete(S, co->pty, loc);
        c = RCC_xpush(S, RCC_CL_FREE);
        c->ehonly = 1;
        c->node = RCC_xdelcall(S, del, RCC_slotnode(S, S->t_voidp, fs), RCC_num(S, S->t_size, co->size), 0, loc);
    }
    args = NULL;
    pa = &args;
    for (p = d->parms, i = 0; p; p = p->next, i++) if (p->d) { /* the parameters move in */
        RCC_Type *q = p->ty;
        if (i == 0 && d->meth) {
            RCC_store(S, RCC_I64, RCC_FP(), co->parm[i], RCC_gen(S, RCC_xrval(S, RCC_xownthis(S))), 0);
            *pa = RCC_xderef(S, d->lam ? RCC_xownthis(S) : RCC_xthis(S, loc), q->base, 1);
        } else if (q->ref) {
            v = RCC_gen(S, RCC_xaddr(S, RCC_xuse(S, p->d, loc), RCC_xptr(S, q->base)));
            RCC_store(S, RCC_I64, RCC_FP(), co->parm[i], v, 0);
            *pa = RCC_xuse(S, p->d, loc);
        } else {
            n = RCC_xuse(S, p->d, loc);
            n = RCC_xconstruct(S, q->uq, RCC_xderef(S, RCC_xaddr(S, n, NULL), n->ty, 2), RCC_I_DIRECT, loc);
            v = RCC_FP();
            RCC_xgeninto(S, n, RCC_adr(v, co->parm[i]));
            RCC_xpushdtor(S, RCC_adr(RCC_FP(), co->parm[i]), q, 1);
            *pa = RCC_xinframe(S, fs, co->parm[i], q, 1);
        }
        pa = &(*pa)->next;
    }
    /* the promise, constructed from the parameters if it can be */
    n = NULL;
    if (args && RCC_xctors(S, co->pty)) {
        RCC_CandIn in[64];
        RCC_Fl *g;
        int cnt = 0, why;
        for (g = RCC_xctors(S, co->pty); g; g = g->next) if (cnt < 64) { in[cnt].d = g->d; in[cnt].in = NULL; in[cnt++].obj = NULL; }
        if (cnt && RCC_xbest(S, in, cnt, NULL, 0, args, RCC_xcount(args), 0, loc, &why)) n = RCC_xconstruct(S, co->pty, args, RCC_I_DIRECT, loc);
    }
    if (!n) n = RCC_xconstruct(S, co->pty, NULL, RCC_I_DIRECT, loc);
    v = RCC_FP();
    RCC_xgeninto(S, n, RCC_adr(v, co->poff));
    RCC_xpushdtor(S, RCC_adr(RCC_FP(), co->poff), co->pty, 1);
    for (i = 0; i < 2; i++) {
        n = RCC_node(S, RCC_N_VAR, (i ? co->destroy : co->actor)->ty, NULL, NULL);
        n->u.d = i ? co->destroy : co->actor;
        v = RCC_gen(S, RCC_xaddr(S, n, NULL));
        RCC_store(S, RCC_I64, RCC_FP(), i * 8, v, 0);
    }
    RCC_store(S, RCC_I32, RCC_FP(), co->idxoff, RCC_iconst(S, RCC_I32, 0), 0);
    RCC_store(S, RCC_I32, RCC_FP(), co->modeoff, RCC_iconst(S, RCC_I32, 0), 0);
    /* The result comes first. If the first call throws, the frame goes after the
       result, which often owns it: f.destroy does nothing in that case */
    n = RCC_xcallname(S, RCC_xinframe(S, fs, co->poff, co->pty, 1), "get_return_object", NULL, loc);
    RCC_passret(S, t, &ret);
    drop = RCC_node(S, RCC_N_VAR, co->drop->ty, NULL, NULL);
    drop->u.d = co->drop;
    RCC_xneed(S, co->drop);
    drop = RCC_node(S, RCC_N_CALL, RCC_VOID_T(S), drop, RCC_slotnode(S, S->t_voidp, fs));
#define RCC_REFS(n) RCC_store(S, RCC_I32, RCC_FP(), co->refsoff, RCC_iconst(S, RCC_I32, n), 0)
#define RCC_FIRST() RCC_xcallv(S, co->actor, RCC_slotnode(S, S->t_voidp, fs))
#define RCC_ONTHROW() do { fn->cl = m; if (fn->ehon) { c = RCC_xpush(S, RCC_CL_FREE); c->ehonly = 1; \
        c->node = RCC_node(S, RCC_N_COND, RCC_VOID_T(S), RCC_xrval(S, RCC_xinframe(S, fs, co->refsoff, RCC_INT_T(S), 1)), RCC_node(S, RCC_N_CAST, RCC_VOID_T(S), RCC_num(S, RCC_INT_T(S), 0), NULL)); \
        c->node->c = drop; } } while (0)
    if (n->ty->kind == RCC_VOID || t->kind == RCC_VOID) {
        RCC_xfullexpr(S, n);
        RCC_REFS(1);
        RCC_ONTHROW();
        RCC_FIRST();
        if (S->cur) RCC_retval(S, NULL);
    } else if (ret.ref && n->ty->uq == t->uq && !RCC_xvc(n)) { /* in place */
        RCC_xgeninto(S, n, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0), 0));
        RCC_REFS(1);
        RCC_ONTHROW();
        RCC_xpushdtor(S, RCC_adr(RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0), 0), t, 1);
        RCC_FIRST();
        fn->cl = m;
        if (S->cur) RCC_xretmem(S);
    } else {
        RCC_Type *g = RCC_xvc(n) ? RCC_xref(S, n->ty, RCC_xvc(n)) : n->ty->uq;
        int s = RCC_newslot(S, g->ref ? 8 : RCC_ALIGN(RCC_sizeof(S, g), (int64_t)8), g->ref ? 8 : 16);
        if (g->ref) RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_gen(S, RCC_xaddr(S, n, RCC_xptr(S, g->base))), 0);
        else RCC_xgeninto(S, n, RCC_adr(RCC_slotaddr(S, s), 0));
        i = g->ref || RCC_xisclass(g);
        RCC_REFS(i ? 2 : 1);
        if (i) { fn->cl = m; RCC_xpush(S, RCC_CL_FREE)->node = drop; }
        else RCC_ONTHROW();
        if (!g->ref) RCC_xpushdtor(S, RCC_adr(RCC_slotaddr(S, s), 0), g, 0);
        RCC_FIRST();
        if (g->ref) n = RCC_xderef(S, RCC_slotnode(S, RCC_xptr(S, g->base), s), g->base, g->ref);
        else (n = RCC_xslotlv(S, g, s))->sub2 = 2;
        if (S->cur) RCC_xreturn(S, n, loc);
        S->cur = 0;
    }
#undef RCC_FIRST
#undef RCC_ONTHROW
#undef RCC_REFS
#undef RCC_FP
}

/* f.destroy and f.drop */
static void RCC_xcodestroy(RCC_State *S, RCC_Decl *d) {
    int s = d->parms->d->slot;
    if (d == d->co->drop) { /* nothing more if the coroutine still holds on to the frame */
        RCC_Node *p = RCC_xoffset(S, RCC_slotnode(S, S->t_charp, s), d->co->refsoff, RCC_xptr(S, RCC_INT_T(S))), *n = RCC_xderef(S, p, RCC_INT_T(S), 1), *a;
        int go = RCC_newblk(S), out = RCC_newblk(S);
        n = RCC_node(S, RCC_LTS, RCC_INT_T(S), RCC_xrval(S, n), RCC_num(S, RCC_INT_T(S), 2));
        a = RCC_node(S, RCC_N_ATOMIC, RCC_INT_T(S), p, RCC_num(S, RCC_INT_T(S), -1));
        a->sub = RCC_AT_ADD;
        n = RCC_node(S, RCC_N_LOR, RCC_INT_T(S), n, RCC_node(S, RCC_EQ, RCC_INT_T(S), a, RCC_num(S, RCC_INT_T(S), 1)));
        RCC_gencond(S, n, go, out);
        RCC_start(S, go);
        RCC_store(S, RCC_I32, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), d->co->idxoff, RCC_iconst(S, RCC_I32, d->co->nres + 1), 0);
        RCC_xcallv(S, d->alt, RCC_slotnode(S, S->t_voidp, s));
        if (S->cur) RCC_jmp(S, out);
        RCC_start(S, out);
        RCC_retval(S, NULL);
        return;
    }
    RCC_store(S, RCC_I32, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), d->co->modeoff, RCC_iconst(S, RCC_I32, 1), 0);
    RCC_xcallv(S, d->alt, RCC_slotnode(S, S->t_voidp, s));
    if (S->cur) RCC_retval(S, NULL);
}

/* The builtin functions that <coroutine> is made of. */
static RCC_Node *RCC_xcobuiltin(RCC_State *S, const char *n, uint32_t loc) {
    RCC_Node *p, *a, *b;
    RCC_Type *pp = RCC_xptr(S, S->t_voidp);
    int done = !strcmp(n, "coro_done"), destroy = !strcmp(n, "coro_destroy");
    RCC_next(S);
    RCC_next(S);
    p = RCC_xarglist(S, ')');
    if (RCC_xanydep(p)) return RCC_xdepnode(S);
    if (!p) RCC_error(S, loc, "too few arguments");
    a = p->next;
    p->next = NULL;
    p = RCC_node(S, RCC_N_CAST, pp, RCC_xrval(S, p), NULL);
    if (!strcmp(n, "coro_promise")) { /* (address, alignment of the promise, is it the promise's?) */
        int64_t al = 0, from = 0;
        if (!a || !(b = a->next)) RCC_error(S, loc, "too few arguments");
        a->next = NULL;
        if (!RCC_xconstval(S, RCC_xrval(S, a), &al) || !RCC_xconstval(S, RCC_xrval(S, b), &from)) RCC_error(S, loc, "this argument must be constant");
        if (al < 16) al = 16;
        return RCC_xoffset(S, p, from ? -al : al, S->t_voidp);
    }
    if (done) return RCC_node(S, RCC_N_LNOT, S->x->t_bool, RCC_xrval(S, RCC_xderef(S, p, S->t_voidp, 1)), NULL);
    {
        RCC_Type *ft = S->x->t_corofn;
        RCC_Node *q, *l;
        int s = S->f ? RCC_newslot(S, 8, 8) : 0;
        if (!ft) {
            RCC_Field f;
            memset(&f, 0, sizeof f);
            f.ty = S->t_voidp;
            f.bitw = -1;
            ft = S->x->t_corofn = RCC_xfunc(S, RCC_VOID_T(S), &f, 0, 0, 0);
        }
        S->x->c.throws = 1;
        q = RCC_xderef(S, RCC_xoffset(S, RCC_slotnode(S, S->t_charp, s), destroy ? 8 : 0, RCC_xptr(S, RCC_xptr(S, ft))), RCC_xptr(S, ft), 1);
        l = RCC_node(S, RCC_N_XLET, RCC_VOID_T(S), p, RCC_xcallptr(S, RCC_xrval(S, q), ft, RCC_slotnode(S, S->t_voidp, s), loc));
        l->u.i = s;
        return l;
    }
}
