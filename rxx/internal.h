/* Declarations of r++, the C++17 front end. It uses the sources of rcc
   unchanged, with the extension points of src/internal.h filled in here.

   How it works: the whole file is preprocessed into one token array first.
   The parser can therefore look ahead and go back freely, and a template or an
   inline function is just a position in that array, which is parsed when the
   function or class is needed, with the template's parameters bound to the
   arguments. Types are unique, so comparing them means comparing pointers. */
#ifndef RCC_RXX_INTERNAL_H
#define RCC_RXX_INTERNAL_H

#include <setjmp.h>
#include <stdint.h>

struct RCC_Scp; struct RCC_Tmpl; struct RCC_Targ; struct RCC_Cls; struct RCC_Name; struct RCC_Lctx;
struct RCC_Clean; struct RCC_CRel; struct RCC_Soft; struct RCC_Spec; struct RCC_XState; struct RCC_Lam; struct RCC_Fn; struct RCC_Eh;

#define RCC_CXX(S) ((S)->x)
#define RCC_EXT_TYPE \
    uint8_t ref;            /* a reference is a pointer with 1 (&) or 2 (&&) here */ \
    uint8_t xk;             /* RCC_XK_*: what this type really is */ \
    uint8_t dep;            /* depends on a template parameter */ \
    uint8_t scoped, fixed;  /* enumerations; scoped on function types: noexcept */ \
    uint8_t fq;             /* function types: cv of *this, and 4 for &, 8 for && */ \
    uint8_t pack; \
    int idx; uint32_t id; \
    RCC_Type *cls;          /* the class of a member pointer; the scope of a dependent name */ \
    RCC_Type *lref, *rref, *cv[4], *hnext, *under; \
    RCC_Decl *td;           /* the declaration of a class or enumeration */ \
    RCC_Sym *nm;            /* a dependent name */ \
    struct RCC_Targ *args; int nargs;
#define RCC_EXT_REC struct RCC_Cls *cls;
#define RCC_EXT_SYM uint8_t con; /* there is a concept with this name */
#define RCC_EXT_FIELD \
    RCC_Tok *def;           /* default argument, or default member initializer */ \
    uint8_t pack, acc, mut, isbase, nua; \
    int npack;
#define RCC_EXT_DECL \
    struct RCC_Scp *sc;     /* where it was declared */ \
    struct RCC_Lctx *lc;    /* local names: the function they belong to */ \
    RCC_Sym *cleanup;       /* __attribute__((cleanup(f))) */ \
    int64_t vecsize;        /* __attribute__((vector_size(n))), or -1: depends on a parameter */ \
    struct RCC_Lctx *blc;   /* functions: the set for the first compilation */ \
    struct RCC_Tmpl *tm;    /* a template */ \
    struct RCC_Tmpl *from; struct RCC_Targ *targs; int ntargs; /* a specialization */ \
    RCC_Field *parms, *fld; \
    struct RCC_Scp *ns;     /* namespaces: the scope */ \
    RCC_Decl **elems; int nelem; /* packs; functions: their parameter packs */ \
    RCC_Decl **vars, *prim; /* constructors and destructors: their variants */ \
    RCC_Tok *start, *btok, *nxtok; /* declaration, body, and noexcept operand */ \
    struct RCC_Lam *lam;    /* the lambda whose operator() this is */ \
    RCC_Node *init;         /* template value arguments, captures */ \
    RCC_Func *cfn;          /* IR for constant evaluation */ \
    uint8_t eltwise;        /* ... without the vector instructions there could be */ \
    struct RCC_Eh *eh;      /* handlers and landing pads */ \
    RCC_Func *ir; struct RCC_Eh *ireh; /* the function while the optimizer has it */ \
    uint8_t irdone, calm;   /* 1 optimized, 2 written; throws nothing */ \
    RCC_Decl *inherit, *alt; /* inherited constructor; complete/base variants */ \
    RCC_Decl *bind;         /* a static reference to an element of this tuple */ \
    int outslot, outfn;     /* a variable of an enclosing function in a constant expression */ \
    char *cbuf;             /* constant value, as bytes in memory */ \
    char *cmem;             /* the variable during constant evaluation */ \
    uint8_t temp, named, friendof; \
    uint8_t foreign; int mod; /* another module's file has the definition; the module it belongs to */ \
    struct RCC_CRel *crel;  /* ... and the addresses in it */ \
    struct RCC_Tags *tags;  /* __attribute__((abi_tag("x"))) */ \
    uint8_t ck;             /* constructors: 9 default, 10 copy, 11 move */ \
    uint8_t final_, acc, virt, pure, del, dflt, expl, cexpr, meth, stat, xobj /* 'this' is its first parameter */, sp, nothrow, linkc, building, inst, isref, mut, \
            ovr, implicit, implicit2, oml, cdyn, variant, cstate, autoret, nua, blk, fquse, isfriend, inlvar, inclass, extinst, tmplt; \
    int vidx; \
    uint8_t cmpst;          /* see RCC_xcheckcmp */ \
    uint8_t stay;           /* all temporaries in its initializer live as long as it does */ \
    RCC_Tok *contok; struct RCC_Field *conparms; /* pre(...) and post(...), and the parameters where they were written */ \
    uint8_t twice;          /* another '_' in the same scope */ \
    uint8_t imm;            /* functions: consteval; variables: constinit */ \
    RCC_Tok *reqtok; uint8_t reqst; struct RCC_Norm *norm; /* functions: the requires-clause; 1 satisfied, 2 not */ \
    struct RCC_Co *co;      /* f.destroy: the coroutine */ \
    uint8_t saveall; /* changes no register but the one with its result */ \
    RCC_Type *autoty;       /* the return type as written, if it was worked out from the body */ \
    RCC_Type *under;        /* thunks: the promised result; type information: the type */ \
    uint8_t intl;           /* 1: visible to other files, 2: not */
