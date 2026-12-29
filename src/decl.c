/* Declarations, initializers, statements and functions. */

static RCC_Type *RCC_declarator(RCC_State *S, RCC_Type *t, RCC_Sym **name, RCC_Decl *attr);
static void RCC_function(RCC_State *S, RCC_Decl *d);

/* ---- attributes ---- */

static int RCC_attrname(const RCC_Sym *y, const char *s) {
    const char *n = y->name;
    size_t l = strlen(s);
    if (!strcmp(n, s)) return 1;
    return n[0] == '_' && n[1] == '_' && !strncmp(n + 2, s, l) && !strcmp(n + 2 + l, "__");
}

/* Skips a balanced group, with the current token at its '('. */
static void RCC_skipparens(RCC_State *S) {
    int d = 0;
    do {
        if (S->tok.k == '(') d++;
        if (S->tok.k == ')') d--;
        if (S->tok.k == RCC_T_EOF) RCC_error(S, S->tok.loc, "unbalanced parentheses");
        RCC_next(S);
    } while (d);
}

enum { RCC_A_PACKED = 1, RCC_A_TRANSPARENT = 2 };
enum { RCC_M_AUTO = 255 }; /* as the mode of a declaration: the type is that of the initializer */

/* One attribute; returns RCC_A_* flags. */
static int RCC_attr1(RCC_State *S, RCC_Decl *a) {
    int fl = 0;
    RCC_Sym *y;
    if (S->tok.k != RCC_T_ID && S->tok.k < RCC_T_KW) RCC_error(S, S->tok.loc, "invalid attribute");
    y = S->tok.u.id;
    RCC_next(S);
    if (RCC_attrname(y, "packed")) {
        fl |= RCC_A_PACKED;
    } else if (RCC_attrname(y, "aligned") || RCC_attrname(y, "align")) {
        int al = 16;
        if (RCC_accept(S, '(')) { al = (int)RCC_constexpr(S); RCC_expect(S, ')'); }
        if (al <= 0 || al & (al - 1)) RCC_error(S, S->tok.loc, "alignment is not a power of two");
        if (a && al > a->align) a->align = al;
    } else if (!a) {
        if (S->tok.k == '(') RCC_skipparens(S);
    } else if (RCC_attrname(y, "section")) {
        RCC_Type *e;
        int64_t n;
        RCC_next(S);
        a->section = RCC_strlit(S, &e, &n);
        a->section = RCC_strn(S, a->section, strlen(a->section));
        RCC_expect(S, ')');
    } else if (RCC_attrname(y, "alias") || RCC_attrname(y, "weakref")) {
        RCC_Type *e;
        const char *s;
        int64_t n;
        RCC_next(S);
        s = RCC_strlit(S, &e, &n);
        s = RCC_strn(S, s, strlen(s));
        if (RCC_attrname(y, "alias")) a->alias = s;
        else { /* another name for something that may be missing */
            a->asmname = S->os == RCC_MACOS ? RCC_fmt(S, "_%s", s) : s;
            a->weak = a->is_extern = 1;
            a->is_static = 0;
        }
        RCC_expect(S, ')');
    } else if (RCC_attrname(y, "cleanup")) {
        RCC_next(S);
        RCC_EXT_CLEANUP(S, a);
        RCC_expect(S, ')');
    } else if (RCC_attrname(y, "mode")) {
        static const char *const modes[] = {"QI", "HI", "SI", "DI", "word", "pointer"};
        int m;
        RCC_next(S);
        for (m = 0; m < 6; m++) if (S->tok.k == RCC_T_ID && RCC_attrname(S->tok.u.id, modes[m])) a->mode = (uint8_t)(m > 3 ? 8 : 1 << m);
        RCC_next(S);
        RCC_expect(S, ')');
    } else if (RCC_attrname(y, "visibility")) {
        RCC_next(S);
        a->hidden = S->tok.len > 1 && S->tok.u.s[1] == 'h';
        RCC_next(S);
        RCC_expect(S, ')');
    } else {
        if (RCC_attrname(y, "weak")) a->weak = 1;
        else if (RCC_attrname(y, "dllexport")) a->dllexport = 1;
        else if (RCC_attrname(y, "dllimport")) a->dllimport = 1;
        else if (RCC_attrname(y, "noreturn")) a->forced |= 2;
        else if (RCC_attrname(y, "noinline")) a->noinl = 1;
        else if (RCC_attrname(y, "always_inline")) a->forced |= 1;
        else if (RCC_attrname(y, "gnu_inline")) a->gnu_inline = 1;
        else if (RCC_attrname(y, "constructor")) a->ctor = 1;
        else if (RCC_attrname(y, "destructor")) a->dtor = 1;
        else if (RCC_attrname(y, "used")) a->defined |= 2;
        RCC_EXT_ATTR(S, y, a)
        if (S->tok.k == '(') RCC_skipparens(S);
    }
    return fl;
}

/* [[...]] */
static int RCC_stdattrs(RCC_State *S, RCC_Decl *a) {
    int fl = 0;
    RCC_since(S, S->tok.loc, 2023, 1998, 1, "an attribute in '[[ ]]'");
    RCC_next(S);
    RCC_next(S);
    while (S->tok.k != ']') {
        RCC_Sym *y = S->tok.u.id;
        if (RCC_accept(S, ',')) continue;
        if (S->tok.k != RCC_T_ID && S->tok.k < RCC_T_KW) RCC_error(S, S->tok.loc, "invalid attribute");
        if (RCC_attrname(y, "noreturn") || !strcmp(y->name, "_Noreturn")) { if (a) a->forced |= 2; }
        RCC_next(S);
        if (RCC_accept(S, ':')) {
            RCC_expect(S, ':');
            if (RCC_attrname(y, "gnu")) { fl |= RCC_attr1(S, a); continue; }
            RCC_next(S);
        }
        if (S->tok.k == '(') RCC_skipparens(S);
    }
    RCC_next(S);
    RCC_expect(S, ']');
    return fl;
}

static int RCC_isstdattr(RCC_State *S) { return S->tok.k == '[' && RCC_peek(S) == '['; }

/* Parses attributes, __declspec and asm labels. a collects what applies to a
   declaration; the result is a set of RCC_A_* flags for struct types. */
static int RCC_attrs(RCC_State *S, RCC_Decl *a) {
    int fl = 0, k;
    for (;;) {
        k = S->tok.k;
        if (k == RCC_K_asm && a) {
            RCC_Type *e;
            int64_t n;
            RCC_next(S);
            RCC_expect(S, '(');
            a->asmname = RCC_strlit(S, &e, &n);
            a->asmname = RCC_strn(S, a->asmname, strlen(a->asmname));
            RCC_expect(S, ')');
            continue;
        }
        if (RCC_isstdattr(S)) { fl |= RCC_stdattrs(S, a); continue; }
        if (k != RCC_K___attribute__ && k != RCC_K___declspec) return fl;
        RCC_next(S);
        RCC_expect(S, '(');
        if (k == RCC_K___attribute__) RCC_expect(S, '(');
        while (S->tok.k != ')') if (!RCC_accept(S, ',')) fl |= RCC_attr1(S, a);
        RCC_expect(S, ')');
        if (k == RCC_K___attribute__) RCC_expect(S, ')');
    }
}

/* ---- declaration specifiers ---- */

static RCC_Type *RCC_declspec(RCC_State *S, RCC_Decl *a);
static void RCC_checkalign(RCC_State *S, const RCC_Decl *a, const RCC_Type *t, int no);

static void RCC_fields(RCC_State *S, RCC_Rec *r, int packed) {
    RCC_Field **pf = &r->fields, *f;
    while (S->tok.k != '}') {
        RCC_Decl a;
        RCC_Type *base, *t;
        RCC_Sym *name;
        uint32_t loc;
        if (S->tok.k == RCC_K__Static_assert) { RCC_localdecl(S); continue; }
        if (RCC_accept(S, ';') || RCC_accept(S, RCC_K___extension__)) continue;
        memset(&a, 0, sizeof a);
        base = RCC_declspec(S, &a);
        for (;;) {
            RCC_Decl b = a;
            int bw = -1, fl;
            name = NULL;
            loc = S->tok.loc;
            t = base;
            if (S->tok.k != ':' && S->tok.k != ';') t = RCC_declarator(S, base, &name, &b);
            if (RCC_accept(S, ':')) {
                bw = (int)RCC_constexpr(S);
                if (!RCC_isint(t) || t->quals & RCC_ATOMIC || bw < 0 || bw > RCC_sizeof(S, t) * 8 || (!bw && name)) RCC_error(S, loc, "invalid bit-field");
            }
            fl = RCC_attrs(S, &b);
            RCC_checkalign(S, &b, t, bw >= 0 ? 1 : 2);
            if (r->flex) RCC_error(S, loc, "flexible array member is not last");
            if (!name && bw < 0 && RCC_isrec(t) && !t->rec->tag) RCC_since(S, loc, 2011, 1998, 1, "an anonymous struct or union");
            if (t->kind == RCC_ARRAY && t->len < 0) RCC_since(S, loc, 1999, 9998, 1, "a flexible array member");
            if (t->vla) RCC_error(S, loc, "variable length array in a structure");
            if (t->kind == RCC_ARRAY && t->len < 0) { r->flex = 1; t = RCC_arrayof(S, t->base, 0); t->oldstyle = 1; }
            if (!RCC_complete(t)) RCC_error(S, loc, "member has an incomplete type");
            if (b.align || (fl | packed) & RCC_A_PACKED) {
                int al = b.align ? b.align : 1;
                if (b.align || fl & RCC_A_PACKED) {
                    RCC_Type *n = RCC_newtype(S, t->kind, NULL);
                    *n = *t;
                    n->ptr = NULL;
                    n->align = fl & RCC_A_PACKED ? al : b.align > RCC_alignof(S, t) ? b.align : RCC_alignof(S, t);
                    t = n;
                }
            }
            if (name || bw >= 0 || (RCC_isrec(t) && !t->rec->tag) || S->ms_bitfields) {
                f = RCC_alloc(S, &S->perm, sizeof *f);
                f->name = name;
                f->ty = t;
                f->bitw = bw;
                f->loc = loc;
                *pf = f;
                pf = &f->next;
            }
            if (!RCC_accept(S, ',')) break;
        }
        RCC_expect(S, ';');
    }
}

static RCC_Type *RCC_recspec(RCC_State *S) {
    int kind = S->tok.k == RCC_K_struct ? RCC_STRUCT : RCC_UNION, fl;
    RCC_Sym *tag = NULL;
    RCC_Type *t = NULL;
    RCC_Decl a;
    RCC_Type *old = NULL;
    uint32_t loc;
    memset(&a, 0, sizeof a);
    RCC_next(S);
    fl = RCC_attrs(S, &a);
    loc = S->tok.loc;
    if (S->tok.k == RCC_T_ID) { tag = S->tok.u.id; RCC_next(S); }
    if (tag) {
        t = tag->tag;
        /* a definition, or "struct x;", declares a new type in an inner scope */
        if (t && (S->tok.k == '{' || S->tok.k == ';') && t->vlaslot != S->level) t = NULL;
        if (t && t->kind != kind) RCC_error(S, loc, "'%s' is a different kind of tag", tag->name);
        if (t && S->tok.k == '{' && t->rec->complete) {
            if (S->std < 2023) RCC_error(S, loc, "redefinition of '%s'; an equal one needs -std=c23 or later", tag->name);
            old = t;
            t = NULL;
        }
    } else if (S->tok.k != '{') {
        RCC_error(S, loc, "expected a struct or union body");
    }
    if (!t) {
        t = RCC_newtype(S, kind, NULL);
        t->rec = RCC_alloc(S, &S->perm, sizeof *t->rec);
        t->rec->tag = tag;
        t->rec->open = S->std >= 2023;
        t->rec->align = 1;
        t->vlaslot = S->level; /* the scope the tag belongs to */
        if (old) tag->tag = t; /* until it is complete */
        else if (tag) RCC_bind(S, tag, t, 1);
    }
    if (S->tok.k == '{') {
        int pack = S->pack;
        RCC_next(S);
        RCC_fields(S, t->rec, fl);
        RCC_next(S);
        fl |= RCC_attrs(S, &a);
        S->pack = pack;
        RCC_layout(S, t, fl & RCC_A_PACKED, a.align);
    }
    if (old) {
        tag->tag = old;
        if (!RCC_samerec(old->rec, t->rec, 0)) RCC_error(S, loc, "a different definition of '%s'", tag->name);
        return old;
    }
    return t;
}

static RCC_Type *RCC_enumspec(RCC_State *S) {
    RCC_Type *t = NULL;
    RCC_Sym *tag = NULL;
    RCC_Decl a, *first = NULL, *d;
    RCC_Type *under = NULL;
    int64_t v = 0, lo = 0, hi = 0, cnt = 1;
    int fl, again, big = 0;
    memset(&a, 0, sizeof a);
    RCC_next(S);
    fl = RCC_attrs(S, &a);
    if (S->tok.k == RCC_T_ID) { tag = S->tok.u.id; RCC_next(S); t = tag->tag; }
    if (!t || (S->tok.k == '{' && t->vlaslot != S->level)) {
        t = RCC_newtype(S, RCC_UINT, NULL);
        t->isenum = 1;
        t->vlaslot = S->level;
        if (tag) RCC_bind(S, tag, t, 1);
    }
    if (S->tok.k == ':' && (RCC_peek(S), RCC_istype(&S->peek))) {
        RCC_since(S, S->tok.loc, 2023, 2011, 1, "an enumeration with a type");
        RCC_next(S);
        under = RCC_declspec(S, NULL)->uq;
        if (!RCC_isint(under)) RCC_error(S, S->tok.loc, "the type of an enumeration is not an integer type");
        t->kind = under->kind;
    }
    if (!RCC_accept(S, '{')) return t;
    again = t->len > 0;
    while (S->tok.k != '}') {
        RCC_Sym *y = S->tok.u.id;
        if (S->tok.k != RCC_T_ID) RCC_error(S, S->tok.loc, "expected an enumerator name");
        d = RCC_newdecl(S, RCC_D_ENUM, y, under ? t : &S->types[RCC_INT]);
        RCC_next(S);
        RCC_attrs(S, &a);
        if (RCC_accept(S, '=')) { RCC_Node *n = RCC_constnode(S); v = n->u.i; big = v < 0 && RCC_isunsigned(S, n->ty); }
        else if (big && !v) RCC_error(S, S->tok.loc, "enumerator out of range");
        d->val = v;
        if (under) {
            if (RCC_wrap(S, t, v) != v || (big && !RCC_isunsigned(S, t)) || (!big && v < 0 && RCC_isunsigned(S, t))) RCC_error(S, S->tok.loc, "enumerator out of range");
        } else if (big || v != (int32_t)v) {
            RCC_since(S, S->tok.loc, 2023, 1998, 1, "an enumerator that is not an 'int'");
            d->ty = &S->types[big ? RCC_ULLONG : v > 0 && v <= 0xffffffff ? RCC_UINT : RCC_LLONG];
        }
        if (again && S->std >= 2023 && y->decl && y->decl->kind == RCC_D_ENUM && y->decl->scope == S->level && y->decl->val == v) first = first ? first : d;
        else {
            if (again) RCC_error(S, S->tok.loc, "a different definition of an enumeration");
            d->next = first;
            first = d;
            RCC_bind(S, y, d, 0);
        }
        cnt++;
        if (big) hi = -1;
        else if (v < lo) lo = v;
        if (hi != -1 && v > hi) hi = v;
        if (v == INT64_MAX) big = 1;
        v = (int64_t)((uint64_t)v + 1);
        if (!RCC_accept(S, ',')) break;
        if (S->tok.k == '}') RCC_since(S, S->tok.loc, 1999, 2011, 1, "a comma after the last enumerator");
    }
    RCC_expect(S, '}');
    fl |= RCC_attrs(S, &a);
    if (again && cnt != t->len) RCC_error(S, S->tok.loc, "a different definition of an enumeration");
    t->len = cnt;
    if (under || again) return t;
    t->kind = lo < 0 ? RCC_INT : RCC_UINT;
    if (hi == -1) { t->kind = RCC_ULLONG; if (lo < 0) RCC_error(S, S->tok.loc, "no type can hold these enumerators"); }
    else
    if (fl & RCC_A_PACKED) t->kind = lo < 0 ? lo >= -128 && hi < 128 ? RCC_SCHAR : lo >= -32768 && hi < 32768 ? RCC_SHORT : RCC_INT : hi < 256 ? RCC_UCHAR : hi < 65536 ? RCC_USHORT : RCC_UINT;
    if (hi > 0xffffffff || lo < INT32_MIN || (lo < 0 && hi > 0x7fffffff)) t->kind = RCC_LLONG;
    if (S->std >= 2023 && (hi > 0x7fffffff || hi == -1 || lo < INT32_MIN)) for (d = first; d; d = d->next) d->ty = t; /* all have its type then */
    return t;
}

/* What _Alignas demands of the declaration a of something of type t; no: 1 if it is not for these, 2 for members. */
static void RCC_checkalign(RCC_State *S, const RCC_Decl *a, const RCC_Type *t, int no) {
    if (a->mode == RCC_M_AUTO && no) RCC_error(S, S->tok.loc, "'auto' does not apply here");
    if (a->forced & 8 && no) RCC_error(S, S->tok.loc, "'constexpr' does not apply here");
    if (!(a->forced & 4)) return;
    if (no == 1 || t->kind == RCC_FUNC) RCC_error(S, S->tok.loc, "_Alignas does not apply here");
    if (RCC_complete(t) && a->align < RCC_alignof(S, t)) RCC_error(S, S->tok.loc, "_Alignas is weaker than the alignment of the type");
}

static RCC_Type *RCC_unqual(RCC_State *S, RCC_Type *t) {
    RCC_Type *n;
    if (t->kind != RCC_ARRAY || !RCC_quals(t)) return t->uq;
    n = RCC_arrayof(S, RCC_unqual(S, t->base), t->len);
    n->lenx = t->lenx;
    n->vla = t->vla;
    n->vlaslot = t->vlaslot;
    return n;
}

static RCC_Type *RCC_declspec(RCC_State *S, RCC_Decl *a) {
    RCC_Type *t = NULL;
    int quals = 0, sign = 0, lng = 0, shrt = 0, k, storage = 0, cplx = 0, autov = 0;
    int64_t bits = 0;
    uint32_t loc = S->tok.loc;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    for (;;) {
        k = S->tok.k;
        switch (k) {
        case RCC_T_ID:
            if (t || sign || lng || shrt || !S->tok.u.id->decl || S->tok.u.id->decl->kind != RCC_D_TYPEDEF) goto done;
            t = S->tok.u.id->decl->ty;
            if (S->tok.u.id->decl->align && a && S->tok.u.id->decl->align > a->align) a->align = S->tok.u.id->decl->align;
            break;
        case RCC_K_void: case RCC_K_char: case RCC_K_int: case RCC_K_float: case RCC_K_double: case RCC_K__Bool:
            if (t) RCC_error(S, S->tok.loc, "two or more types in a declaration");
            t = &S->types[k == RCC_K_void ? RCC_VOID : k == RCC_K_char ? RCC_CHAR : k == RCC_K_int ? RCC_INT
                          : k == RCC_K_float ? RCC_FLOAT : k == RCC_K_double ? RCC_DOUBLE : RCC_BOOL];
            break;
        case RCC_K_short: shrt = 1; break;
        case RCC_K_long: lng++; break;
        case RCC_K___int64: lng = 2; break;
        case RCC_K_signed: sign = 1; break;
        case RCC_K_unsigned: sign = 2; break;
        case RCC_K__Complex: cplx = 1; break;
        case RCC_K__BitInt:
            RCC_since(S, S->tok.loc, 2023, 9998, 1, "_BitInt");
            RCC_next(S);
            RCC_expect(S, '(');
            bits = RCC_constexpr(S);
            if (!bits) bits = -1;
            if (S->tok.k != ')') RCC_expect(S, ')');
            break;
        case RCC_K_struct: case RCC_K_union:
            if (t) RCC_error(S, S->tok.loc, "two or more types in a declaration");
            t = RCC_recspec(S);
            continue;
        case RCC_K_enum:
            t = RCC_enumspec(S);
            continue;
        case RCC_K_const: quals |= RCC_CONST; break;
        case RCC_K_volatile: quals |= RCC_VOLATILE; break;
        case RCC_K_constexpr:
            if (!a) RCC_error(S, S->tok.loc, "'constexpr' does not apply here");
            a->forced |= 8;
            quals |= RCC_CONST;
            break;
        case RCC_K___auto_type: autov = 2; break;
        case RCC_K_auto: autov |= 1; break;
        case RCC_K_restrict: case RCC_K_register: case RCC_K___extension__: break;
        case RCC_K__Atomic:
            quals |= RCC_ATOMIC;
            if (RCC_peek(S) != '(') break;
            if (t || sign || lng || shrt) RCC_error(S, S->tok.loc, "two or more types in a declaration");
            RCC_next(S);
            RCC_next(S);
            t = RCC_typename(S);
            if (t->quals) RCC_error(S, loc, "_Atomic of a qualified type");
            if (S->tok.k != ')') RCC_expect(S, ')');
            break;
        case RCC_K_typedef: case RCC_K_extern: case RCC_K_static:
            if (!a || storage) RCC_error(S, S->tok.loc, "unexpected storage class");
            storage = 1;
            if (k == RCC_K_typedef) a->kind = RCC_D_TYPEDEF + 100;
            else if (k == RCC_K_extern) a->is_extern = 1;
            else a->is_static = 1;
            break;
        case RCC_K__Thread_local: if (a) a->tls = 1; break;
        case RCC_K_inline: if (a) a->is_inline = 1; break;
        case RCC_K__Noreturn: if (a) a->forced |= 2; break;
        case RCC_K__Alignas: {
            int al;
            RCC_next(S);
            RCC_expect(S, '(');
            al = RCC_istype(&S->tok) ? RCC_alignof(S, RCC_typename(S)) : (int)RCC_constexpr(S);
            if (!a) RCC_error(S, loc, "_Alignas does not apply here");
            if (al < 0 || al & (al - 1)) RCC_error(S, loc, "%d is not a valid alignment", al);
            if (al) a->forced |= 4;
            if (al > a->align) a->align = al;
            if (S->tok.k != ')') RCC_expect(S, ')');
            break;
        }
        case RCC_K_typeof: case RCC_K_typeof_unqual:
            RCC_next(S);
            if (S->tok.k != '(') RCC_expect(S, '(');
            RCC_next(S);
            t = RCC_istype(&S->tok) ? RCC_typename(S) : RCC_expr(S)->ty;
            if (k == RCC_K_typeof_unqual) t = RCC_unqual(S, t);
            if (S->tok.k != ')') RCC_expect(S, ')');
            break;
        case RCC_K___builtin_va_list: t = S->t_valist; break;
        case '[':
            if (!RCC_isstdattr(S)) goto done;
            /* fall through */
        case RCC_K___attribute__: case RCC_K___declspec: {
            RCC_Decl none;
            memset(&none, 0, sizeof none);
            RCC_attrs(S, a ? a : &none);
            continue;
        }
        default: goto done;
        }
        RCC_next(S);
    }
done:
    if (bits) {
        if (t || lng || shrt || cplx) RCC_error(S, loc, "invalid combination of type specifiers");
        t = RCC_bitint(S, bits, sign == 2, loc);
    } else if (sign || lng || shrt) {
        int b = t ? t->kind : RCC_INT;
        if (b == RCC_DOUBLE && lng == 1) b = RCC_LDOUBLE;
        else if (b == RCC_CHAR && sign && !lng && !shrt) b = sign == 1 ? RCC_SCHAR : RCC_UCHAR;
        else if (b == RCC_INT && lng < 3 && lng == 2 && (RCC_since(S, loc, 1999, 2011, 1, "'long long'"), 0)) {}
        else if (b == RCC_INT && lng < 3) b = (shrt ? RCC_SHORT : lng == 1 ? RCC_LONG : lng ? RCC_LLONG : RCC_INT) + (sign == 2);
        else RCC_error(S, loc, "invalid combination of type specifiers");
        t = &S->types[b];
    }
    if (cplx) {
        if (t && !RCC_isarith(t)) RCC_error(S, loc, "invalid use of _Complex");
        t = RCC_cplxof(S, t ? t : &S->types[RCC_DOUBLE]);
    }
    if (!t && (autov > 1 || (autov && S->std >= 2023))) {
        if (!a) RCC_error(S, loc, "'auto' does not apply here");
        a->mode = RCC_M_AUTO;
        t = &S->types[RCC_INT];
    }
    if (!t) {
        char b[80];
        if (!storage && !quals && !(a && a->is_inline)) {
            /* before C99, "f() { }" declared a function returning int */
            if (S->tok.k == RCC_T_ID && (S->level || !a || RCC_peek(S) != '(')) RCC_error(S, loc, "unknown type name %s%s", RCC_tokname(S, b), RCC_notdec(S->tok.u.id));
            if (S->tok.k != RCC_T_ID) RCC_error(S, loc, "expected a declaration before %s", RCC_tokname(S, b));
        }
        if (S->tok.k == RCC_T_ID && S->tok.u.id->later) RCC_error(S, S->tok.loc, "");
        if (S->std >= 1999 && !S->gnu) RCC_error(S, loc, "a declaration without a type needs -std=c89");
        RCC_warn(S, loc, "type defaults to 'int'");
        t = &S->types[RCC_INT];
    }
    if (quals & RCC_ATOMIC && (t->kind == RCC_ARRAY || t->kind == RCC_FUNC)) RCC_error(S, loc, "_Atomic of an array or function");
    return quals ? RCC_qualify(S, t, quals) : t;
}

/* ---- declarators ---- */