#define RCC_EXT_STATE struct RCC_XState *x; int cxxstd, cxxstrict, cxxinc[2], consem; /* -std for C++; consem: 1 ignore, 2 observe, 3 enforce, 4 quick_enforce; 0: the default */
#define RCC_EXT_GEN(S, n) RCC_xgen(S, n)
#define RCC_EXT_BIN(S, n, op, ty, a, b) ((S)->x && (S)->x->fn.ev ? RCC_xcheckedbin(S, n, op, ty, a, b) : RCC_bin(S, op, ty, a, b))
#define RCC_EXT_VECTORS 1
#define RCC_EXT_VECTY(S, t) ((t)->xk == RCC_XK_VEC ? RCC_xvecty(S, t) : 0)
#define RCC_EXT_WIDE(S, t) (RCC_xwide(S, t) ? RCC_WIDE : 0)
#define RCC_EXT_HEADER(S, dir, name, len) ((dir) >= (S)->cxxinc[0] ? RCC_xheader(S, name, len) : NULL)
#define RCC_EXT_NOFOLD(S, op, t, x, y) ((S)->x && RCC_xoverflows(S, op, t, x, y))
#define RCC_EXT_ADDR(S, n, a) RCC_xgenaddr(S, n, a)
#define RCC_EXT_LOCAL(S, d) if ((d)->cbuf && (S)->x->fn.inceval) return RCC_adr(RCC_xconstlocal(S, d), 0);
#define RCC_EXT_TLS(S, d) { int w_ = RCC_xtlsinit(S, d); if (w_) return RCC_adr(w_, 0); }
/* Windows: data that may be in a DLL, or be missing, is reached by way of a pointer */
#define RCC_EXT_CELL(y) ((y)->sec == RCC_SEC_UNDEF && (((y)->bind == RCC_WEAK && !((y)->decl && (y)->decl->weak == 1)) || ((y)->type != RCC_ST_FUNC && !((y)->decl && ((y)->decl->defined & 1 || (y)->decl->weak == 1) && !(y)->decl->gnu_inline))))
#define RCC_EXT_UNWIND 1 /* Windows: keep the unwind tables of object files */
#define RCC_EXT_SPLIT(S) RCC_xcoffsplit(S);
#define RCC_EXT_COFFSECS(S, sym, str, n) RCC_xcoffsecs(S, sym, str, n)
#define RCC_EXT_WINDEFS "#define END RCC_threadend()\nvoid RCC_threadend(void);\n"
#define RCC_EXT_WINSTART(S) RCC_xwinboot(S);
#define RCC_EXT_PDATA(S, h, base) RCC_xpdata(S, h, base);
#define RCC_EXT_SAVES(d) ((d)->saveall ? (uint64_t)0xffff00ff << 32 | 0xfffe : 0) /* all of x1 to x15 and the floating-point registers */
#define RCC_EXT_ERROR(S) RCC_xonerror(S)
#define RCC_EXT_LEX(S, t, s, p) RCC_xlex(S, t, s, p)
#define RCC_EXT_CALLED(S, noret) RCC_xcalled(S, noret)
#define RCC_EXT_LOAD(S, n) if (S->x && n->op == RCC_N_VAR && n->ty->quals & RCC_CONST && !S->x->fn.inceval) { RCC_Node *k_ = RCC_xconstvar(S, n); if (k_ != n) return RCC_gen(S, k_); }
#define RCC_EXT_COERCE(S, n, t) ((S)->x ? RCC_xconvert(S, n, t, 0, "argument") : RCC_coerce(S, n, t, "argument"))
#define RCC_EXT_FREE(S) RCC_xfree(S)
#define RCC_EXT_CONST(S) if ((S)->x) return RCC_xconstexpr(S);
#define RCC_EXT_LINK(S, d) if ((S)->x) RCC_xlinkname(S, d);
#define RCC_EXT_NEED(S, d) if ((S)->x) { RCC_xneed(S, d); return; }
#define RCC_EXT_PLACE(S, t, f, off, al) ((S)->x ? RCC_xplacefield(S, t, f, off, al) : (off))
#define RCC_EXT_OVERLAP(S, t, f, off, sz) if ((f)->nua && RCC_xoverlap(S, t, f, off, &sz)) continue;
#define RCC_EXT_COPYSIZE(S, t) ((t)->rec && (t)->rec->cls && (t)->rec->cls->empty ? 0 : (t)->rec && (t)->rec->cls && (t)->rec->cls->laid == 1 ? (t)->rec->cls->dsize : RCC_sizeof(S, t))
#define RCC_EXT_LAID(S, t, size) if ((t)->rec->cls) (t)->rec->cls->dsize = (size);
#define RCC_EXT_ISSRC(S, path) RCC_xiscxx(S, path)
#define RCC_EXT_SOURCE(S, path) RCC_xsourcefile(S, path);
#define RCC_EXT_UNIT(S) if ((S)->x) RCC_xunit(S); else
#define RCC_EXT_PATHS(S, native) { (S)->cxxinc[0] = (S)->nipath; RCC_xpaths(S, native); (S)->cxxinc[1] = (S)->nipath; }
#define RCC_EXT_SKIPDIR(S, i) (!(S)->x && (i) >= (S)->cxxinc[0] && (i) < (S)->cxxinc[1]) /* C files have no use for C++ headers */
#define RCC_EXT_DEFS(S, b) if ((S)->x) RCC_xdefs(S, b);
#define RCC_EXT_BUILTIN(S, y) ((S)->x && RCC_xhasbuiltin(y))
#define RCC_EXT_HASATTR(S, y, v) ((S)->x && ((v) = RCC_xhasattr(y), 1))
#define RCC_EXT_CLEANUP(S, a) do { if (!(S)->x) RCC_error(S, (S)->tok.loc, "the cleanup attribute is not supported"); if ((S)->tok.k == RCC_T_ID) (a)->cleanup = (S)->tok.u.id; RCC_next(S); } while (0)
#define RCC_EXT_ATTR(S, y, a) if (RCC_attrname(y, "abi_tag")) RCC_xtags(S, a); else if (RCC_attrname(y, "vector_size") && S->tok.k == '(') { RCC_xvecsize(S, a); return fl; }
#define RCC_EXT_COMPACT(S, d, h, sy, seg, sym, ssym) if (!strncmp(h, "__compact_unwind", 16)) RCC_xcompact(S, d, h, sy, seg, sym, ssym);
#define RCC_EXT_LIBS(S) RCC_xlibs(S);
#define RCC_EXT_RUNLIBS(S) RCC_xrunlibs(S);
#define RCC_EXT_EMITTED(S, op, blk, at) RCC_xemitted(S, op, (blk).succ[1], at);
#define RCC_EXT_PROMOTE(S, f) if ((S)->x) RCC_xpinpads(S, f);
#define RCC_EXT_REGISTER(S, on) RCC_xregister(S, on);
#define RCC_EXT_STD(S, v, gnu) RCC_xsetstd(S, v, gnu)
#define RCC_EXT_PRAGMA(S, name) else if ((S)->x && !strcmp(name, "__rxx_begin")) RCC_xstdkeywords(S);
#define RCC_EXT_USAGE "  -std=c++98 c++11 c++14 c++17 c++20 c++23 c++26, or gnu++98 ... gnu++26   version of C++ (gnu++17)\n" \
    "  -fcontract-evaluation-semantic=ignore, observe, enforce or quick_enforce   what a violated contract does (enforce)\n"