static RCC_Type *RCC_params(RCC_State *S, RCC_Type *ret) {
    RCC_Type *f = RCC_newtype(S, RCC_FUNC, ret);
    RCC_Field **pf = &f->params, *p;
    int base = S->nscope;
    if (S->tok.k == ')') { f->oldstyle = S->std < 2023; RCC_next(S); return f; } /* from C23 on, () means (void) */
    if (S->tok.k == RCC_T_ID && !RCC_istype(&S->tok)) { /* K&R identifier list */
        f->oldstyle = 2;
        do {
            p = RCC_alloc(S, &S->perm, sizeof *p);
            p->name = S->tok.u.id;
            p->bitw = -1;
            p->ty = &S->types[RCC_INT];
            *pf = p;
            pf = &p->next;
            RCC_next(S);
        } while (RCC_accept(S, ','));
        RCC_expect(S, ')');
        return f;
    }
    S->level++;
    for (;;) {
        RCC_Decl a;
        RCC_Type *t;
        RCC_Sym *name = NULL;
        uint32_t loc = S->tok.loc;
        if (!f->params && S->tok.k == RCC_T_ELLIPSIS) RCC_since(S, loc, 2023, 1998, 1, "'...' without a parameter before it");
        if (RCC_accept(S, RCC_T_ELLIPSIS)) { f->variadic = 1; break; }
        memset(&a, 0, sizeof a);
        t = RCC_declspec(S, &a);
        t = RCC_declarator(S, t, &name, &a);
        RCC_attrs(S, &a);
        RCC_checkalign(S, &a, t, 1);
        if (t->kind == RCC_VOID && !name && !f->params && S->tok.k == ')') break;
        if (t->kind == RCC_ARRAY) { RCC_Type *b = t->base; int q = t->quals; t = RCC_ptrto(S, b); if (q) t = RCC_qualify(S, t, q); }
        else if (t->kind == RCC_FUNC) t = RCC_ptrto(S, t);
        else if (t->kind == RCC_VOID) RCC_error(S, loc, "parameter has type void");
        p = RCC_alloc(S, &S->perm, sizeof *p);
        p->name = name;
        p->ty = t;
        p->bitw = -1;
        p->loc = loc;
        *pf = p;
        pf = &p->next;
        if (name) { /* visible to later array sizes */
            RCC_Decl *d = RCC_newdecl(S, RCC_D_LOCAL, name, t);
            RCC_bind(S, name, d, 0);
            p->d = d;
        }
        if (!RCC_accept(S, ',')) break;
    }
    S->level--;
    RCC_unbind(S, base);
    RCC_expect(S, ')');
    return f;
}

static RCC_Type *RCC_suffix(RCC_State *S, RCC_Type *t) {
    if (RCC_isstdattr(S)) RCC_attrs(S, NULL);
    if (S->tok.k == '(') {
        RCC_next(S);
        if (t->kind == RCC_FUNC || t->kind == RCC_ARRAY) RCC_error(S, S->tok.loc, "function returning a function or array");
        return RCC_params(S, t);
    }
    if (S->tok.k == '[') {
        RCC_Type *a;
        RCC_Node *n = NULL;
        int quals = 0, star = 0;
        uint32_t loc = S->tok.loc;
        RCC_next(S);
        for (;; RCC_next(S)) {
            if (S->tok.k == RCC_K_const) quals |= RCC_CONST;
            else if (S->tok.k == RCC_K_volatile) quals |= RCC_VOLATILE;
            else if (S->tok.k == RCC_K__Atomic) quals |= RCC_ATOMIC;
            else if (S->tok.k != RCC_K_static && S->tok.k != RCC_K_restrict) break;
            RCC_since(S, S->tok.loc, 1999, 9998, 1, "a qualifier in an array parameter");
        }
        if (S->tok.k == '*' && RCC_peek(S) == ']') { RCC_next(S); star = 1; }
        if (S->tok.k != ']') {
            n = RCC_decay(S, RCC_assign(S));
            if (!RCC_isint(n->ty)) RCC_error(S, loc, "array size is not an integer");
        }
        RCC_expect(S, ']');
        t = RCC_suffix(S, t);
        if (t->kind == RCC_FUNC || t->kind == RCC_VOID || (t->kind != RCC_PTR && !RCC_complete(t) && !(t->kind == RCC_ARRAY && t->vla) && t->kind != RCC_VOID && t->rec == NULL))
            RCC_error(S, loc, "array of an invalid element type");
        a = RCC_arrayof(S, t, -1);
        a->quals = (uint8_t)quals; /* only meaningful for parameters */
        if (n && n->op == RCC_N_CONST) {
            a->len = n->u.i;
            if (a->len < 0) RCC_error(S, loc, "array size is negative");
        } else if (n) {
            /* the length is evaluated when the declaration is reached */
            RCC_since(S, loc, 1999, 9998, 1, "a variable length array");
            RCC_Node *m = RCC_alloc(S, &S->perm, sizeof *m);
            *m = *n;
            a->lenx = m;
            a->vla = 1;
        } else if (star) {
            RCC_since(S, loc, 1999, 9998, 1, "a variable length array");
            a->len = 0;
        }
        if (t->kind == RCC_ARRAY && t->vla) a->vla = 1;
        return a;
    }
    return t;
}

static RCC_Type *RCC_declarator(RCC_State *S, RCC_Type *t, RCC_Sym **name, RCC_Decl *attr) {
    RCC_Decl none;
    if (!attr) { memset(&none, 0, sizeof none); attr = &none; }
    if (RCC_deep(S)) RCC_error(S, S->tok.loc, "too deeply nested");
    RCC_attrs(S, attr);
    while (RCC_accept(S, '*')) {
        int q = 0;
        t = RCC_ptrto(S, t);
        for (;;) {
            if (RCC_accept(S, RCC_K_const)) q |= RCC_CONST;
            else if (RCC_accept(S, RCC_K_volatile)) q |= RCC_VOLATILE;
            else if (RCC_accept(S, RCC_K__Atomic)) q |= RCC_ATOMIC;
            else if (!RCC_accept(S, RCC_K_restrict)) {
                if (S->tok.k != RCC_K___attribute__ && S->tok.k != RCC_K___declspec && !RCC_isstdattr(S)) break;
                RCC_attrs(S, attr);
            }
        }
        if (q) t = RCC_qualify(S, t, q);
    }
    if (S->tok.k == '(' && (RCC_peek(S) == '*' || S->peek.k == '(' || S->peek.k == '[' || S->peek.k == RCC_K___attribute__ ||
                            (S->peek.k == RCC_T_ID && !RCC_istype(&S->peek)))) {
        /* parse the inner part around a placeholder, then fill that in */
        RCC_Type *hole = RCC_newtype(S, RCC_INT, NULL), *in, *out, *ptr;
        RCC_next(S);
        in = RCC_declarator(S, hole, name, attr);
        RCC_expect(S, ')');
        out = RCC_suffix(S, t);
        if (in == hole) return out;
        ptr = hole->ptr;
        *hole = *out;
        hole->ptr = ptr;
        if (hole->uq == out) hole->uq = hole;
        for (ptr = in; ptr != hole && ptr->kind == RCC_ARRAY; ptr = ptr->base) if (hole->vla) ptr->vla = 1;
        return in;
    }
    if (S->tok.k == RCC_T_ID && name) {
        *name = S->tok.u.id;
        attr->loc = S->tok.loc;
        RCC_next(S);
        if (RCC_isstdattr(S)) RCC_attrs(S, attr);
    }
    return RCC_suffix(S, t);
}

static RCC_Type *RCC_typename(RCC_State *S) {
    RCC_Type *t = RCC_declspec(S, NULL);
    return RCC_declarator(S, t, NULL, NULL);
}

/* Computes the sizes of the variable length arrays inside a type. */
static void RCC_vmeval(RCC_State *S, RCC_Type *t) {
    RCC_Type *ti = &S->types[RCC_LLONG];
    RCC_Node *n;
    if (t->kind == RCC_PTR || t->kind == RCC_ARRAY) RCC_vmeval(S, t->base);
    if (t->kind != RCC_ARRAY || !t->vla || t->vlaslot) return;
    n = RCC_cast(S, RCC_sizenode(S, t->base), ti);
    n = RCC_binary(S, '*', n, t->lenx ? RCC_cast(S, t->lenx, ti) : RCC_num(S, ti, t->len), S->tok.loc);
    t->vlaslot = RCC_newslot(S, 8, 8);
    RCC_gen(S, RCC_node(S, RCC_N_ASSIGN, ti, RCC_slotnode(S, ti, t->vlaslot), n));
}

/* ---- initializers ---- */

/* Initializers write to a stack slot, or to the static buffer S->ib if slot is 0. */

/* Resolves a constant address: a symbol (or -1) plus an offset. */
static int RCC_addrconst(RCC_State *S, RCC_Node *n, RCC_Decl **sym, int64_t *off) {
    switch (n->op) {
    case RCC_N_CONST: *off += n->u.i; return 1;
    case RCC_N_CAST: {
        int64_t v = 0;
        if (RCC_isflo(n->ty) || !RCC_isscalar(n->ty) || RCC_isflo(n->a->ty) || !RCC_addrconst(S, n->a, sym, &v)) return 0;
        *off += RCC_wrap(S, n->ty, v);
        return !*sym || (RCC_sizeof(S, n->ty) == 8 && RCC_sizeof(S, n->a->ty) == 8); /* only plain numbers can be cut short */
    }
    case RCC_N_LABEL: { /* a symbol that the emitter will place */
        RCC_Func *f = S->f;
        if (*sym) return 0;
        *sym = RCC_newdecl(S, RCC_D_VAR, NULL, S->t_voidp);
        (*sym)->link = RCC_newsym(S, ".L", RCC_SEC_UNDEF, 0, 0, RCC_LOCAL, 0) + 1;
        while (f->nlab + 2 > f->clab) f->lab = RCC_grow(S, f->lab, &f->clab, sizeof *f->lab);
        f->lab[f->nlab++] = (int)n->u.i;
        f->lab[f->nlab++] = (*sym)->link - 1;
        return 1;
    }
    case RCC_ADD: {
        RCC_Decl *s2 = NULL;
        if (!RCC_addrconst(S, n->a, sym, off) || !RCC_addrconst(S, n->b, &s2, off)) return 0;
        if (s2 && *sym) return 0;
        if (s2) *sym = s2;
        return 1;
    }
    case RCC_SUB: {
        RCC_Decl *s2 = NULL;
        int64_t o2 = 0;
        if (!RCC_addrconst(S, n->a, sym, off) || !RCC_addrconst(S, n->b, &s2, &o2) || (s2 && s2 != *sym)) return 0;
        if (s2) *sym = NULL;
        *off -= o2;
        return 1;
    }
    case RCC_N_ADDR:
        n = n->a;
        for (;;) {
            if (n->op == RCC_N_VAR) {
                if (n->u.d->kind == RCC_D_LOCAL || *sym) return 0;
                *sym = n->u.d;
                return 1;
            }
            if (n->op == RCC_N_MEMBER) { *off += n->b->u.i; n = n->a; continue; }
            if (n->op == RCC_N_REGION && n->a && !n->u.r.first) { n = n->a; continue; }
            if (n->op == RCC_N_DEREF) return RCC_addrconst(S, n->a, sym, off);
            return 0;
        }
    default: return 0;
    }
}

static void RCC_ldbytes(RCC_State *S, long double f, uint8_t *b);

/* C23: a constexpr object gets exactly the value of its initializer n. */
static void RCC_cexprinit(RCC_State *S, RCC_Node *n, RCC_Type *t) {
    RCC_Node *v;
    int bad = 0;
    if (RCC_isrec(t) || t->cplx) return;
    if (n->op != RCC_N_CONST && n->op != RCC_N_FCONST) RCC_error(S, n->loc, "initializer is not constant");
    v = RCC_coerce(S, n, t, "initialization");
    if (t->kind == RCC_PTR) bad = v->u.i != 0;
    else if (n->op == RCC_N_CONST && v->op == RCC_N_CONST) bad = t->kind == RCC_BOOL ? (uint64_t)n->u.i > 1 : v->u.i != n->u.i || (v->u.i < 0 && RCC_isunsigned(S, t) != RCC_isunsigned(S, n->ty));
    else if (n->op == RCC_N_FCONST) bad = !RCC_isflo(t) || (*n->u.f == *n->u.f && (t->kind == RCC_FLOAT ? (long double)(float)*n->u.f : t->kind == RCC_DOUBLE ? (long double)(double)*n->u.f : *n->u.f) != *n->u.f);
    if (bad) RCC_error(S, n->loc, "a constexpr object cannot hold this value exactly");
    if (RCC_isscalar(S->cexpr->ty)) {
        S->cexpr->cval = RCC_alloc(S, &S->perm, sizeof *v);
        *S->cexpr->cval = *v;
        S->cexpr->cval->ty = t->uq;
        if (v->op == RCC_N_FCONST) { S->cexpr->cval->u.f = RCC_alloc(S, &S->perm, sizeof *v->u.f); *S->cexpr->cval->u.f = *v->u.f; }
    }
}

static void RCC_initleaf(RCC_State *S, int slot, RCC_Type *t, int64_t off, RCC_Field *bf, RCC_Node *n) {
    RCC_Decl *sym = NULL;
    int64_t v = 0;
    int sz = (int)RCC_sizeof(S, t);
    char *p;
    if (S->cexpr) RCC_cexprinit(S, RCC_decay(S, n), t);
    n = RCC_coerce(S, n, t, "initialization");
    if (n->op == RCC_N_CPLX) {
        RCC_initleaf(S, slot, t->base, off, NULL, n->a);
        RCC_initleaf(S, slot, t->base, off + sz / 2, NULL, n->b);
        return;
    }
    if (slot) {
        RCC_Adr a = RCC_adr(RCC_slotaddr(S, slot), off);
        int x;
        x = RCC_gen(S, n);
        a.bf = bf;
        RCC_genstore(S, a, t, x);
        return;
    }
    RCC_padto(S, &S->ib, (size_t)(off + sz));
    /* a later initializer of the same bytes replaces the earlier one */
    if (S->ibdesg) {
        int i, j;
        for (i = j = S->ibbase; i < S->nibrel; i++)
            if (S->ibrel[i].off < off || S->ibrel[i].off >= off + sz) S->ibrel[j++] = S->ibrel[i];
        S->nibrel = j;
    }
    p = S->ib.p + off;
    if (n->op == RCC_N_FCONST) {
        int ty = RCC_irty(S, t);
        if (ty == RCC_F32) { float x = (float)*n->u.f; memcpy(p, &x, 4); }
        else if (ty == RCC_F64) { double x = (double)*n->u.f; memcpy(p, &x, 8); }
        else { uint8_t b[16]; RCC_ldbytes(S, *n->u.f, b); memcpy(p, b, 16); }
        return;
    }
    if (RCC_isrec(t) && n->op == RCC_N_VAR && n->u.d->kind == RCC_D_VAR && n->u.d->link) { /* a static compound literal */
        RCC_LSym *y = &S->lsym[n->u.d->link - 1];
        int i, nr;
        if (y->sec > 0) {
            RCC_Sec *s = &S->sec[y->sec];
            if (!(s->flags & RCC_S_BSS)) memcpy(p, s->d.p + y->val, (size_t)sz);
            for (i = 0, nr = s->nrel; i < nr; i++)
                if (s->rel[i].off >= y->val && s->rel[i].off < y->val + (uint64_t)sz) {
                    RCC_GROW(S, S->ibrel, S->nibrel, S->cibrel);
                    S->ibrel[S->nibrel] = s->rel[i];
                    S->ibrel[S->nibrel++].off += (uint32_t)off - (uint32_t)y->val;
                }
            return;
        }
    }
    if (!RCC_isscalar(t) || RCC_isflo(t) || !RCC_addrconst(S, n, &sym, &v)) RCC_error(S, n->loc, "initializer is not constant");
    if (sym) {
        if (sz != 8) RCC_error(S, n->loc, "initializer is not constant");
        if (sym->kind == RCC_D_FUNC) RCC_need(S, sym);
        RCC_GROW(S, S->ibrel, S->nibrel, S->cibrel);
        S->ibrel[S->nibrel].off = (uint32_t)off;
        S->ibrel[S->nibrel].type = RCC_R_ABS64;
        S->ibrel[S->nibrel].sym = RCC_link(S, sym);
        S->ibrel[S->nibrel++].add = v;
        return;
    }
    if (bf) {
        uint64_t old = RCC_rd(p, sz), m = ~(uint64_t)0 >> (64 - bf->bitw);
        v = (int64_t)((old & ~(m << bf->bitpos)) | ((uint64_t)v & m) << bf->bitpos);
    }
    RCC_wr(p, (uint64_t)v, sz);
}

static int64_t RCC_initagg(RCC_State *S, int slot, RCC_Type *t, int64_t off, int brace, int desg);

static RCC_Node *RCC_pendexpr(RCC_State *S) {
    RCC_Node *n = S->initpend ? S->initpend : RCC_assign(S);
    S->initpend = NULL;
    return n;
}

/* Initializes a character array from a string literal, if that is next. */
static int RCC_initstr(RCC_State *S, int slot, RCC_Type *t, int64_t off, int64_t *count) {
    RCC_Type *e;
    int64_t n, w, sz;
    char *s;
    int brace = 0;
    if (t->kind != RCC_ARRAY || !RCC_isint(t->base) || S->initpend) return 0;
    if (S->tok.k == '{' && RCC_peek(S) == RCC_T_STR) { brace = 1; RCC_next(S); }
    if (S->tok.k != RCC_T_STR) return 0;
    w = RCC_sizeof(S, t->base);
    s = RCC_strlit(S, &e, &n);
    if (RCC_sizeof(S, e) != w) RCC_error(S, S->tok.loc, "wrong kind of string for this array");
    if (t->len < 0) *count = n;
    else if (n > t->len) n = t->len;
    sz = n * w;
    if (slot) {
        int sym = RCC_blob(S, RCC_RODATA, s, (size_t)sz, 1);
        RCC_copy(S, RCC_adr(RCC_slotaddr(S, slot), off), RCC_adr(RCC_symaddr(S, sym, 0), 0), sz, 0);
    } else {
        RCC_padto(S, &S->ib, (size_t)(off + sz));
        memcpy(S->ib.p + off, s, (size_t)sz);
    }
    if (brace) { RCC_accept(S, ','); RCC_expect(S, '}'); }
    return 1;
}

/* Initializes one object. Returns the element count of an unsized array. */
static int64_t RCC_initelem(RCC_State *S, int slot, RCC_Type *t, int64_t off, RCC_Field *bf) {
    int64_t cnt = 0;
    if (RCC_deep(S)) RCC_error(S, S->tok.loc, "too deeply nested");
    if (RCC_initstr(S, slot, t, off, &cnt)) return cnt;
    if (S->tok.k == '{' && !S->initpend) {
        RCC_next(S);
        if (S->tok.k == '}') RCC_since(S, S->tok.loc, 2023, 2011, 1, "an empty initializer");
        if (t->kind >= RCC_ARRAY && !t->cplx) return RCC_initagg(S, slot, t, off, 1, 0);
        if (S->tok.k == '}') RCC_initleaf(S, slot, t, off, bf, RCC_num(S, &S->types[RCC_INT], 0));
        else { RCC_initelem(S, slot, t, off, bf); RCC_accept(S, ','); }
        RCC_expect(S, '}');
        return 0;
    }
    if (t->kind >= RCC_ARRAY && !t->cplx) {
        if (!S->initpend) {
            if (S->tok.k == RCC_T_STR) return RCC_initagg(S, slot, t, off, 0, 0); /* for a member further inside */
            S->initpend = RCC_assign(S);
        }
        if (!(RCC_isrec(t) && RCC_same(t, S->initpend->ty, 0))) {
            if (t->kind == RCC_ARRAY && S->initpend->op == RCC_N_REGION && S->initpend->ty->kind == RCC_ARRAY) { /* GNU: array from compound literal */
                RCC_Node *n = RCC_pendexpr(S);
                if (slot) RCC_copy(S, RCC_adr(RCC_slotaddr(S, slot), off), RCC_adr(RCC_gen(S, n), 0), RCC_sizeof(S, n->ty), 0);
                return n->ty->len;
            }
            return RCC_initagg(S, slot, t, off, 0, 0);
        }
    }
    RCC_initleaf(S, slot, t, off, bf, RCC_pendexpr(S));
    return 0;
}

static RCC_Field *RCC_nextfield(RCC_Field *f) {
    while (f && f->bitw >= 0 && !f->name) f = f->next;
    return f;
}

/* Does f, or an anonymous member inside it, provide this name? */
static int RCC_provides(RCC_Field *f, const RCC_Sym *name) {
    int64_t off = 0;
    return f->name == name || (!f->name && RCC_isrec(f->ty) && RCC_member(f->ty->rec, name, &off));
}

/* Initializes the parts of an array, struct or union. Without a brace, it
   stops when the object is full. desg: the first token is a designator that
   continues one from the enclosing level. */
static int64_t RCC_initagg(RCC_State *S, int slot, RCC_Type *t, int64_t off, int brace, int desg) {
    int arr = t->kind == RCC_ARRAY;
    int64_t i = 0, max = 0, last, esz = arr ? RCC_sizeof(S, t->base) : 0;
    int64_t eo;
    RCC_Field *f = arr ? NULL : RCC_nextfield(t->rec->fields), *e;
    int flexible = arr && (t->len < 0 || t->oldstyle);
    if (!arr && !t->rec->complete) RCC_error(S, S->tok.loc, "incomplete type");
    for (;;) {
        if (brace && S->tok.k == '}' && !S->initpend) break;
        last = i;
        e = f;
        eo = f ? f->off : 0;
        if (!S->initpend && (S->tok.k == '.' || S->tok.k == '[' || (S->tok.k == RCC_T_ID && brace && !arr && RCC_peek(S) == ':'))) {
            if (!brace && !desg) return max;
            RCC_since(S, S->tok.loc, 1999, 2020, 1, "a designated initializer");
            if (arr) {
                if (S->tok.k != '[') RCC_error(S, S->tok.loc, "expected an array designator");
                RCC_next(S);
                i = last = RCC_constexpr(S);
                if (RCC_accept(S, RCC_T_ELLIPSIS)) last = RCC_constexpr(S);
                RCC_expect(S, ']');
                if (i < 0 || last < i || (!flexible && last >= t->len)) RCC_error(S, S->tok.loc, "array designator is out of range");
            } else {
                int old = S->tok.k == RCC_T_ID;
                if (!old) RCC_next(S);
                if (S->tok.k != RCC_T_ID && S->tok.k < RCC_T_KW) RCC_error(S, S->tok.loc, "expected a member name");
                eo = 0;
                e = RCC_member(t->rec, S->tok.u.id, &eo); /* may be inside an anonymous member */
                if (!e) RCC_error(S, S->tok.loc, "no member named '%s'", S->tok.u.id->name);
                for (f = t->rec->fields; f != e && !(!f->name && RCC_provides(f, S->tok.u.id)); f = f->next) {}
                RCC_next(S);
                if (old) RCC_expect(S, ':');
            }
            desg = 0;
            S->ibdesg = 1;
            if (S->tok.k == '.' || S->tok.k == '[') {
                RCC_Type *sub = arr ? t->base : e->ty;
                if (sub->kind < RCC_ARRAY) RCC_error(S, S->tok.loc, "invalid designator");
                RCC_initagg(S, slot, sub, off + (arr ? i * esz : eo), 0, 1);
                goto next;
            }
            RCC_accept(S, '=');
        } else if (arr ? !flexible && i >= t->len : !f) {
            if (!brace) return max;
            RCC_warn(S, S->tok.loc, "excess elements in initializer");
            RCC_pendexpr(S);
            goto comma;
        }
        if (arr) {
            if (last > i) { /* range designator: replay the tokens for each element */
                RCC_Tok *start, *tk, *oldr, *olde;
                int n, d = 0, base = S->ntv;
                do {
                    if (S->tok.k == '(' || S->tok.k == '{' || S->tok.k == '[') d++;
                    if (S->tok.k == ')' || S->tok.k == '}' || S->tok.k == ']') d--;
                    RCC_pushtok(S, &S->tok);
                    RCC_next(S);
                } while (d || (S->tok.k != ',' && S->tok.k != '}'));
                RCC_pushtok(S, &S->tok);
                tk = start = RCC_taketoks(S, &S->tmp, base, &n);
                oldr = S->replay; /* these tokens may come from a saved function body */
                olde = S->replayend;
                for (; i <= last; i++) {
                    S->haspeek = 0;
                    S->replay = tk + 1;
                    S->replayend = start + n;
                    S->tok = *tk;
                    RCC_initelem(S, slot, t->base, off + i * esz, NULL);
                }
                i--;
                S->replay = oldr;
                S->replayend = olde;
            } else {
                RCC_initelem(S, slot, t->base, off + i * esz, NULL);
            }
        } else if (e->ty->kind == RCC_ARRAY && e->ty->oldstyle && !slot) {
            RCC_Type u = *e->ty; /* a flexible member may grow a static object */
            u.len = -1;
            RCC_initelem(S, slot, &u, off + eo, NULL);
        } else {
            RCC_initelem(S, slot, e->ty, off + eo, e->bitw >= 0 ? e : NULL);
        }
    next:
        if (arr) { i = last > i ? last + 1 : i + 1; if (i > max) max = i; }
        else f = t->kind == RCC_UNION ? NULL : RCC_nextfield(f->next);
        if (!brace && (arr ? !flexible && i >= t->len : !f)) return max;
    comma:
        if (S->tok.k != ',') {
            if (!brace) return max;
            break;
        }
        if (!brace && (RCC_peek(S) == '}' || S->peek.k == '.' || S->peek.k == '[')) return max;
        RCC_next(S);
    }
    RCC_expect(S, '}');
    return max;
}