#define RCC_EXT_OPTION(S, o) RCC_xoption(S, o)
#define RCC_XSINCE(loc, year, what) RCC_since(S, loc, 9999, year, 0, what)
#define RCC_PROG "r++"
#define RCC_PARMS(d) ((d)->parms ? (d)->parms : (d)->ty->params)

#include "../src/internal.h"

/* ---- types ---- */

enum { RCC_XK_NONE, RCC_XK_WCHAR, RCC_XK_CHAR16, RCC_XK_CHAR32, RCC_XK_CHAR8, RCC_XK_F128, RCC_XK_INFO /* std::meta::info, see reflect.c */, RCC_XK_NULLPTR,
       RCC_XK_MEMPTR,   /* base: the member's type; functions are a struct of two words */
       RCC_XK_VEC,      /* a GNU vector: len elements of type base, see vector.c */
       RCC_XK_AUTO, RCC_XK_DECLAUTO,
       RCC_XK_OVL,      /* an overload set that is not resolved yet */
       RCC_XK_BRACE,    /* a braced initializer */
       RCC_XK_PARAM,    /* template type parameter number idx */
       RCC_XK_TTPARAM,  /* template template parameter idx, applied to args */
       RCC_XK_TID,      /* class template td->tm applied to dependent args */
       RCC_XK_DEPNAME,  /* typename cls::nm<args> */
       RCC_XK_DEP,      /* depends on a parameter in some other way */
       RCC_XK_CTAD };   /* class template td->tm, arguments to be deduced */
enum { RCC_DEPENDENT = RCC_UNION + 1 }; /* the kind of dependent types */

/* what a type is for the language; see RCC_xcat */
enum { RCC_C_VOID, RCC_C_NULL, RCC_C_INFO, RCC_C_INT, RCC_C_FLOAT, RCC_C_ENUM, RCC_C_PTR, RCC_C_MEMPTR, RCC_C_REF, RCC_C_ARRAY,
       RCC_C_FUNC, RCC_C_CLASS, RCC_C_OTHER };

enum { RCC_A_NONE, RCC_A_TYPE, RCC_A_VAL, RCC_A_ADDR, RCC_A_TMPL, RCC_A_PACK, RCC_A_EXPR };
typedef struct RCC_Targ { /* template argument */
    uint8_t k, exp;         /* exp: a dependent pack expansion */
    int n;                  /* number of elements of a pack */
    RCC_Type *ty;           /* the type, or the type of the value */
    int64_t v;              /* value, offset, or for RCC_A_EXPR a parameter number (or -1) */
    RCC_Decl *d;            /* template, or the object an address refers to */
    struct RCC_Targ *pack;
    RCC_Sym *key;           /* spelling of a dependent expression */
} RCC_Targ;

/* ---- names ---- */

enum { RCC_D_FIELD = RCC_D_FUNC + 1, RCC_D_NS, RCC_D_TMPL, RCC_D_VAL, RCC_D_PACK, RCC_D_BIND, RCC_D_SET /* a block's using-declaration */ };
enum { RCC_SP_NONE, RCC_SP_CTOR, RCC_SP_DTOR, RCC_SP_CONV, RCC_SP_COPYASG, RCC_SP_MOVEASG,
       RCC_SP_THIS = 100, RCC_SP_THUNK, RCC_SP_VTABLE, RCC_SP_VTT, RCC_SP_TYPEINFO, RCC_SP_TYPENAME, RCC_SP_CVTABLE, RCC_SP_INVOKER, RCC_SP_CORO,
       RCC_SP_RUNTIME, RCC_SP_GUARD, RCC_SP_INITFN };

typedef struct RCC_Fl { struct RCC_Fl *next; RCC_Decl *d; const RCC_Tok *pos; uint8_t acc, exp; } RCC_Fl; /* pos: where it was declared first */
typedef struct RCC_Name { /* what a name means in one scope */
    struct RCC_Name *next;
    struct RCC_Scp *sc;
    RCC_Sym *y;
    RCC_Decl *d, *tag;
    RCC_Fl *fn;
    uint8_t acc;             /* of a using-declaration */
    uint8_t dexp, tagexp;    /* d and tag are exported */
    int mod;                 /* the module it belongs to, see module.c */
} RCC_Name;

enum { RCC_S_NS, RCC_S_CLASS, RCC_S_ENUM, RCC_S_TPARM };
/* GNU abi_tag: extra names in link names, sorted. */
typedef struct RCC_Tags { int n; const RCC_Sym *y[8]; } RCC_Tags;

typedef struct RCC_Scp {
    struct RCC_Scp *up;
    uint8_t kind, inl, anon;
    RCC_Sym *name;
    RCC_Decl *d;             /* its declaration */
    struct RCC_Cls *cls;
    struct RCC_Lctx *lc;     /* local classes: the context of the enclosing function */
    RCC_Decl *infn;          /* ... and that function */
    RCC_Decl *ofvar; RCC_Sym *ofmem; /* closures outside of functions: the variable or member they initialize */
    RCC_Decl **bind; int nbind; /* template parameters and their arguments */
    struct RCC_Scp **use; int nuse, cuse; /* using directives and inline namespaces */
    struct RCC_Lctx *lcur;   /* the set in which bind is visible now */
    struct RCC_Scp *fsc;     /* friends that nothing else has declared: only argument-dependent lookup finds them */
    RCC_Decl **snap; int nsnap, pidx; /* local classes: the names visible around them */
    struct RCC_Tags *tags;
    int busy;
} RCC_Scp;