/* Parses the initializer of a static object into a section. */
static void RCC_staticinit(RCC_State *S, RCC_Decl *d, int init) {
    RCC_Buf ib = S->ib;
    RCC_Sec *s;
    RCC_LSym *y;
    int base = S->nibrel, oldbase = S->ibbase, sec, al, i, k;
    int64_t size, n;
    size_t at;
    RCC_Node *pend = S->initpend;
    RCC_Decl *cexpr = S->cexpr;
    if (init < 2) S->initpend = NULL;
    S->cexpr = NULL;
    if (d->forced & 8) {
        if (!init) RCC_error(S, d->loc, "a constexpr object needs an initializer");
        if (RCC_quals(d->ty) & ~RCC_CONST) RCC_error(S, d->loc, "invalid qualifier for a constexpr object");
        S->cexpr = d;
    }
    S->ibbase = base;
    S->ibdesg = 0;
    memset(&S->ib, 0, sizeof S->ib);
    if (init) {
        n = RCC_initelem(S, 0, d->ty, 0, NULL);
        if (d->ty->kind == RCC_ARRAY && d->ty->len < 0) d->ty = RCC_qualify(S, RCC_arrayof(S, d->ty->base, n), d->ty->quals);
    }
    RCC_needcomplete(S, d->ty, d->loc);
    size = RCC_sizeof(S, d->ty);
    if ((int64_t)S->ib.n > size) size = (int64_t)S->ib.n;
    al = RCC_alignof(S, d->ty);
    if (d->align > al) al = d->align;
    if (al < 8 && size >= 16 && S->opt) al = 16;
    for (i = 0; i < (int)S->ib.n && !S->ib.p[i]; i++) {}
    sec = d->tls ? RCC_TDATA : (RCC_quals(d->ty) & RCC_CONST && !(RCC_quals(d->ty) & RCC_VOLATILE) && !(S->nibrel > base)) ? RCC_RODATA : RCC_DATA;
    if ((size_t)i == S->ib.n && S->nibrel == base && sec != RCC_RODATA) sec = d->tls ? RCC_TBSS : RCC_BSS;
    if (d->section) {
        for (sec = 1; sec < S->nsec; sec++) if (!strcmp(S->sec[sec].name, d->section)) break;
        if (sec == S->nsec) {
            RCC_GROW(S, S->sec, S->nsec, S->csec);
            s = &S->sec[S->nsec++];
            memset(s, 0, sizeof *s);
            s->name = d->section;
            s->flags = RCC_quals(d->ty) & RCC_CONST ? 0 : RCC_S_WRITE;
            s->align = 1;
        }
    }
    s = &S->sec[sec];
    if (al > s->align) s->align = al;
    at = RCC_ALIGN(s->d.n, (size_t)al);
    if (s->flags & RCC_S_BSS) {
        s->d.n = at + (size_t)size;
    } else {
        RCC_padto(S, &s->d, at);
        RCC_put(S, &s->d, S->ib.p, S->ib.n);
        RCC_padto(S, &s->d, at + (size_t)size);
    }
    for (i = base; i < S->nibrel; i++) RCC_addrel(S, sec, at + S->ibrel[i].off, S->ibrel[i].type, S->ibrel[i].sym, S->ibrel[i].add);
    S->nibrel = base;
    S->ibbase = oldbase;
    free(S->ib.p);
    S->ib = ib;
    S->cexpr = cexpr;
    S->initpend = init < 2 ? pend : NULL;
    k = RCC_link(S, d);
    y = &S->lsym[k];
    if (y->sec != RCC_SEC_UNDEF && y->sec != RCC_SEC_COMMON && y->sec != RCC_SEC_DYN && y->bind != RCC_WEAK)
        RCC_error(S, d->loc, "redefinition of '%s'", y->name);
    y->sec = sec;
    y->val = at;
    y->size = (uint64_t)size;
    d->defined |= 1;
    d->tentative = 0;
}

static void RCC_localinit(RCC_State *S, RCC_Decl *d, int slot) {
    RCC_Type *t = d->ty;
    int zero = 0;
    int64_t n;
    if (t->kind >= RCC_ARRAY && (S->tok.k == '{' || S->tok.k == RCC_T_STR)) {
        zero = S->f->nins;
        RCC_zero(S, slot, RCC_sizeof(S, t));
        /* find the instruction: slot address leaves may have come first */
        while (RCC_I(zero)->op != RCC_MZERO) zero++;
    }
    n = RCC_initelem(S, slot, t, 0, NULL);
    if (t->kind == RCC_ARRAY && t->len < 0) {
        d->ty = RCC_qualify(S, RCC_arrayof(S, t->base, n), t->quals);
        S->f->slot[slot].size = RCC_sizeof(S, d->ty);
        if (zero) RCC_I(zero)->imm = RCC_sizeof(S, d->ty);
    }
}

static RCC_Node *RCC_compound(RCC_State *S, RCC_Type *t, const RCC_Decl *a) {
    RCC_Decl *d;
    RCC_Region r;
    RCC_Node *n;
    RCC_since(S, S->tok.loc, 1999, 9998, 1, "a compound literal");
    if (!S->f || (a && (a->is_static || a->forced & 8))) {
        d = RCC_newdecl(S, RCC_D_VAR, NULL, t);
        d->is_static = 1;
        if (a) { d->tls = a->tls; d->forced = a->forced & 8; }
        RCC_staticinit(S, d, 1);
        n = RCC_node(S, RCC_N_VAR, d->ty, NULL, NULL);
        n->u.d = d;
        return n;
    }
    d = RCC_newdecl(S, RCC_D_LOCAL, NULL, t);
    r = RCC_region(S);
    d->slot = RCC_newslot(S, RCC_sizeof(S, t), RCC_alignof(S, t));
    {
        RCC_Node *pend = S->initpend;
        S->initpend = NULL;
        RCC_localinit(S, d, d->slot);
        S->initpend = pend;
    }
    n = RCC_endregion(S, r, RCC_slotnode(S, d->ty, d->slot), d->ty);
    n->sub = 1;
    return n;
}

/* ---- declarations ---- */

static void RCC_staticassert(RCC_State *S) {
    uint32_t loc = S->tok.loc;
    int64_t v, n;
    RCC_Type *e;
    RCC_next(S);
    RCC_expect(S, '(');
    v = RCC_constexpr(S);
    if (RCC_accept(S, ',')) {
        char *s = RCC_strlit(S, &e, &n);
        if (!v) RCC_error(S, loc, "static assertion failed: %s", s);
    } else RCC_since(S, loc, 2023, 2017, 1, "a static assertion without a message");
    if (!v) RCC_error(S, loc, "static assertion failed");
    RCC_expect(S, ')');
    RCC_expect(S, ';');
}

/* Declares a function or a variable with linkage, merging with an earlier
   declaration of the same name. */
static void RCC_setnoret(RCC_State *S, RCC_Decl *d) {
    RCC_Type *n;
    if (d->ty->noret) return;
    n = RCC_newtype(S, RCC_FUNC, NULL);
    *n = *d->ty;
    n->uq = n;
    n->ptr = NULL;
    n->noret = 1;
    d->ty = n;
}

static RCC_Decl *RCC_declare(RCC_State *S, RCC_Sym *name, RCC_Type *t, const RCC_Decl *a) {
    RCC_Decl *d = name->decl, *o = d;
    int fn = t->kind == RCC_FUNC, kind = fn ? RCC_D_FUNC : RCC_D_VAR;
    if (o && (o->scope == S->level || o->kind == kind)) {
        if (o->kind != kind || !RCC_same(o->ty, t, 0)) {
            if (o->scope == S->level && !(fn && o->kind == RCC_D_FUNC && o->ty->oldstyle && !o->ty->params)) RCC_error(S, a->loc, "conflicting types for '%s'", name->name);
            d = NULL;
        }
    }
    if (!d || d->kind != kind || (d->scope != S->level && d->scope)) {
        d = RCC_newdecl(S, kind, name, t);
        d->loc = a->loc;
        d->is_static = a->is_static;
        RCC_bind(S, name, d, 0);
    } else {
        /* a definition that still waits for its body needs the names of its own parameters */
        if (t->kind == RCC_ARRAY ? t->len >= 0 : !d->body && (!t->oldstyle || t->params)) {
            d->ty = t;
        }
        if (d->scope && !S->level) d->scope = 0;
    }
    if (a->is_inline) d->is_inline = 1;
    /* C99: unless every declaration says "inline" and none says "extern", an
       inline function has an external definition here */
    if (fn && !d->is_static && !S->level && (!a->is_inline || a->is_extern)) {
        d->is_extern = 1;
        if (d->defined & 1 && !d->gnu_inline) RCC_need(S, d);
    }
    if (a->align > d->align) d->align = a->align;
    if (a->asmname) d->asmname = a->asmname;
    if (a->section) d->section = a->section;
    if (a->alias) d->alias = a->alias;
    d->weak |= a->weak;
    d->dllexport |= a->dllexport;
    d->dllimport |= a->dllimport;
    d->hidden |= a->hidden;
    d->noinl |= a->noinl;
    d->gnu_inline |= a->gnu_inline;
    d->ctor |= a->ctor;
    d->dtor |= a->dtor;
    d->forced |= a->forced;
    d->tls |= a->tls;
    d->defined |= a->defined & 2;
    if (d->forced & 2 && fn) RCC_setnoret(S, d);
    if (d->link) {
        if (d->weak) S->lsym[d->link - 1].bind = RCC_WEAK;
        if (d->hidden) S->lsym[d->link - 1].hidden = 1;
    }
    return d;
}

/* K&R parameter declarations between the declarator and the body. */
static void RCC_knr(RCC_State *S, RCC_Type *f) {
    RCC_Field *p;
    if (S->std >= 2023) RCC_error(S, S->tok.loc, "parameters declared after the parentheses need -std=c17 or earlier");
    while (S->tok.k != '{') {
        RCC_Decl a;
        RCC_Type *base, *t;
        RCC_Sym *name;
        memset(&a, 0, sizeof a);
        base = RCC_declspec(S, &a);
        do {
            name = NULL;
            t = RCC_declarator(S, base, &name, &a);
            if (t->kind == RCC_ARRAY) t = RCC_ptrto(S, t->base);
            if (t->kind == RCC_FUNC) t = RCC_ptrto(S, t);
            for (p = f->params; p && p->name != name; p = p->next) {}
            if (!p) RCC_error(S, S->tok.loc, "declaration of something that is not a parameter");
            p->ty = t;
        } while (RCC_accept(S, ','));
        RCC_expect(S, ';');
    }
    /* callers pass float as double, and small integers as int */
}

static void RCC_typedefs(RCC_State *S, RCC_Sym *name, RCC_Type *t, RCC_Decl *a) {
    RCC_Decl *d;
    if (name->decl && name->decl->scope == S->level && (name->decl->kind != RCC_D_TYPEDEF || !RCC_same(name->decl->ty, t, 0)))
        RCC_error(S, a->loc, "conflicting types for '%s'", name->name);
    if (S->f) RCC_vmeval(S, t);
    d = RCC_newdecl(S, RCC_D_TYPEDEF, name, t);
    if (a->align) { /* an aligned typedef is a distinct type */
        RCC_Type *n = RCC_newtype(S, t->kind, NULL);
        *n = *t;
        n->ptr = NULL;
        if (t->uq == t) n->uq = n;
        n->align = a->align;
        d->ty = n;
    }
    RCC_bind(S, name, d, 0);
}

/* An integer type like t, but with the given size. */
static RCC_Type *RCC_modetype(RCC_State *S, const RCC_Type *t, int size) {
    static const uint8_t kinds[] = {RCC_SCHAR, RCC_SHORT, RCC_INT, RCC_LONG, RCC_LLONG};
    int i;
    for (i = 0; i < 5; i++) if (RCC_sizeof(S, &S->types[kinds[i]]) == size) break;
    return &S->types[kinds[i] + RCC_isunsigned(S, t)];
}

/* The start of an initializer. With 'auto', pend is all of it. */
static int RCC_hasinit(RCC_State *S, RCC_Node *pend) {
    if (!pend) return RCC_accept(S, '=');
    S->initpend = pend;
    return 2;
}