/* A set of local names. They are visible while the current set is this one or
   an inner one (up); prev is the one that was current before. A set may also
   stand for the template arguments of a scope. id is the set itself, or the one
   that a function had when it was compiled before. */
typedef struct RCC_Lctx { struct RCC_Lctx *up, *prev, *old, *id; RCC_Scp *sc; struct RCC_Lam *lam; } RCC_Lctx;

typedef struct { /* result of a lookup */
    RCC_Decl *d, *tag;
    RCC_Fl *fn;
    struct RCC_Cls *cls;     /* class it is a member of */
    struct RCC_Cls *in;      /* class the search began in */
    uint8_t local, amb;
} RCC_Look;

typedef struct { /* a possibly qualified name, as parsed */
    RCC_Sym *y;
    RCC_Look l;
    RCC_Scp *sc;             /* scope named by the qualifier */
    RCC_Type *q;             /* the qualifying type */
    RCC_Type *ty;            /* the type that it names */
    RCC_Type *conv;          /* operator T */
    RCC_Targ *args; int nargs;
    uint8_t hasargs, qual, global, sp, dep, tmplt;
    uint32_t loc;
    int64_t splice;          /* the reflection in [: :] */
} RCC_Id;

/* ---- templates ---- */

typedef struct RCC_Tparm {
    uint8_t k, pack;         /* RCC_A_TYPE, RCC_A_VAL or RCC_A_TMPL */
    int fix;                 /* a pack that stands for a known number of parameters: that number + 1 */
    RCC_Sym *name;
    RCC_Type *ty;            /* values: the type, which may be dependent */
    RCC_Tok *tytok, *def;
    RCC_Scp *defsc;          /* scope for a default from an earlier declaration */
    RCC_Sym *name2;          /* and the name of the parameter there */
    struct RCC_Tmpl *tt;     /* template template parameters: their own parameters */
    RCC_Tok *con;            /* the concept in place of 'class' */
} RCC_Tparm;

enum { RCC_TM_CLASS, RCC_TM_FUNC, RCC_TM_ALIAS, RCC_TM_VAR, RCC_TM_PARAM, RCC_TM_CONCEPT };
enum { RCC_MAXATOMS = 512 };
typedef struct RCC_Norm RCC_Norm;
typedef struct RCC_Oml { struct RCC_Oml *next; RCC_Sym *y, *in; struct RCC_Tmpl *tm; RCC_Tok *tok; uint8_t kind, used; } RCC_Oml; /* in: the class inside the template that it is a member of */
typedef struct RCC_Tmpl {
    uint8_t kind, isunion, builtin, lambda, cexpr, guess, isplain;
    uint8_t form;            /* a parameter: RCC_TM_CONCEPT or RCC_TM_VAR if it stands for one of those */
    RCC_Decl *d;
    RCC_Scp *sc;             /* scope of the declaration */
    RCC_Tparm *p; int np;
    RCC_Tok *tok;            /* first token after template<...> */
    struct RCC_Tmpl *parts, *nextpart, *prim; /* partial specializations */
    RCC_Targ *pargs; int npargs; RCC_Tok *pargtok;
    RCC_Oml *seen;           /* the last one that was tried for this member template */
    RCC_Oml *oml;            /* members defined outside the class */
    RCC_Fl *guides, *ctorg;  /* deduction guides: written, and from the constructors */
    int hasfix;              /* has a pack with a known number of parameters */
    RCC_Decl *plain;         /* a copy without specializations, for the guides */
    RCC_Decl *copyg;         /* the one that takes an object of the class */
    RCC_Field *inh;          /* bases whose constructors are inherited, in terms of the parameters */
    RCC_Decl *orig; RCC_Type *pat; /* guide from such a base (guess 3): the base's guide, and the base */
    RCC_Decl *def;           /* class template: explicit specializations keep theirs in the table */
    RCC_Decl *memberof;      /* member template of a class template specialization */
    RCC_Tok *body;
    int depth;
    RCC_Lctx *lc;
    RCC_Decl **snap; int nsnap;
    int nauto;               /* the last parameters come from "auto" */
    uint8_t constrained, reqp; /* reqp: req2 uses the parameters of the function */
    RCC_Tok *req, *req2;     /* the requires-clauses: after the parameters, and after the function */
    RCC_Norm *norm;
} RCC_Tmpl;

/* What "auto" means in the parameters of a function. */
typedef struct RCC_La { const RCC_Targ *a; int n, at; uint8_t dep, armed; RCC_Tparm *p; } RCC_La; /* armed: the next declarator is the one; p: what was found */

typedef struct RCC_Spec { struct RCC_Spec *next; RCC_Tmpl *tm; uint32_t h; RCC_Targ *args; int n; RCC_Decl *d; } RCC_Spec;

/* ---- classes ---- */