/* Parses the declaration at the current token; pre: what attributes before it said, or NULL. */
static void RCC_declaration(RCC_State *S, const RCC_Decl *pre) {
    RCC_Decl a, b, *d;
    RCC_Type *base, *t;
    RCC_Node *pend;
    RCC_Sym *name;
    int first = 1;
    if (S->tok.k == RCC_K__Static_assert) { RCC_staticassert(S); return; }
    if (S->tok.k == RCC_K_asm && !S->level) { RCC_error(S, S->tok.loc, "assembly is not supported"); return; }
    if (pre) a = *pre;
    else memset(&a, 0, sizeof a);
    base = RCC_declspec(S, &a);
    if (a.forced & 8 && (S->level || !a.is_extern)) a.is_static = 1;
    if (S->tok.k == ';') { RCC_next(S); return; }
    for (;; first = 0) {
        b = a;
        name = NULL;
        b.loc = S->tok.loc;
        t = RCC_declarator(S, base, &name, &b);
        RCC_attrs(S, &b);
        pend = NULL;
        if (b.mode == RCC_M_AUTO && b.kind < 100) {
            if (t != base || !name || S->tok.k != '=') RCC_error(S, b.loc, "'auto' needs a plain name with an initializer");
            RCC_next(S);
            if (S->tok.k == '{') RCC_error(S, b.loc, "'auto' needs an expression as its initializer");
            pend = RCC_decay(S, RCC_assign(S));
            if (pend->ty->kind == RCC_VOID) RCC_error(S, b.loc, "variable has type void");
            t = RCC_qualify(S, pend->ty->uq, base->quals);
        } else if (b.mode && b.mode != RCC_M_AUTO) t = RCC_modetype(S, t, b.mode);
        if (!name) { char s[80]; RCC_error(S, b.loc, "expected a name before %s", RCC_tokname(S, s)); }
        RCC_checkalign(S, &b, t, b.kind >= 100);
        if (b.forced & 8 && (t->kind == RCC_FUNC || b.is_extern)) RCC_error(S, b.loc, "'constexpr' does not apply here");
        if (b.kind >= 100) {
            RCC_typedefs(S, name, t, &b);
        } else if (t->kind == RCC_FUNC || b.is_extern || !S->level) {
            int fbody = 0;
            if (t->kind == RCC_FUNC && t->oldstyle == 2 && S->tok.k != ',' && S->tok.k != ';') RCC_knr(S, t);
            if (t->kind == RCC_FUNC && S->tok.k == '{' && first && !S->level) fbody = 1;
            d = RCC_declare(S, name, t, &b);
            if (fbody) {
                if (d->defined & 1) RCC_error(S, b.loc, "redefinition of '%s'", name->name);
                d->ty = t; /* its parameters have names */
                if (d->forced & 2) RCC_setnoret(S, d);
                d->loc = b.loc;
                RCC_function(S, d);
                return;
            }
            if (b.alias) { d->next = S->aliases; S->aliases = d; d->defined |= 1; }
            else if (t->kind != RCC_FUNC) {
                int i = RCC_hasinit(S, pend);
                if (i) {
                    if (S->level) RCC_error(S, S->tok.loc, "extern variable with an initializer in a block");
                    if (d->defined & 1) RCC_error(S, b.loc, "redefinition of '%s'", name->name);
                    d->ty = t;
                    RCC_staticinit(S, d, i);
                } else if (!b.is_extern && !(d->defined & 1) && !d->tentative) {
                    d->tentative = 1;
                    d->next = S->tenthead;
                    S->tenthead = d;
                }
            }
        } else if (b.is_static) {
            d = RCC_newdecl(S, RCC_D_VAR, name, t);
            d->is_static = 1;
            d->align = b.align;
            d->section = b.section;
            d->tls = b.tls;
            RCC_bind(S, name, d, 0);
            d->forced = b.forced;
            { int i = RCC_hasinit(S, pend); RCC_staticinit(S, d, i); }
        } else {
            if (name->decl && name->decl->scope == S->level && name->decl->kind != RCC_D_TYPEDEF) RCC_error(S, b.loc, "redefinition of '%s'", name->name);
            d = RCC_newdecl(S, RCC_D_LOCAL, name, t);
            d->loc = b.loc;
            RCC_vmeval(S, t);
            if (t->vla) {
                int v, s = RCC_newslot(S, 8, 8);
                S->f->slot[s].up = S->vlasp; /* leaving its scope restores the stack pointer */
                S->vlasp = s;
                RCC_store(S, RCC_I64, RCC_slotaddr(S, s), 0, RCC_op(S, RCC_GETSP, RCC_I64, 0, 0, 0), 0);
                S->f->hasalloca = 1;
                d->vla = 1;
                d->slot = RCC_newslot(S, 8, 8);
                v = RCC_op(S, RCC_ALLOCA, RCC_I64, RCC_gen(S, RCC_sizenode(S, t)), 0, 0);
                RCC_store(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, v, 0);
                RCC_bind(S, name, d, 0);
                if (S->tok.k == '=') {
                    int m[3];
                    RCC_since(S, S->tok.loc, 2023, 9998, 1, "an initializer for a variable length array");
                    RCC_next(S);
                    RCC_expect(S, '{');
                    RCC_expect(S, '}');
                    m[0] = RCC_load(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, 0);
                    m[1] = RCC_iconst(S, RCC_I32, 0);
                    m[2] = RCC_gen(S, RCC_sizenode(S, t));
                    RCC_libcalln(S, "memset", RCC_VOID, m, 3);
                }
            } else {
                int al = RCC_alignof(S, t), room = 0, init;
                if (b.align > al) al = b.align;
                d->align = b.align;
                if (S->tok.k != '=' && !pend) RCC_needcomplete(S, t, b.loc);
                if (t->kind == RCC_VOID) RCC_error(S, b.loc, "variable has type void");
                if (al > 16) { /* frames are only aligned to 16: leave room, and keep a pointer */
                    room = RCC_newslot(S, 0, 16);
                    d->slot = RCC_newslot(S, 8, 8);
                    d->vla = 1;
                    RCC_store(S, RCC_I64, RCC_slotaddr(S, d->slot), 0, RCC_bin(S, RCC_AND, RCC_I64, RCC_addk(S, RCC_slotaddr(S, room), al - 1), RCC_iconst(S, RCC_I64, -al)), 0);
                } else d->slot = RCC_newslot(S, RCC_sizeof(S, t), al < 1 ? 1 : al);
                RCC_bind(S, name, d, 0);
                init = room ? RCC_newslot(S, RCC_sizeof(S, t), 16) : d->slot;
                if (!RCC_hasinit(S, pend)) init = 0;
                else RCC_localinit(S, d, init);
                if (room) {
                    S->f->slot[room].size = RCC_sizeof(S, d->ty) + al;
                    if (init) RCC_copy(S, RCC_declref(S, d), RCC_adr(RCC_slotaddr(S, init), 0), RCC_sizeof(S, d->ty), 0);
                }
            }
        }
        if (!RCC_accept(S, ',')) break;
    }
    RCC_expect(S, ';');
}

static int RCC_localdecl(RCC_State *S) {
    RCC_Decl a, *pre = NULL;
    if (RCC_isstdattr(S)) { memset(&a, 0, sizeof a); RCC_attrs(S, &a); pre = &a; }
    if (S->tok.k == RCC_K__Static_assert) { RCC_staticassert(S); return 1; }
    if (!RCC_istype(&S->tok) && S->tok.k != RCC_K___extension__) return 0;
    if (S->tok.k == RCC_T_ID && RCC_peek(S) == ':') return 0; /* a label */
    if (S->tok.k == RCC_K___extension__) {
        RCC_peek(S);
        if (!RCC_istype(&S->peek)) return 0;
    }
    if (S->tok.k == RCC_K___attribute__ && RCC_peek(S) != '(') return 0;
    RCC_declaration(S, pre);
    return 1;
}

/* ---- statements ---- */

static int RCC_getlabel(RCC_State *S, RCC_Sym *y) {
    RCC_Label *l;
    if (y->labelfn != S->fnid) {
        RCC_GROW(S, S->labels, S->nlabels, S->clabels);
        l = &S->labels[S->nlabels];
        memset(l, 0, sizeof *l);
        l->sym = y;
        l->blk = RCC_newblk(S);
        l->loc = S->tok.loc;
        y->label = S->nlabels++;
        y->labelfn = S->fnid;
    }
    return y->label;
}

/* The block of a label whose address is taken. */
static int RCC_labeladdr(RCC_State *S, RCC_Sym *y) {
    int k = RCC_getlabel(S, y); /* may move the table */
    RCC_Label *l = &S->labels[k];
    if (!l->addrtaken) {
        l->addrtaken = 1;
        RCC_GROW(S, S->ltaken, S->nltaken, S->cltaken);
        S->ltaken[S->nltaken++] = l->blk;
    }
    return l->blk;
}

/* Restores the stack pointer when leaving scopes that hold VLAs. */
static void RCC_vlaexit(RCC_State *S, int to) {
    int s = S->vlasp;
    if (s == to) return;
    while (S->f->slot[s].up != to && S->f->slot[s].up) s = S->f->slot[s].up;
    RCC_op(S, RCC_SETSP, 0, RCC_load(S, RCC_I64, RCC_slotaddr(S, s), 0, 0), 0, 0);
}

static int RCC_casecmp(const void *a, const void *b) {
    int64_t x = ((const RCC_Case *)a)->lo, y = ((const RCC_Case *)b)->lo;
    return x < y ? -1 : x > y;
}

/* Dispatches v among sorted cases: a jump table if they are dense, otherwise
   binary search. */
static void RCC_dispatch(RCC_State *S, int v, int ty, RCC_Case *c, int n, int deflt) {
    int64_t span = (int64_t)((uint64_t)c[n - 1].hi - (uint64_t)c[0].lo);
    int i, m, next;
    if (n >= 5 && span >= 0 && span / 3 < n) {
        int tab, x = RCC_bin(S, RCC_SUB, ty, v, RCC_iconst(S, ty, c[0].lo));
        int64_t k;
        next = RCC_newblk(S);
        RCC_br(S, RCC_bin(S, RCC_GTU, RCC_I32, x, RCC_iconst(S, ty, span)), deflt, next);
        RCC_start(S, next);
        if (ty == RCC_I64) x = RCC_un(S, RCC_TRUNC, RCC_I32, x);
        tab = RCC_poolget(S, (int)span + 1);
        for (i = 0, k = c[0].lo; k <= c[n - 1].hi; k++) {
            while (c[i].hi < k) i++;
            S->f->pool[tab + (k - c[0].lo)] = k >= c[i].lo ? c[i].blk : deflt;
        }
        RCC_op(S, RCC_SWITCH, 0, x, 0, 0);
        S->f->blk[S->cur].tab = tab;
        S->f->blk[S->cur].ntab = (int)span + 1;
        S->cur = 0;
        return;
    }
    if (n <= 3) {
        for (i = 0; i < n; i++) {
            next = i + 1 < n ? RCC_newblk(S) : deflt;
            if (c[i].lo == c[i].hi) {
                RCC_br(S, RCC_bin(S, RCC_EQ, RCC_I32, v, RCC_iconst(S, ty, c[i].lo)), c[i].blk, next);
            } else {
                int x = RCC_bin(S, RCC_SUB, ty, v, RCC_iconst(S, ty, c[i].lo));
                RCC_br(S, RCC_bin(S, RCC_LEU, RCC_I32, x, RCC_iconst(S, ty, (int64_t)((uint64_t)c[i].hi - (uint64_t)c[i].lo))), c[i].blk, next);
            }
            if (next != deflt) RCC_start(S, next);
        }
        return;
    }
    m = n / 2;
    i = RCC_newblk(S);
    next = RCC_newblk(S);
    RCC_br(S, RCC_bin(S, S->sw && S->sw->ty && RCC_isunsigned(S, S->sw->ty) ? RCC_LTU : RCC_LTS, RCC_I32, v, RCC_iconst(S, ty, c[m].lo)), i, next);
    RCC_start(S, i);
    RCC_dispatch(S, v, ty, c, m, deflt);
    RCC_start(S, next);
    RCC_dispatch(S, v, ty, c + m, n - m, deflt);
}

static RCC_Node *RCC_condition(RCC_State *S) {
    RCC_Node *n;
    RCC_expect(S, '(');
    n = RCC_expr(S);
    RCC_expect(S, ')');
    return RCC_truth(S, n, n->loc);
}

/* Jumps to the case for the value in slot address sv. */
static void RCC_endswitch(RCC_State *S, RCC_Switch *sw, int sv, int ty, int end) {
    int i;
    if (!sw->deflt) sw->deflt = end;
    if (S->ncases > sw->case0) {
        RCC_Case *c = S->cases + sw->case0;
        int cnt = S->ncases - sw->case0, j = 0;
        /* sort 64-bit unsigned values as unsigned by flipping the top bit */
        int64_t flip = ty == RCC_I64 && RCC_isunsigned(S, sw->ty) ? INT64_MIN : 0;
        for (i = 0; i < cnt; i++) { c[i].lo ^= flip; c[i].hi ^= flip; }
        qsort(c, (size_t)cnt, sizeof *c, RCC_casecmp);
        for (i = 1; i < cnt; i++) if (c[i].lo <= c[i - 1].hi) RCC_error(S, S->tok.loc, "duplicate case value %lld", (long long)c[i].lo);
        for (i = 1; i < cnt; i++) { /* merge neighbours with the same target */
            if (c[i].blk == c[j].blk && c[i].lo == c[j].hi + 1) c[j].hi = c[i].hi;
            else c[++j] = c[i];
        }
        cnt = j + 1;
        for (i = 0; i < cnt; i++) { c[i].lo ^= flip; c[i].hi ^= flip; }
        RCC_dispatch(S, RCC_load(S, ty, sv, 0, 0), ty, c, cnt, sw->deflt);
    } else {
        RCC_jmp(S, sw->deflt);
    }
    S->ncases = sw->case0;
}

static void RCC_switchstmt(RCC_State *S) {
    RCC_Switch sw;
    RCC_Node *n;
    int v, sv, body, disp, end, oldbrk = S->brk, oldvla = S->brkvla, ty;
    n = RCC_promote(S, RCC_condition(S));
    if (!RCC_isint(n->ty)) RCC_error(S, n->loc, "switch value is not an integer");
    v = RCC_gen(S, n);
    ty = RCC_irty(S, n->ty);
    /* keep the value in a slot, since the dispatch code comes after the body */
    sv = RCC_slotaddr(S, RCC_newslot(S, 8, 8));
    RCC_store(S, ty, sv, 0, v, 0);
    sw.up = S->sw;
    sw.case0 = S->ncases;
    sw.deflt = 0;
    sw.ty = n->ty;
    S->sw = &sw;
    disp = RCC_newblk(S);
    end = RCC_newblk(S);
    body = RCC_newblk(S);
    RCC_jmp(S, disp);
    S->brk = end;
    S->brkvla = S->vlasp;
    RCC_start(S, body);
    RCC_stmt(S, NULL);
    if (S->cur) RCC_jmp(S, end);
    RCC_start(S, disp);
    RCC_endswitch(S, &sw, sv, ty, end);
    S->sw = sw.up;
    S->brk = oldbrk;
    S->brkvla = oldvla;
    RCC_start(S, end);
}

static void RCC_retval(RCC_State *S, RCC_Node *n);