typedef struct { RCC_Type *ty; int64_t off; uint8_t virt, acc, lost, dep; RCC_Field *f; } RCC_Base; /* dep: written in terms of template parameters */
typedef struct RCC_VFn { RCC_Decl *d; int64_t adj, vadj; RCC_Type *ret; } RCC_VFn;
typedef struct RCC_Cls {
    RCC_Type *ty;
    RCC_Decl *d;
    RCC_Scp *sc;
    RCC_Base *base; int nbase;
    RCC_Base *vb; int nvb;       /* virtual bases, direct or not, with their offsets */
    int64_t nvsize, dsize; int nvalign;
    uint8_t delcopy, delmove, delcasg, delmasg, deldtor, declimp;
    struct RCC_Cls *pbase; int pvirt; /* the base whose vtable pointer is shared */
    RCC_VFn *vf; int nvf;        /* the vtable group of the class itself */
    RCC_Decl **own; int nown, cown; /* new virtual functions, in order */
    RCC_Field **lastfld;
    uint8_t hasreq;              /* has members with a requires-clause */
    uint8_t haseq;               /* declares an operator== */
    RCC_Decl *cmp3;              /* the defaulted operator<=> */
    uint8_t intmpl;              /* a specialization, or inside one */
    uint8_t conly;          /* holds a std::meta::info: 1 no, 2 yes */
    uint8_t expl;           /* template<> declares it: not made from the template */
    uint8_t dyn, abstract, empty, final, isagg, lambda, evalblk /* the lambda of consteval { } */, laid, vtdone, usedvt, bad, packed, polydone, inhdef;
    int picking;             /* its specialization is being chosen, at this S->x->instdepth */
    uint8_t uctor, ucopy, umove, udtor, ucasg, umasg, ntdtor, ntcopy, ntmove, ntcasg, ntmasg, ntdef, vdtor, hasnsdmi, constexprctor;
    uint8_t ctors, implicit, isunion, incomplete, hasref, stdlay;
    int64_t *vbo;
    struct RCC_VTab *vtab, *vttab; /* the vtable group, and the table of vtables for construction */
    RCC_Decl *keyfn, *vt, *vtt, *ti, *tn, *dtor;
    struct RCC_Lam *lam;
    RCC_Tmpl *part; RCC_Targ *pargs; /* the template it was made from, maybe a partial specialization, and its arguments */
    int nlam;
    struct { RCC_Type *ty; int64_t off; } *emp; int nemp, cemp, nempnv; /* empty subobjects, for the layout; those outside virtual bases */
    int64_t mintail;             /* the least size, because of [[no_unique_address]] members */
    int curacc;                  /* while the body is read: the access of what follows */
    uint8_t uprov;               /* it has constructors or assignments that do something of their own */
    uint8_t dflacc, nonpub;      /* access without a specifier; not everything in its bases is public */
    struct RCC_Friend *friends;
    RCC_Tok *lazy;               /* a class in a class template: the body, not read yet */
    uint8_t hasmp;               /* contains pointers to data members, whose null is not zero */
    RCC_Decl **later; int nlater, claters; /* friends and members to finish at the end */
} RCC_Cls;

typedef struct { RCC_Sym *y; RCC_Decl *from, *old; RCC_Field *f; uint8_t byref, isthis, own; RCC_Node *init; } RCC_Cap; /* old: from, when the function was compiled for the first time */
typedef struct RCC_Lam {
    RCC_Cls *cls;
    RCC_Cap *cap; int ncap, ccap;
    uint8_t dflt, mut, generic;  /* '=' or '&' */
    RCC_Decl **packs; int npacks; /* new variables that are packs */
    RCC_Lctx *lc;
    RCC_Decl *self;              /* its own 'this' parameter */
    RCC_Decl *outer;             /* 'this' of the enclosing function */
    RCC_Type *othis;
    struct RCC_Lam *up;
} RCC_Lam;

/* ---- expressions ---- */

enum {
    RCC_N_XTEMP = RCC_N_EXT, /* materializes the class (or other) value a; u.i: its slot once made */
    RCC_N_XCTOR,             /* a value: constructor u.d with arguments b; sub: clear the object first */
    RCC_N_XAGG,              /* a value: elements in b, each RCC_N_XELT; the rest is cleared */
    RCC_N_XELT,              /* a goes to offset u.i, as type ty; or b: fill c elements */
    RCC_N_XZERO,             /* a value: all zero */
    RCC_N_XINIT,             /* constructs the value b at address a; the result is a */
    RCC_N_XNEW,              /* like XINIT, but c frees the memory if b throws */
    RCC_N_XLET,              /* evaluates a into slot u.i, then b */
    RCC_N_XFULL,             /* a, then the destruction of its temporaries */
    RCC_N_XDTOR,             /* destroys the object at address a, of type u.d's class */
    RCC_N_XTHROW,            /* throws a */
    RCC_N_XVCALL,            /* the function to call: entry u.i of the vtable of object a */
    RCC_N_XMCALL,            /* member function pointer b, on object a: pieces, see gen.c */
    RCC_N_XCEVAL,            /* is this constant evaluation? */
    RCC_N_XVEC,              /* constructs (c elements at address a) from b, or destroys if b is 0 */
    RCC_N_XOVL,              /* overload set; a: object */
    RCC_N_XBRACE,            /* { b... } without a type */
    RCC_N_XDEP,              /* depends on a template parameter */
    RCC_N_XEXC,              /* pieces of exception handling */
    RCC_N_XAWAIT,            /* suspends the coroutine unless a; b: await_suspend(); sub: at the end */
    RCC_N_XDESIG,            /* the value a for the member b (a RCC_Sym) */
    RCC_N_XARM,              /* a, which may not be evaluated at all: its temporaries need flags */
    RCC_N_XSIMD              /* in a of a XAGG: operator u.i, or RCC_SIMD_*, on the vectors a, b and c; on its own: the scalar b, from the vector a */
};

enum { RCC_SIMD_COND = 1000, RCC_SIMD_SQRT, RCC_SIMD_CVT, RCC_SIMD_SHUF, RCC_SIMD_PACK, RCC_SIMD_BSHL, RCC_SIMD_BSHR };

typedef struct {             /* a declarator */
    RCC_Id id;               /* its name; id.y is NULL if it has none */
    RCC_Type *ty;
    RCC_Field *parms;        /* functions: the parameters, with names */
    RCC_Decl **packs; int npacks; /* ... and the parameter packs among them */
    RCC_Tok *nx;             /* operand of noexcept(...), if not evaluated yet */
    RCC_Tok *req;            /* the requires-clause */
    RCC_Tok *con;            /* pre(...) and post(...) */
    RCC_Tparm *autos; int nauto; /* parameters of type auto */
    uint32_t loc;
    uint8_t pack, ovr, final_, isfn, member, xobj;
} RCC_Dcl;
typedef struct { int64_t off; RCC_Cls *virt; int dist, n; } RCC_Path; /* virt: the last virtual base on the way */
/* in: the class in which the name was found; how: 1 another operator, 2 with the operands exchanged;
   with RCC_I_GUIDE, pat: what the alias al, with its own parameters, needs a guide to return, ex: what follows from it for the parameters */
typedef struct { RCC_Decl *d; RCC_Node *obj; struct RCC_Cls *in; int how, nex; RCC_Targ *ex; RCC_Type *pat; const RCC_Tmpl *al; } RCC_CandIn;
enum { RCC_CK_CMP = 20 }; /* RCC_Decl.ck of defaulted comparisons */

typedef struct RCC_Ovl { /* what an RCC_N_XOVL node stands for */
    RCC_Look l;
    RCC_Sym *y;
    RCC_Targ *args; int nargs;
    uint8_t hasargs, qual, noadl;
    RCC_Node *obj;           /* object expression */
    RCC_Type *q;
} RCC_Ovl;

/* implicit conversion sequences, from best to worst */
enum { RCC_CV_EXACT, RCC_CV_PROMO, RCC_CV_CONV, RCC_CV_USER, RCC_CV_DOTS, RCC_CV_NO };
typedef struct {
    uint8_t rank, qualadj, refk, tolref, lval, brace, tobool, derived, fnq, amb, listinit;
    RCC_Type *from, *to, *rt; /* rt: type bound by a reference, or the pointee */
    RCC_Decl *fn;            /* user-defined: the function */
    int dist;                /* steps in the class hierarchy */
    uint8_t rank2;
} RCC_Ics;

/* ---- clean-up and exceptions ---- */

enum { RCC_CL_DTOR, RCC_CL_FREE, RCC_CL_TRY, RCC_CL_CATCH, RCC_CL_GUARD, RCC_CL_VEC, RCC_CL_TERM, RCC_CL_CALL };
typedef struct RCC_Clean {
    struct RCC_Clean *up;
    uint8_t kind, ehonly;
    int slot; int64_t off;   /* object: slot + off, or *(slot) + off with ind */
    uint8_t ind;
    int flag;                /* slot that tells whether it exists, or 0 */
    RCC_Type *ty;
    RCC_Decl *fn;            /* what to call instead of the destructor */
    RCC_Node *node;
    int64_t n; int nslot;    /* arrays */
    int unw, lp;             /* blocks: run this one and continue outwards; landing pad */
    uint8_t unwdone, lpdone;
    struct RCC_Try *tr;
    int depth;
    uint8_t base;            /* fn destroys a base, not a complete object */
} RCC_Clean;

typedef struct RCC_Try { RCC_Type **ty; int *blk; int n, c; int save; } RCC_Try;
typedef struct { RCC_Type *ty; int action; } RCC_EhType;

/* Everything that belongs to the function being compiled and must be put
   aside when another one is compiled in the middle of it. */
typedef struct RCC_Bctx { struct RCC_Bctx *up; RCC_Tok *open, *stmt; RCC_Clean *cl; } RCC_Bctx; /* open: the brace; or stmt: the statement */
typedef struct RCC_Fn {
    RCC_Decl *curfn;
    RCC_Func *f;
    int cur, fnid, brk, cont, retslot, vlasp, brkvla, contvla, nlabels, labelbase, ncases, nltaken, level;
    RCC_Switch *sw;
    RCC_Arena tmp;
    RCC_Clean *cl, *brkcl, *contcl, *swcl;
    int excslot, selslot, zeroblk, bodyblk, retflag, rettmp;
    RCC_Decl *thisd, *vttd;
    int cond;
    int *flags; int nflags, cflags;
    RCC_Clean **lps; int nlps, clps;
    int inceval, ev;        /* ev: only made to be evaluated: overflow counts */
    const char *immwhy; uint32_t immloc; /* a call of a consteval function that is not constant by itself */
    RCC_Decl *nrvo;
    RCC_Type *autot;
    int leaftab[256];
    int calldest;
    RCC_Cls *curcls;         /* the class whose constructor or destructor this is */
    uint8_t ehon, nothrow, incatch, calls, variant;
    struct { RCC_Sym *y; RCC_Clean *cl; } *lcl; int nlcl, clcl; /* labels: clean-ups in force there */
    int nstat;
    struct RCC_Fn *prev;
    struct RCC_Bctx *bctx;   /* the blocks around the current statement */
    RCC_Sym *nrvoname; RCC_Clean *nrvocl; /* the variable that lives in the place of the result */
    uint32_t bodyloc;        /* where a constructor's own statements start */
    RCC_Decl *svar;          /* the static variable being initialized */
    RCC_Decl **temps; int ntemps, ctemps; /* objects that live as long as it */
    struct RCC_Soft *probe;  /* looking for the return type: where to go with it */
    struct RCC_Co *co;       /* the coroutine whose body this is */
} RCC_Fn;

typedef struct RCC_CRel { struct RCC_CRel *next; int64_t off, add; RCC_Decl *d; int link; } RCC_CRel; /* an address in constant data */

typedef struct { RCC_Buf b; const void *sub[256]; int nsub, in; const RCC_Decl *fn; } RCC_Mg; /* a name being mangled */
typedef struct { RCC_Scp *s[64]; int n; RCC_Type *seen[64]; int nseen; } RCC_Assoc; /* associated namespaces */
typedef struct { RCC_Node **tail; int holes; RCC_Node *self; int paren; uint32_t at; } RCC_Agg; /* paren: written as T(...) */
typedef struct { struct RCC_VTab *t; RCC_Cls *l, *m; int64_t moff; const RCC_Cls *prim[64], *seen[64]; int nprim, nseen; } RCC_VB;
typedef union { int64_t i; float f; double d; long double l; char v[16]; } RCC_Val; /* constant evaluation */
typedef struct { int n; int16_t reg[4]; RCC_Val v[4]; } RCC_CRet;

typedef struct RCC_Refl RCC_Refl;
struct RCC_MItem { uint64_t pos; int64_t v; }; /* a result of <meta>, and its place in the source */

/* Where the parser is: changes when it goes somewhere else for a while. */
typedef struct RCC_Cx {
    RCC_Tok tok, *replay;
    RCC_Scp *sc;
    RCC_Lctx *lc, *lstk;
    int nscope, level, pidx;
    int xp;                  /* the copy of the body of a "template for", or 0 */
    int predlv; uint8_t pred; /* in the condition of a contract (2: a post), where variables from outside of this level are const */
    uint8_t nogt, uneval, dep, noinst, trait, sizeof_, local, imm, noacc, defer; /* noacc, defer: see access.c;  local: declarations belong to a block; imm: inside "if consteval" */
    RCC_Node *thisn; RCC_Type *thisty; /* "this", and the type of *this */
    RCC_Lam *lam;
    int npack;               /* parameter packs that are bound here */
    RCC_Decl *infn;
    RCC_Decl *ofvar; RCC_Sym *ofmem; /* what is being initialized, outside of functions */
    const RCC_Decl *fr;      /* the function whose declaration is being read, for access.c */
    int tpbase;              /* template parameters outside the current list */
    int throws, ntemps;      /* counted, to see what an expression contains */
    RCC_Decl *ret;
} RCC_Cx;