/* Is it cheap and safe to generate this condition twice? */
static int RCC_dupcond(const RCC_Node *n, int *budget) {
    if (!n) return 1;
    if (--*budget < 0) return 0;
    if (n->op < 128) return RCC_dupcond(n->a, budget) && RCC_dupcond(n->b, budget);
    switch (n->op) {
    case RCC_N_CONST: case RCC_N_FCONST: case RCC_N_VAR: case RCC_N_SLOT: return 1;
    case RCC_N_DEREF: case RCC_N_MEMBER: case RCC_N_CAST: case RCC_N_ADDR: case RCC_N_LNOT: return RCC_dupcond(n->a, budget);
    case RCC_N_LAND: case RCC_N_LOR: return RCC_dupcond(n->a, budget) && RCC_dupcond(n->b, budget);
    default: return 0;
    }
}

static void RCC_loop(RCC_State *S, RCC_Node *cond, RCC_Node *inc, int first) {
    int body = RCC_newblk(S), cont = RCC_newblk(S), end = RCC_newblk(S), test = cont, budget = 24;
    int ob = S->brk, oc = S->cont, vb = S->brkvla, vc = S->contvla;
    if (inc) test = RCC_newblk(S);
    if (!first && cond && !(cond->op == RCC_N_CONST && cond->u.i)) {
        /* test before entering when that is cheap, so the loop has one jump */
        if (S->opt && RCC_dupcond(cond, &budget)) RCC_gencond(S, cond, body, end);
        else RCC_jmp(S, test);
    } else {
        RCC_jmp(S, body);
    }
    RCC_start(S, body);
    S->brk = end;
    S->cont = cont;
    S->brkvla = S->contvla = S->vlasp;
    RCC_stmt(S, NULL);
    if (first) { /* do ... while (cond); */
        if (S->tok.k != RCC_K_while) RCC_error(S, S->tok.loc, "expected 'while' after do body");
        RCC_next(S);
        cond = RCC_condition(S);
        RCC_expect(S, ';');
    }
    if (S->cur) RCC_jmp(S, cont);
    RCC_start(S, cont);
    if (inc) {
        RCC_gen(S, inc);
        RCC_jmp(S, test);
        RCC_start(S, test);
    }
    if (cond) RCC_gencond(S, cond, body, end);
    else RCC_jmp(S, body);
    RCC_start(S, end);
    S->brk = ob;
    S->cont = oc;
    S->brkvla = vb;
    S->contvla = vc;
}

/* The start of an asm statement. There is no assembler: only an empty template,
   breakpoints and hints are understood; others are an error if the function is needed. */
static void RCC_asmstart(RCC_State *S) {
    RCC_Type *e;
    int64_t n;
    uint32_t loc = S->tok.loc;
    const char *s;
    RCC_next(S);
    while (S->tok.k == RCC_K_volatile || S->tok.k == RCC_K_inline || S->tok.k == RCC_K_goto) RCC_next(S);
    RCC_expect(S, '(');
    s = RCC_strlit(S, &e, &n);
    while (*s == ' ' || *s == '\t' || *s == '\n') s++;
    if (!strncmp(s, "int3", 4) || !strncmp(s, "int $3", 6)) RCC_op(S, RCC_TRAP, 0, 0, 0, 1);
    else if (*s && strcmp(s, "nop") && strcmp(s, "pause") && strcmp(s, "yield")) S->f->asmloc = loc;
}

static void RCC_asmstmt(RCC_State *S) {
    RCC_Type *e;
    int64_t n;
    const char *s;
    RCC_Node *out[8];
    int nout = 0, sect;
    RCC_asmstart(S);
    /* An empty template is a compiler barrier. Inputs tied to an output, as in
       asm("" : "=r"(x) : "0"(y)), act as assignments. */
    for (sect = 0; S->tok.k == ':'; sect++) {
        RCC_next(S);
        while (S->tok.k == RCC_T_STR || S->tok.k == '[') {
            RCC_Node *x;
            if (RCC_accept(S, '[')) { RCC_next(S); RCC_expect(S, ']'); }
            s = RCC_strlit(S, &e, &n);
            if (sect < 2) {
                RCC_expect(S, '(');
                x = RCC_expr(S);
                RCC_expect(S, ')');
                if (!sect && nout < 8) out[nout++] = x;
                if (sect && *s >= '0' && *s < '0' + nout) RCC_gen(S, RCC_node(S, RCC_N_ASSIGN, out[*s - '0']->ty, out[*s - '0'], RCC_cast(S, RCC_decay(S, x), out[*s - '0']->ty)));
                else if (sect == 0 && *s == '+') RCC_genaddr(S, x);
            }
            if (!RCC_accept(S, ',')) break;
        }
    }
    RCC_expect(S, ')');
    RCC_expect(S, ';');
    RCC_op(S, RCC_FENCE, 0, 0, 0, 1);
}

static void RCC_stmt(RCC_State *S, RCC_Node **last);

/* What follows a label: a statement, or from C23 on also a declaration or nothing. */
static void RCC_labeled(RCC_State *S, RCC_Node **last) {
    uint32_t loc = S->tok.loc;
    if (S->tok.k == '}') RCC_since(S, loc, 2023, 2023, 1, "a label at the end of a block");
    else if (RCC_localdecl(S)) RCC_since(S, loc, 2023, 2023, 1, "a label before a declaration");
    else RCC_stmt(S, last);
}

/* last: receives the final expression of a statement expression. */
static void RCC_stmt(RCC_State *S, RCC_Node **last) {
    RCC_Node *n, *c;
    int b, e, k, base;
    uint32_t loc = S->tok.loc;
    if (RCC_deep(S)) RCC_error(S, loc, "too deeply nested");
    switch (S->tok.k) {
    case '[':
        if (!RCC_isstdattr(S)) break;
        RCC_attrs(S, NULL);
        RCC_stmt(S, last);
        return;
    case ';': RCC_next(S); return;
    case '{':
        base = S->nscope;
        k = S->vlasp;
        S->level++;
        RCC_block(S, NULL);
        S->level--;
        RCC_unbind(S, base);
        if (S->vlasp != k) { if (S->cur) RCC_vlaexit(S, k); S->vlasp = k; }
        return;
    case RCC_K_if:
        RCC_next(S);
        n = RCC_condition(S);
        b = RCC_newblk(S);
        e = RCC_newblk(S);
        RCC_gencond(S, n, b, e);
        RCC_start(S, b);
        RCC_stmt(S, NULL);
        if (S->tok.k == RCC_K_else) {
            RCC_next(S);
            k = RCC_newblk(S);
            if (S->cur) RCC_jmp(S, k);
            RCC_start(S, e);
            RCC_stmt(S, NULL);
            e = k;
        }
        if (S->cur) RCC_jmp(S, e);
        RCC_start(S, e);
        return;
    case RCC_K_while:
        RCC_next(S);
        n = RCC_condition(S);
        RCC_loop(S, n, NULL, 0);
        return;
    case RCC_K_do:
        RCC_next(S);
        RCC_loop(S, NULL, NULL, 1);
        return;
    case RCC_K_for:
        RCC_next(S);
        RCC_expect(S, '(');
        base = S->nscope;
        k = S->vlasp;
        S->level++;
        loc = S->tok.loc;
        if (RCC_localdecl(S)) RCC_since(S, loc, 1999, 1998, 0, "a declaration in 'for'");
        else {
            if (S->tok.k != ';') RCC_gen(S, RCC_expr(S));
            RCC_expect(S, ';');
        }
        n = c = NULL;
        if (S->tok.k != ';') { n = RCC_expr(S); n = RCC_truth(S, n, n->loc); }
        RCC_expect(S, ';');
        if (S->tok.k != ')') c = RCC_expr(S);
        RCC_expect(S, ')');
        RCC_loop(S, n, c, 0);
        S->level--;
        RCC_unbind(S, base);
        S->vlasp = k;
        return;
    case RCC_K_switch: RCC_next(S); RCC_switchstmt(S); return;
    case RCC_K_case: case RCC_K_default:
        if (!S->sw) RCC_error(S, loc, "case label outside a switch");
        k = S->tok.k;
        RCC_next(S);
        b = RCC_newblk(S);
        if (k == RCC_K_case) {
            RCC_Case cs;
            cs.lo = RCC_constexpr(S);
            cs.hi = RCC_accept(S, RCC_T_ELLIPSIS) ? RCC_constexpr(S) : cs.lo;
            cs.lo = RCC_irty(S, S->sw->ty) == RCC_I32 ? RCC_wrap(S, S->sw->ty, cs.lo) : cs.lo;
            cs.hi = RCC_irty(S, S->sw->ty) == RCC_I32 ? RCC_wrap(S, S->sw->ty, cs.hi) : cs.hi;
            cs.blk = b;
            /* consecutive labels share one block */
            if (S->ncases > S->sw->case0 && S->cur && !S->f->blk[S->cur].first && S->cases[S->ncases - 1].blk == S->cur) cs.blk = S->cur;
            if (RCC_isunsigned(S, S->sw->ty) ? (uint64_t)cs.lo <= (uint64_t)cs.hi : cs.lo <= cs.hi) {
                RCC_GROW(S, S->cases, S->ncases, S->ccases);
                S->cases[S->ncases++] = cs;
            }
            b = cs.blk;
        } else {
            if (S->sw->deflt) RCC_error(S, loc, "two default labels in one switch");
            S->sw->deflt = b;
        }
        RCC_expect(S, ':');
        if (b != S->cur) {
            if (S->cur) RCC_jmp(S, b);
            RCC_start(S, b);
        }
        RCC_labeled(S, last);
        return;
    case RCC_K_break: case RCC_K_continue:
        b = S->tok.k == RCC_K_break ? S->brk : S->cont;
        if (!b) RCC_error(S, loc, "break or continue outside a loop");
        RCC_vlaexit(S, S->tok.k == RCC_K_break ? S->brkvla : S->contvla);
        RCC_next(S);
        RCC_jmp(S, b);
        RCC_expect(S, ';');
        return;
    case RCC_K_goto:
        RCC_next(S);
        if (RCC_accept(S, '*')) {
            n = RCC_decay(S, RCC_expr(S));
            RCC_op(S, RCC_IGOTO, 0, RCC_gen(S, n), 0, 0);
            S->cur = 0;
        } else {
            if (S->tok.k != RCC_T_ID) RCC_error(S, loc, "expected a label");
            k = RCC_getlabel(S, S->tok.u.id); /* may move S->labels */
            if (S->labels[k].defined && S->labels[k].vla != S->vlasp) RCC_vlaexit(S, S->labels[k].vla);
            RCC_jmp(S, S->labels[k].blk);
            RCC_next(S);
        }
        RCC_expect(S, ';');
        return;
    case RCC_K_return:
        RCC_next(S);
        n = S->tok.k == ';' ? NULL : RCC_expr(S);
        if (n && S->curfn->ty->base->kind == RCC_VOID && n->ty->kind != RCC_VOID) RCC_warn(S, loc, "return with a value in a void function");
        if (!n && S->curfn->ty->base->kind != RCC_VOID) RCC_warn(S, loc, "return without a value");
        RCC_retval(S, n);
        RCC_expect(S, ';');
        return;
    case RCC_K_asm: RCC_asmstmt(S); return;
    case RCC_K___attribute__: RCC_attrs(S, NULL); RCC_accept(S, ';'); return;
    case RCC_K___label__:
        while (S->tok.k != ';') RCC_next(S);
        RCC_next(S);
        return;
    case RCC_T_ID:
        if (RCC_peek(S) == ':') {
            RCC_Label *l;
            k = RCC_getlabel(S, S->tok.u.id);
            l = &S->labels[k];
            if (l->defined) RCC_error(S, loc, "duplicate label '%s'", l->sym->name);
            l->defined = 1;
            l->vla = S->vlasp;
            b = l->blk;
            RCC_next(S);
            RCC_next(S);
            if (S->cur) RCC_jmp(S, b);
            RCC_start(S, b);
            RCC_attrs(S, NULL);
            RCC_labeled(S, last);
            return;
        }
    }
    n = RCC_expr(S);
    RCC_expect(S, ';');
    if (last && S->tok.k == '}') { *last = n; return; }
    RCC_gen(S, n);
}

/* { ... }, without opening a scope. */
static void RCC_block(RCC_State *S, RCC_Node **last) {
    int seen = 0;
    RCC_expect(S, '{');
    while (S->tok.k != '}') {
        if (S->tok.k == RCC_T_EOF) RCC_error(S, S->tok.loc, "expected '}' at end of input");
        {
            uint32_t loc = S->tok.loc;
            if (!RCC_localdecl(S)) { RCC_stmt(S, last); seen = 1; }
            else if (seen) RCC_since(S, loc, 1999, 1998, 1, "a declaration after a statement");
        }
    }
    RCC_next(S);
}

/* ---- functions ---- */

static void RCC_retval(RCC_State *S, RCC_Node *n) {
    RCC_Type *t = S->curfn->ty->base;
    RCC_Pass p;
    RCC_Ins r;
    int v = 0, i, vals[4];
    memset(&r, 0, sizeof r);
    r.op = RCC_RET;
    if (n && t->kind == RCC_VOID) { RCC_gen(S, n); n = NULL; }
    if (n) {
        n = RCC_coerce(S, n, t, "return");
        v = RCC_gen(S, n);
        RCC_passret(S, t, &p);
        if (p.ref) {
            int d = RCC_load(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, 0);
            RCC_genstore(S, RCC_adr(d, 0), t, v);
            r.b = S->f->narg;
            r.c = 1;
            RCC_newarg(S, d, 0, RCC_I64, 0);
            RCC_use(S, d);
        } else {
            if (RCC_isrec(t)) {
                int tmp = v, o = 0;
                int64_t sz = RCC_sizeof(S, t);
                if (sz & 7) { /* load whole registers from a padded copy */
                    tmp = RCC_slotaddr(S, RCC_newslot(S, RCC_ALIGN(sz, (int64_t)8), 8));
                    RCC_copy(S, RCC_adr(tmp, 0), RCC_adr(v, 0), sz, 0);
                }
                for (i = 0; i < p.n; i++) vals[i] = RCC_load(S, p.p[i].ty, tmp, p.p[i].off + o, 0);
            } else {
                vals[0] = v;
            }
            r.b = S->f->narg;
            r.c = p.n;
            for (i = 0; i < p.n; i++) {
                RCC_newarg(S, vals[i], p.p[i].reg, RCC_I(vals[i])->ty, 0);
                RCC_use(S, vals[i]);
            }
        }
    }
    RCC_raw(S, &r);
    S->cur = 0;
}

static int RCC_param(RCC_State *S, int ty, int reg, int idx, int off) {
    RCC_Ins t;
    memset(&t, 0, sizeof t);
    t.op = RCC_PARAM;
    t.ty = (uint8_t)RCC_valty(ty);
    t.imm = reg;
    t.depth = (uint16_t)idx; /* parameter number and byte offset, for the inliner */
    t.b = 0;
    t.pad = (uint8_t)off;
    return RCC_raw(S, &t);
}

/* Receives the parameters: first every register, then the stores. */
static void RCC_params_in(RCC_State *S, RCC_Decl *d) {
    RCC_Type *ft = d->ty;
    RCC_PassState ps = {0, 0, 0};
    RCC_Pass r, *pp;
    RCC_Field *p;
    RCC_Decl *v;
    int n = 0, i, j, (*regs)[4];
    for (p = RCC_PARMS(d); p; p = p->next) n++;
    pp = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *pp);
    regs = RCC_alloc(S, &S->tmp, (size_t)(n + 1) * sizeof *regs);
    RCC_passret(S, ft->base, &r);
    S->retslot = 0;
    if (r.ref) {
        int reg = RCC_sretreg(S);
        if (reg < 0) { reg = S->os == RCC_WINDOWS ? 1 : 7; ps.gp = 1; }
        S->retslot = RCC_newslot(S, 8, 8);
        regs[n][0] = RCC_param(S, RCC_I64, reg, 0xffff, 0);
    }
    for (p = RCC_PARMS(d), i = 0; p; p = p->next, i++) {
        RCC_Type *t = p->ty;
        if (ft->oldstyle && t->kind == RCC_FLOAT) t = &S->types[RCC_DOUBLE];
        RCC_pass(S, t, 0, &ps, &pp[i]);
        for (j = 0; j < pp[i].n; j++) regs[i][j] = RCC_param(S, pp[i].p[j].ty, pp[i].p[j].reg, i, pp[i].p[j].off);
    }
    if (S->retslot) RCC_store(S, RCC_I64, RCC_slotaddr(S, S->retslot), 0, regs[n][0], 0);
    for (p = RCC_PARMS(d), i = 0; p; p = p->next, i++) {
        int64_t sz = RCC_sizeof(S, p->ty);
        int rec = RCC_isrec(p->ty), knrf = ft->oldstyle && p->ty->kind == RCC_FLOAT;
        v = p->d ? p->d : RCC_newdecl(S, RCC_D_LOCAL, p->name, p->ty);
        v->vla = 0;
        v->scope = 1;
        if (pp[i].ref) v->vla = 1; /* the slot holds a pointer to the object */
        if (pp[i].stack >= 0) {
            v->slot = RCC_newslot(S, pp[i].ref ? 8 : sz, 8);
            S->f->slot[v->slot].fixed = 1;
            S->f->slot[v->slot].off = pp[i].stack;
        } else {
            v->slot = RCC_newslot(S, pp[i].ref ? 8 : rec ? RCC_ALIGN(sz, (int64_t)8) : sz, rec || pp[i].ref ? 8 : RCC_alignof(S, p->ty));
            for (j = 0; j < pp[i].n; j++) {
                int mt = pp[i].ref || rec ? pp[i].p[j].ty : RCC_memty(S, p->ty), x = regs[i][j];
                if (knrf) { x = RCC_convert(S, x, &S->types[RCC_DOUBLE], p->ty); mt = RCC_F32; }
                RCC_store(S, mt, RCC_slotaddr(S, v->slot), pp[i].p[j].off, x, 0);
            }
        }
        if (knrf && pp[i].stack >= 0) {
            int s = RCC_newslot(S, 4, 4);
            RCC_store(S, RCC_F32, RCC_slotaddr(S, s), 0, RCC_convert(S, RCC_load(S, RCC_F64, RCC_slotaddr(S, v->slot), 0, 0), &S->types[RCC_DOUBLE], p->ty), 0);
            v->slot = s;
        }
        if (p->name) RCC_bind(S, p->name, v, 0);
    }
    for (p = RCC_PARMS(d); p; p = p->next) RCC_vmeval(S, p->ty);
    S->f->variadic = ft->variadic;
    S->f->vaoff_gp = ps.gp * 8;
    S->f->vaoff_fp = S->arch == RCC_X64 ? 48 + ps.fp * 16 : ps.fp * 16;
    S->f->vaoff_stk = S->os == RCC_WINDOWS ? ps.gp * 8 : RCC_ALIGN(ps.stk, 8);
}

static void RCC_emitfunc(RCC_State *S, RCC_Decl *d, RCC_Func *f);
static void RCC_optimize(RCC_State *S, RCC_Func *f);

/* Parses and compiles a function body; the current token is its '{'. */
static void RCC_body(RCC_State *S, RCC_Decl *d) {
    RCC_Func *f;
    int i;
    f = S->f = RCC_newfunc(S, d);
    S->fnid++;
    S->curfn = d;
    S->brk = S->cont = S->vlasp = S->brkvla = S->contvla = 0;
    S->nlabels = S->ncases = S->nltaken = 0;
    S->sw = NULL;
    S->level = 1;
    f->entry = f->tail = S->cur = RCC_newblk(S);
    { RCC_Field *p; for (p = d->ty->params; p; p = p->next) if (!p->name) RCC_since(S, p->loc, 2023, 1998, 1, "a parameter without a name"); }
    RCC_params_in(S, d);
    RCC_block(S, NULL);
    if (S->cur) {
        if (d->ty->base->kind == RCC_VOID || !strcmp(d->name->name, "main")) {
            RCC_retval(S, d->ty->base->kind == RCC_INT ? RCC_num(S, &S->types[RCC_INT], 0) : NULL);
        } else { /* falling off the end returns garbage, but must return */
            RCC_op(S, RCC_RET, 0, 0, 0, 0);
            S->cur = 0;
        }
    }
    for (i = 0; i < S->nlabels; i++)
        if (!S->labels[i].defined) RCC_error(S, S->labels[i].loc, "undefined label '%s'", S->labels[i].sym->name);
    if (S->nltaken) { /* every computed goto can reach every label whose address was taken */
        int tab = RCC_poolget(S, S->nltaken);
        for (i = 0; i < S->nltaken; i++) { S->f->pool[tab + i] = S->ltaken[i]; S->f->blk[S->ltaken[i]].addrtaken = 1; }
        for (i = 1; i < f->nblk; i++)
            if (f->blk[i].last && f->ins[f->blk[i].last].op == RCC_IGOTO) { f->blk[i].tab = tab; f->blk[i].ntab = S->nltaken; }
    }
    S->level = 0;
    RCC_unbind(S, 0);
    S->curfn = NULL;
    S->f = NULL;
    if (S->opt) RCC_optimize(S, f);
    /* Functions that may never be called wait until something needs them. */
    if (S->opt && (d->is_static || (d->is_inline && !d->is_extern)) && !d->used && !(d->defined & 2) && !d->ctor && !d->dtor) {
        d->fn = f;
    } else {
        RCC_emitfunc(S, d, f);
        if (S->opt && f->size && !d->noinl && !d->weak && !(S->pic && !d->is_static && !d->hidden)) d->fn = f;
        else RCC_dropfunc(S, f, 0);
    }
    if (d->fn) { d->fnnext = S->fnhead; S->fnhead = d; }
    RCC_reset(&S->tmp);
}

/* Compiles a function whose tokens were saved. */
static void RCC_savedbody(RCC_State *S, RCC_Decl *d, RCC_Tok *t, int n) {
    RCC_Tok tok = S->tok, peek = S->peek, *replay = S->replay, *replayend = S->replayend;
    int haspeek = S->haspeek;
    S->replay = t + 1;
    S->replayend = t + n;
    S->tok = *t;
    S->haspeek = 0;
    RCC_body(S, d);
    S->tok = tok;
    S->peek = peek;
    S->haspeek = haspeek;
    S->replay = replay;
    S->replayend = replayend;
}

/* The optimizer wants to see inline functions before their callers: compiles
   those that a function body mentions. */
static void RCC_prescan(RCC_State *S, const RCC_Tok *t, int n) {
    RCC_Decl *d;
    RCC_Tok *b;
    for (; n--; t++) {
        if (t->k != RCC_T_ID || (d = t->u.id->decl) == NULL || d->kind != RCC_D_FUNC || !d->body) continue;
        b = d->body;
        d->body = NULL;
        S->nlazy--;
        RCC_prescan(S, b, d->nbody);
        RCC_savedbody(S, d, b, d->nbody);
    }
}

static void RCC_function(RCC_State *S, RCC_Decl *d) {
    int base = S->ntv, depth = 0, n, now;
    RCC_Tok *t;
    RCC_Field *p;
    d->defined |= 1;
    if (d->gnu_inline) d->is_extern = 0;
    for (p = d->ty->params; p && !(p->ty->kind == RCC_PTR && p->ty->base->vla); p = p->next) {}
    now = p || !(d->is_inline || (d->is_static && d->forced & 1)) || d->is_extern;
    if (now && !(S->opt && S->nlazy)) {
        if (d->is_extern || d->used) RCC_link(S, d);
        RCC_body(S, d);
        return;
    }
    /* an inline function is not even parsed until something uses it */
    do {
        if (S->tok.k == '{') depth++;
        if (S->tok.k == '}') depth--;
        if (S->tok.k == RCC_T_EOF) RCC_error(S, d->loc, "function body is not closed");
        RCC_pushtok(S, &S->tok);
        if (depth || S->tok.k != '}') RCC_next(S);
    } while (depth);
    t = RCC_taketoks(S, now ? &S->bodytoks : &S->perm, base, &n);
    if (now) {
        RCC_prescan(S, t, n);
        if (d->is_extern || d->used) RCC_link(S, d);
        RCC_savedbody(S, d, t, n);
        RCC_reset(&S->bodytoks);
        RCC_next(S);
        return;
    }
    d->body = t;
    d->nbody = n;
    S->nlazy++;
    if (d->used) { d->next = S->pending; S->pending = d; }
    RCC_next(S);
}

/* Compiles the current translation unit. */
static void RCC_unit(RCC_State *S) {
    RCC_Decl *d;
    int i;
    S->level = 0;
    S->nscope = 0;
    S->nlazy = 0;
    S->pending = S->tenthead = S->fnhead = S->aliases = NULL;
    S->f = NULL;
    RCC_next(S);
    while (S->tok.k != RCC_T_EOF) {
        if (RCC_accept(S, ';')) continue;
        RCC_declaration(S, NULL);
        RCC_reset(&S->tmp);
    }
    for (d = S->aliases; d; d = d->next) { /* aliases of functions that are not written yet wait for them */
        RCC_Decl *to = RCC_intern(S, d->alias)->decl;
        if (!to) RCC_error(S, d->loc, "alias of unknown symbol '%s'", d->alias);
        RCC_need(S, to);
    }
    for (d = S->tenthead; d; d = d->next)
        if (!(d->defined & 1)) {
            if (d->ty->kind == RCC_ARRAY && d->ty->len < 0) d->ty = RCC_arrayof(S, d->ty->base, 1);
            RCC_staticinit(S, d, 0);
        }
    while ((d = S->pending) != NULL) {
        S->pending = d->next;
        if (d->body) {
            RCC_Tok *t = d->body;
            d->body = NULL;
            if (S->opt) RCC_prescan(S, t, d->nbody);
            RCC_savedbody(S, d, t, d->nbody);
        } else if (d->fn && !(d->defined & 4)) {
            RCC_emitfunc(S, d, d->fn);
        }
    }
    for (d = S->aliases; d; d = d->next) {
        int from = RCC_link(S, RCC_intern(S, d->alias)->decl), to = RCC_link(S, d);
        S->lsym[to].sec = S->lsym[from].sec;
        S->lsym[to].val = S->lsym[from].val;
        S->lsym[to].size = S->lsym[from].size;
    }
    while ((d = S->fnhead) != NULL) {
        S->fnhead = d->fnnext;
        RCC_dropfunc(S, d->fn, 0);
        d->fn = NULL;
    }
    for (i = 0; i < S->nlsym; i++) S->lsym[i].decl = NULL;
}