typedef struct RCC_CMem { struct RCC_CMem *up; char *p; } RCC_CMem; /* memory of constant evaluation */
typedef struct RCC_Soft { /* a place that catches errors, for SFINAE */
    struct RCC_Soft *up;
    jmp_buf jb;
    RCC_Cx cx;
    RCC_La la;
    RCC_Fn *fnstk;
    uint8_t useplain;
    int instdepth, linkc, expl, cur;
    jmp_buf *cerr; int cdepth, nobj, nheap; struct RCC_CFrame *cframe; RCC_CMem *cmem; int64_t maxsteps; /* constant evaluation */
    int depth;
} RCC_Soft;

/* The handlers around a landing pad, inner ones first, as numbers from
   RCC_xehtype; a 0 at the end stands for clean-ups that run in any case. */
typedef struct { int blk, n, *act; } RCC_Pad;
struct RCC_Eh { RCC_Pad *pad; int npad, exc, sel; uint8_t nothrow; };
typedef struct RCC_Exc { struct RCC_Exc *next, *up, *of; RCC_Type *ty; int64_t p, adj, dtor; int id, caught, refs; } RCC_Exc; /* an exception in constant evaluation: "of" is the one that has the object */
typedef struct RCC_Obj { char *p; int64_t size; int sym; int64_t off; uint8_t wr, fn, ok; } RCC_Obj; /* constant evaluation */

struct RCC_XState {
    RCC_Tok *toks; int ntoks;
    RCC_Cx c;
    RCC_Fn fn;
    RCC_Soft *soft;
    RCC_Scp *glob, *std, *abi;
    RCC_Name **names; int nnames, mnames;
    RCC_Type **types; int ntypes, mtypes;
    RCC_Spec **specs; int nspecs, mspecs;
    uint32_t tyid;
    RCC_Type *t_null, *t_c16, *t_f128, *t_c32, *t_c8, *t_dep, *t_ovl, *t_brace, *t_auto, *t_dauto, *t_pmf, *t_bool, *t_int, *t_char;
    RCC_Sym *y_main, *y_ctor, *y_dtor, *y_conv, *y_call, *y_index, *y_asg, *y_arrow, *y_std, *y_begin, *y_end, *y_get, *y_this,
            *y_final, *y_override, *y_c, *y_cxx, *y_new, *y_delete, *y_newa, *y_deletea, *y_comma, *y_value, *y_type, *y_deref, *y_tsize, *y_telem, *y_defer, *y_cplx, *y_wide, *y_int128, *y_uint128, *y_real, *y_imag, *y_dir, *y_coawait, *y_cotraits, *y_cohandle, *y_export, *y_module, *y_import;
    struct RCC_Mods *mods;  /* see module.c */
    uint8_t exporting, nomod, merged, inadl; /* inside of an export declaration; inside of extern "C" or "C++" */
    RCC_Sym *opsym[RCC_T_KW];
    RCC_Decl **pend; int npend, cpend, ipend;  /* functions to compile */
    RCC_Decl **gvars; int ngvars, cgvars;      /* dynamic initialization */
    RCC_Cls **vts; int nvts, cvts;
    RCC_Decl *atexit, *dso, *pers, *terminate;
    RCC_Decl **tls; int ntls, ctls; RCC_Decl *tlsfn, *tlsg; /* thread_local variables with code to run */
    int linkc;                                 /* inside extern "C" */
    int evalc;                                 /* the next function is compiled to be evaluated */
    int nvec, nelt;                            /* how many vector operations became instructions, and how many did not since they may be evaluated */
    const RCC_Tok *dend;                       /* the end of the decltype(...) around */
    uint32_t dloc; RCC_Decl *dfn;              /* inside a default argument: the call */
    uint8_t anybase;        /* a cast may also lead to a private base */
    uint32_t ploc;          /* the '(' of the call at hand */
    struct { RCC_Cls *c; const RCC_Decl *d; uint32_t loc; } acc[16]; int nacc; /* names whose use is checked once it is known what is declared */
    const RCC_Sym *accy; const RCC_Scp *accsc; /* ... which is this */
    RCC_Tok *amp;           /* the name after a '&' */
    const RCC_Tmpl *pretty;                    /* while writing __PRETTY_FUNCTION__ */
    uint8_t unq, rhs1;                         /* looking up an unqualified name; the next call evaluates its last argument first */
    int depth, instdepth, notes, nbuiltin;
    uint8_t cdep;                              /* the last constant expression depended on a template parameter */
    RCC_Type *autot; RCC_Node *autoinit;
    /* cache of the last name parsed */
    struct { RCC_Tok *at, *after, tok; RCC_Id id; RCC_Scp *sc; RCC_Lctx *lc; int pidx, serial; uint8_t dep; } idc;
    int ndirs; /* using directives */
    int serial, hastags, trail; /* trail: a trailing return type follows */
    int nanon, unnamed, nfn;
    /* constant evaluation */
    RCC_Obj *obj; int nobj, cobj, lastobj;
    RCC_Type *t_corofn;                        /* void(void *) */
    RCC_Decl *pobjs;                           /* objects that are template arguments, linked by alt */
    RCC_Obj *heap; int nheap, cheap;           /* what "new" has made; p is NULL once it is deleted */
    int64_t steps; int cdepth; jmp_buf *cerr; RCC_CMem *cmem; const char *why;
    struct RCC_CFrame *cframe; int64_t maxsteps;
    RCC_Exc *excs, *handled, *thrown; int uncaught; /* all exceptions, those in handlers, and the one on its way */
    int ceval;
    uint8_t condecl;                           /* the file has contracts */
    uint32_t conloc;

    /* exceptions */
    int ehsec, lsdasec, textsym, lsdasym, cie;
    struct { RCC_Type *t; RCC_Decl *ti; int used; } *ety; int nety, cety; /* types in catch clauses */
    size_t *ttfix; int nttfix, cttfix; /* where their place must be filled in */
    RCC_Decl **irs; int nirs, cirs;
    int ncall, callat, callend;                /* calls emitted so far, and the last one */
    struct { int blk, from, to, call; } *site; int nsite, csite; /* calls that lead to a landing pad */
    const char **ids; int nids;
    RCC_Fn *fnstk, *fnfree;                    /* functions put aside, and unused places for them */
    struct { RCC_Tok *at; RCC_Decl *infn, *d; RCC_Scp *sc; int pidx, xp; } *memo; int nmemo, mmemo; /* see RCC_xmemo */
    RCC_La la;
    int nconcept;
    int expl;                                  /* inside "template<>" */
    RCC_Decl *badfn;
    RCC_Type *t_ti[4]; RCC_Decl *vtti[8];
    int optpass;
    RCC_Decl **order; int norder, corder;
    int noeh, nstatic, nxp;
    RCC_Tmpl *argtm; /* the function template whose arguments come next */
    RCC_Type *argty; /* of the template parameter whose argument comes next */
    RCC_Soft *probing;
    uint8_t stay;                              /* the temporaries of the next declaration live on */
    uint8_t useplain;                          /* look at RCC_Tmpl.plain too */
    RCC_Type *autogot;                         /* what "auto" last stood for */
    int inblk;                                 /* consteval { } blocks being evaluated */
    uint8_t evalblk;                           /* the next lambda is that of consteval { } */
    uint8_t lamparm;                           /* parsing the parameters of a lambda */
    RCC_Type *cw;                              /* C's wchar_t */
    RCC_Decl **cfns; int ncfns, ccfns;         /* functions whose IR is kept */
    /* reflection */
    RCC_Type *t_info;
    RCC_Refl *refl; int nrefl, crefl, *rhash;
    struct RCC_MItem *mlist; int nmlist, cmlist;
    struct { RCC_Field *f; int spec; } *mdefs; int nmdefs, cmdefs; /* data members made by define_aggregate */
    struct { RCC_Decl *d; uint32_t loc; const RCC_Field *parms; int64_t in; } *again; int nagain, cagain; /* other declarations of the same thing; for a local variable: where it is */
    const char *mwhy;
    const RCC_Scp *dsc;                        /* like dfn: the scope */
};

/* ---- keywords that C does not have ---- */

#define RCC_CXXKEYWORDS(X) \
    X(bool) X(class) X(namespace) X(template) X(typename) X(using) X(public) X(private) X(protected) X(virtual) \
    X(friend) X(operator) X(new) X(delete) X(this) X(throw) X(try) X(catch) \
    X(decltype) X(explicit) X(mutable) X(noexcept) X(wchar_t) X(char16_t) X(char32_t) X(static_cast) X(dynamic_cast) \
    X(const_cast) X(reinterpret_cast) X(typeid) X(__PRETTY_FUNCTION__) X(__float128) X(constinit) X(co_await) X(co_yield) X(co_return) \
    X(concept) X(requires) X(consteval) X(char8_t)
#define RCC_X(k) RCC_K_##k,
enum { RCC_K_CXXBASE = RCC_K_END - 1, RCC_CXXKEYWORDS(RCC_X) RCC_K_CXXEND };
#undef RCC_X

/* ---- functions used before their definition ---- */

static int RCC_xgen(RCC_State *S, RCC_Node *n);
static int RCC_xgenaddr(RCC_State *S, RCC_Node *n, void *a);
static int RCC_xconstlocal(RCC_State *S, RCC_Decl *d);
static void RCC_xonerror(RCC_State *S);
static int RCC_xlex(RCC_State *S, RCC_Tok *t, const char *s, const char **p);
static void RCC_xcalled(RCC_State *S, int noret);
static RCC_Node *RCC_xconstvar(RCC_State *S, RCC_Node *n);
static RCC_Node *RCC_xconvert(RCC_State *S, RCC_Node *n, RCC_Type *t, int fl, const char *what);
static void RCC_xemitted(RCC_State *S, int op, int pad, int at);
static void RCC_xpinpads(RCC_State *S, RCC_Func *f);
static void RCC_xregister(RCC_State *S, int on);
static void RCC_xcompact(RCC_State *S, const char *d, const char *h, const char *p, const char *seg, const int *sym, const int *ssym);
static void RCC_xrunlibs(RCC_State *S);
static void RCC_xpdata(RCC_State *S, char *h, uint64_t base);
static void RCC_xwinboot(RCC_State *S);
static void RCC_xcoffsplit(RCC_State *S);
static int RCC_xcoffsecs(RCC_State *S, RCC_Buf *sym, RCC_Buf *str, int n);
static void RCC_xlibs(RCC_State *S);
static void RCC_xtags(RCC_State *S, RCC_Decl *a);
static void RCC_xvecsize(RCC_State *S, RCC_Decl *a);
static int RCC_xvecty(RCC_State *S, const RCC_Type *t);
static int RCC_xwide(RCC_State *S, const RCC_Type *t);
static void RCC_xfree(RCC_State *S);
static void RCC_xunit(RCC_State *S);
static void RCC_xsourcefile(RCC_State *S, const char *path);
static int RCC_xiscxx(RCC_State *S, const char *path);
static int RCC_xsetstd(RCC_State *S, const char *v, int gnu);
static void RCC_xuntil(RCC_State *S, uint32_t loc, int last, int ext, const char *what);
static void RCC_xcheckbody(RCC_State *S, const RCC_Decl *d);
static void RCC_xstdkeywords(RCC_State *S);
static void RCC_xpaths(RCC_State *S, int native);
static void RCC_xdefs(RCC_State *S, RCC_Buf *b);
static int RCC_xhasbuiltin(const RCC_Sym *y);
static int RCC_xhasattr(const RCC_Sym *y);
static int RCC_xoption(RCC_State *S, const char *o);
static int64_t RCC_xconstexpr(RCC_State *S);
static int RCC_xoverflows(RCC_State *S, int op, const RCC_Type *t, int64_t x, int64_t y);
static const char *RCC_xheader(RCC_State *S, const char *name, int len);
static int RCC_xcheckedbin(RCC_State *S, const RCC_Node *n, int op, int ty, int a, int b);
static void RCC_xlinkname(RCC_State *S, RCC_Decl *d);
static void RCC_xneed(RCC_State *S, RCC_Decl *d);
static int64_t RCC_xplacefield(RCC_State *S, RCC_Type *t, RCC_Field *f, int64_t off, int al);
static int RCC_xoverlap(RCC_State *S, RCC_Type *t, RCC_Field *f, int64_t off, int64_t *size);
static int RCC_xtlsinit(RCC_State *S, RCC_Decl *d);

#endif
