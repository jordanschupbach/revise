/* Shared declarations. Everything at file scope is prefixed with RCC_, because
   in the single-file build it all lands in the host's translation unit. */
#ifndef RCC_INTERNAL_H
#define RCC_INTERNAL_H

#include "rcc.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- extension points ----
   r++ includes these sources after defining the macros below: extra members
   for the structures, and what to do with nodes that rcc does not know. */

#ifndef RCC_CXX
#define RCC_CXX(S) 0 /* is this a C++ file? */
#define RCC_EXT_TYPE
#define RCC_EXT_REC
#define RCC_EXT_SYM
#define RCC_EXT_FIELD
#define RCC_EXT_DECL
#define RCC_EXT_STATE
#define RCC_EXT_GEN(S, n) RCC_genbin(S, n)
#define RCC_EXT_ADDR(S, n, a) 0
#define RCC_EXT_LOCAL(S, d)
#define RCC_EXT_TLS(S, d)
#define RCC_EXT_OVERLAP(S, t, f, off, sz)
#define RCC_EXT_COPYSIZE(S, t) RCC_sizeof(S, t)
#define RCC_EXT_ERROR(S)
#define RCC_EXT_LEX(S, t, s, p) 0
#define RCC_EXT_CALLED(S, noret)
#define RCC_EXT_LOAD(S, n)
#define RCC_EXT_BIN(S, n, op, ty, a, b) RCC_bin(S, op, ty, a, b)
#define RCC_EXT_VECTORS 0 /* are there VEC instructions? */
#define RCC_EXT_VECTY(S, t) 0 /* V128 or F64 for a vector that travels in one register */
#define RCC_EXT_WIDE(S, t) 0 /* RCC_WIDE if copies of a t should move 16 bytes at a time */
#define RCC_EXT_NOFOLD(S, op, t, x, y) 0
#define RCC_EXT_COERCE(S, n, t) RCC_coerce(S, n, t, "argument")
#define RCC_EXT_FREE(S)
#define RCC_EXT_CONST(S)
#define RCC_EXT_LINK(S, d)
#define RCC_EXT_NEED(S, d)
#define RCC_EXT_PLACE(S, t, f, off, al) (off)
#define RCC_EXT_LAID(S, t, size)
#define RCC_EXT_HEADER(S, dir, name, len) NULL
#define RCC_EXT_ISSRC(S, path) 0
#define RCC_EXT_SOURCE(S, path)
#define RCC_EXT_STD(S, v, gnu) 0
#define RCC_EXT_PRAGMA(S, name)
#define RCC_EXT_UNIT(S)
#define RCC_EXT_PATHS(S, native)
#define RCC_EXT_SKIPDIR(S, i) 0
#define RCC_EXT_DEFS(S, b)
#define RCC_EXT_BUILTIN(S, y) 0
#define RCC_EXT_HASATTR(S, y, v) 0
#define RCC_EXT_CLEANUP(S, a) RCC_error(S, (S)->tok.loc, "the cleanup attribute is not supported")
#define RCC_EXT_ATTR(S, y, a)
#define RCC_EXT_LIBS(S)
#define RCC_EXT_SAVES(d) 0
#define RCC_EXT_CELL(y) 0
#define RCC_EXT_UNWIND 0
#define RCC_EXT_SPLIT(S)
#define RCC_EXT_COFFSECS(S, sym, str, n) n
#define RCC_EXT_WINDEFS "#define END\n"
#define RCC_EXT_WINSTART(S)
#define RCC_EXT_PDATA(S, h, base)
#define RCC_EXT_COMPACT(S, d, h, sy, seg, sym, ssym)
#define RCC_EXT_RUNLIBS(S)
#define RCC_EXT_EMITTED(S, op, blk, at)
#define RCC_EXT_PROMOTE(S, f)
#define RCC_EXT_REGISTER(S, on)
#define RCC_PROG "rcc"
#define RCC_EXT_USAGE
#define RCC_EXT_OPTION(S, o) 0
#define RCC_PARMS(d) (d)->ty->params
#endif

/* ---- targets ---- */

/* macros, because they are also used in #if */
#define RCC_X64 0
#define RCC_ARM64 1
#define RCC_LINUX 0
#define RCC_MACOS 1
#define RCC_WINDOWS 2

#if defined(__aarch64__) || defined(_M_ARM64)
#define RCC_HOST_ARCH RCC_ARM64
#else
#define RCC_HOST_ARCH RCC_X64
#endif
#if defined(_WIN32)
#define RCC_HOST_OS RCC_WINDOWS
#elif defined(__APPLE__)
#define RCC_HOST_OS RCC_MACOS
#else
#define RCC_HOST_OS RCC_LINUX
#endif

/* ---- memory ---- */

typedef struct RCC_Chunk RCC_Chunk;
struct RCC_Chunk { RCC_Chunk *next; size_t cap; };
typedef struct { RCC_Chunk *head; char *p, *end; } RCC_Arena;
typedef struct { char *p; size_t n, cap; } RCC_Buf;

/* Grows a (ptr, count, capacity) vector so that one more element fits. */
#define RCC_GROW(S, p, n, cap) \
    ((n) < (cap) ? (void)0 : (void)((p) = RCC_grow((S), (p), &(cap), (int)sizeof *(p))))

/* ---- tokens ---- */

enum {
    RCC_T_EOF = 0, RCC_T_NL = 10,
    /* single-character punctuators use their ASCII code */
    RCC_T_SHL = 128, RCC_T_SHR, RCC_T_LE, RCC_T_GE, RCC_T_EQ, RCC_T_NE, RCC_T_LAND,
    RCC_T_LOR, RCC_T_INC, RCC_T_DEC, RCC_T_ARROW, RCC_T_ELLIPSIS, RCC_T_PASTE,
    /* op-assign tokens, in the same order as RCC_asgops */
    RCC_T_ADDA, RCC_T_SUBA, RCC_T_MULA, RCC_T_DIVA, RCC_T_MODA, RCC_T_ANDA, RCC_T_ORA,
    RCC_T_XORA, RCC_T_SHLA, RCC_T_SHRA,
    RCC_T_ID, RCC_T_NUM, RCC_T_STR, RCC_T_CHR, RCC_T_OTHER,
    RCC_T_PARAM, RCC_T_STRPARAM, RCC_T_CTXEND,
    RCC_T_SCOPE, RCC_T_DOTSTAR, RCC_T_ARROWSTAR, RCC_T_CMP3, /* C++ */
    RCC_T_KW /* keywords follow, in the order of RCC_KEYWORDS */
};

#define RCC_KEYWORDS(X) \
    X(void) X(char) X(short) X(int) X(long) X(float) X(double) X(signed) X(unsigned) \
    X(_Bool) X(_Complex) X(struct) X(union) X(enum) X(typedef) X(extern) X(static) \
    X(auto) X(register) X(inline) X(const) X(volatile) X(restrict) X(_Atomic) X(constexpr) X(__auto_type) X(typeof_unqual) X(_BitInt) \
    X(_Thread_local) X(_Noreturn) X(_Alignas) X(typeof) X(__attribute__) \
    X(__declspec) X(__extension__) X(__int64) \
    X(if) X(else) X(while) X(do) X(for) X(switch) X(case) X(default) X(break) \
    X(continue) X(goto) X(return) X(sizeof) X(_Alignof) X(_Static_assert) X(_Generic) \
    X(asm) X(__builtin_va_list) X(__label__) X(nullptr) X(true) X(false) X(__func__) X(__FUNCTION__) \
    X(__rcc_later) /* reserved by a later version than the one in use */
#define RCC_X(k) RCC_K_##k,
enum { RCC_K_BASE = RCC_T_KW - 1, RCC_KEYWORDS(RCC_X) RCC_K_END };
#undef RCC_X

enum { RCC_F_BOL = 1, RCC_F_SPACE = 2, RCC_F_NOEXP = 4, RCC_F_GLUE = 8 /* C++: directly after the last token */, RCC_F_SYS = 16 /* from a macro of a system header */ };

typedef struct RCC_Sym RCC_Sym;
typedef struct RCC_Type RCC_Type;
typedef struct RCC_Field RCC_Field;
typedef struct RCC_Decl RCC_Decl;
typedef struct RCC_Node RCC_Node;
typedef struct RCC_Func RCC_Func;

typedef struct {
    uint16_t k, fl;
    uint32_t loc;
    union { RCC_Sym *id; const char *s; } u; /* identifier, or raw spelling */
    int len;
} RCC_Tok;

typedef struct {
    RCC_Tok *body;
    int nbody, nparam; /* nparam is -1 for object-like macros */
    uint8_t variadic, busy, builtin, haspaste, hasopt;
} RCC_Macro;

typedef struct RCC_SavedMacro { struct RCC_SavedMacro *next; RCC_Sym *sym; RCC_Macro *macro; } RCC_SavedMacro;

typedef struct RCC_File {
    struct RCC_File *next;
    const char *path;
    char *buf;
    uint32_t size, base; /* base: location of the first byte */
    RCC_Sym *guard;
    uint8_t once, sys; /* sys: a system header, which may use what it likes */
    int dir; /* index of the include directory it came from, or -1 */
} RCC_File;

/* An interned identifier, with its current bindings in every name space. */
struct RCC_Sym {
    RCC_Sym *next;
    uint32_t hash;
    int len;
    RCC_Macro *macro;
    RCC_Decl *decl;
    RCC_Type *tag;
    int label;    /* index into S->labels, valid while labelfn matches */
    int labelfn;
    int link;     /* index of the global link symbol + 1 */
    uint16_t kw, builtin, later; /* later: the version that made it a keyword, if that is not in use */
    RCC_EXT_SYM
    char name[1];
};

typedef struct {
    RCC_File *f;
    const char *p;
    int ifbase;
    uint8_t gs; /* include guard detection state */
    RCC_Sym *guard;
} RCC_Inc;

typedef struct { RCC_Tok *cur, *end; RCC_Macro *m; } RCC_Ctx;

/* ---- types ---- */

enum {
    RCC_VOID, RCC_BOOL, RCC_CHAR, RCC_SCHAR, RCC_UCHAR, RCC_SHORT, RCC_USHORT, RCC_INT,
    RCC_UINT, RCC_LONG, RCC_ULONG, RCC_LLONG, RCC_ULLONG, RCC_FLOAT, RCC_DOUBLE,
    RCC_LDOUBLE, RCC_PTR, RCC_ARRAY, RCC_FUNC, RCC_STRUCT, RCC_UNION
};
enum { RCC_AT_LOAD, RCC_AT_STORE, RCC_AT_XCHG, RCC_AT_CAS, RCC_AT_ADD, RCC_AT_SUB, RCC_AT_AND, RCC_AT_OR, RCC_AT_XOR, RCC_AT_NAND, RCC_AT_FENCE };
enum { RCC_CONST = 1, RCC_VOLATILE = 2, RCC_RESTRICT = 4, RCC_ATOMIC = 8 };

struct RCC_Field { /* struct member, or function parameter */
    RCC_Field *next;
    RCC_Sym *name;
    RCC_Type *ty;
    int64_t off;
    int bitpos, bitw; /* bitw is -1 for ordinary members */
    uint32_t loc;
    RCC_Decl *d;      /* parameters: the variable, while parsing its function */
    RCC_EXT_FIELD
};

typedef struct { /* shared by all qualified variants of a struct or union */
    RCC_Field *fields;
    int64_t size;
    int align;
    uint8_t complete, flex;
    uint8_t byref;    /* C++: passed and returned by address, never copied */
    uint8_t open, busy; /* C23: compatible with others of the same tag and contents; being compared */
    RCC_Sym *tag;
    RCC_EXT_REC
} RCC_Rec;

struct RCC_Type {
    uint8_t kind, quals;
    uint8_t variadic, oldstyle, noret; /* functions; oldstyle also marks flexible arrays */
    uint8_t bits; /* the width of a _BitInt, or 0; its kind is that of the integer type it is stored as */
    uint8_t isenum, vla, cplx; /* isenum on a pointer: nullptr_t */
    int align;               /* typedef/variable alignment override, or 0 */
    RCC_Type *base;          /* pointee, element or return type */
    RCC_Type *ptr;           /* cached pointer to this type */
    RCC_Type *uq;            /* unqualified variant; itself if unqualified */
    int64_t len;             /* array length, -1 if incomplete; enumerations: number of names + 1 */
    RCC_Node *lenx;          /* VLA length expression */
    int vlaslot;             /* VLA: slot holding its size in bytes; tagged types: scope level */
    RCC_Rec *rec;
    RCC_Field *params;
    RCC_EXT_TYPE
};

enum { RCC_D_TYPEDEF, RCC_D_ENUM, RCC_D_VAR, RCC_D_LOCAL, RCC_D_FUNC };

struct RCC_Decl {
    uint8_t kind, is_static, is_extern, is_inline, defined, tentative, weak, used;
    uint8_t mode; /* size from __attribute__((mode)) */
    uint8_t dllexport, dllimport;
    const char *alias;
    uint8_t vla, noinl, tls, hidden, ctor, dtor, gnu_inline, forced;
    RCC_Type *ty;
    RCC_Sym *name;
    uint32_t loc;
    int64_t val;   /* enum value */
    int slot;      /* local variables */
    int link;      /* link symbol index + 1 */
    int leaf, leaffn; /* cached address value in the current function */
    int align, scope;
    const char *asmname;
    const char *section;
    RCC_Tok *body; /* saved tokens of an inline function not yet needed */
    int nbody;
    RCC_Node *cval; /* C23: the value of a constexpr scalar */
    RCC_Func *fn;  /* IR kept for inlining or delayed output */
    RCC_Decl *next, *fnnext;
    RCC_EXT_DECL
};

/* ---- IR ---- */

/* Value and memory types. Values only use I32, I64, F32, F64, LD and V128. */
enum { RCC_NONE, RCC_I8, RCC_U8, RCC_I16, RCC_U16, RCC_I32, RCC_U32, RCC_I64, RCC_F32,
       RCC_F64, RCC_LD, RCC_V128 };

/* What a VEC does, with lanes of type mt (I8, I16, I32, I64, F32 or F64). Its
   operands and result are V128, except where it says otherwise. */
enum {
    RCC_V_ADD, RCC_V_SUB, RCC_V_MUL, RCC_V_DIV,
    RCC_V_AND, RCC_V_OR, RCC_V_XOR, RCC_V_ANDN, /* lanes are I64; ANDN: ~a & b */
    RCC_V_EQ, RCC_V_GT, RCC_V_GE,     /* all ones where it is true; integers are signed */
    RCC_V_MULU,                       /* I64: the product of the lower halves */
    RCC_V_SHL, RCC_V_SHR, RCC_V_SAR,  /* every lane by b, an I32 */
    RCC_V_BSHL, RCC_V_BSHR,           /* the whole value by imm bytes */
    RCC_V_SPLAT,                      /* a number in every lane */
    RCC_V_LANE,                       /* F32, F64: lane imm of a, a number */
    RCC_V_INS,                        /* a with b, an F64, in place of lane imm */
    RCC_V_SHUF,                       /* I32: a's lanes, given by two bits of imm each */
    RCC_V_SHUF2,                      /* the same, but the two upper ones come from b */
    RCC_V_PACK,                       /* I16: a, then b, limited to I8 */
    RCC_V_CVT,                        /* I32 to F32, F32 to I32 */
    RCC_V_SQRT,
    RCC_V_MASK                        /* the sign bits of all lanes, an I32 */
};

enum {
    RCC_NOP,
    /* leaves: not in any block, rematerialized at each use */
    RCC_ICONST, RCC_FCONST, RCC_ADDR, RCC_SLOT, RCC_OUTARG,
    /* pure operations */
    RCC_COPY, RCC_ADD, RCC_SUB, RCC_MUL, RCC_AND, RCC_OR, RCC_XOR, RCC_SHL, RCC_SHR,
    RCC_SAR, RCC_DIVS, RCC_DIVU, RCC_REMS, RCC_REMU, RCC_NEG, RCC_NOT, RCC_FADD,
    RCC_FSUB, RCC_FMUL, RCC_FDIV, RCC_FNEG, RCC_FSQRT,
    RCC_EQ, RCC_NE, RCC_LTS, RCC_GES, RCC_LES, RCC_GTS, RCC_LTU, RCC_GEU, RCC_LEU, RCC_GTU,
    RCC_FEQ, RCC_FNE, RCC_FLT, RCC_FLE, RCC_FGT, RCC_FGE,
    RCC_SX8, RCC_ZX8, RCC_SX16, RCC_ZX16, RCC_SX32, RCC_ZX32, RCC_TRUNC,
    RCC_I2F, RCC_U2F, RCC_F2I, RCC_F2U, RCC_F2F, RCC_BITCAST, RCC_LEA, RCC_SELECT,
    RCC_CLZ, RCC_CTZ, RCC_BSWAP, RCC_TLSADDR, RCC_LABELADDR, RCC_VAREGS,
    RCC_VEC, /* sc: RCC_V_.. */
    RCC_PHI, RCC_LOAD,
    /* operations with side effects */
    RCC_PARAM, RCC_STORE, RCC_MCOPY, RCC_MZERO, RCC_CALL, RCC_ALLOCA, RCC_GETSP, RCC_SETSP,
    RCC_TRAP, RCC_FENCE /* imm: 1 no instruction, 2 a pause in a loop that waits */, RCC_ATOM /* imm: RCC_AT_..; a address, b value, c what a CAS expects */,
    /* terminators */
    RCC_JMP, RCC_BR, RCC_SWITCH, RCC_IGOTO, RCC_INVOKE /* C++: a jump; if the call before it throws, succ[1] */, RCC_RET
};

typedef struct {
    uint8_t op, ty;  /* ty: result type */
    uint8_t mt;      /* LOAD/STORE memory type; comparisons: operand type */
    uint8_t sc;      /* LOAD/STORE/LEA: log2 of the index scale */
    uint8_t fl;
    uint8_t pad;
    uint16_t depth;
    int a, b, c;     /* operands; see the comments in ir.c */
    int next;        /* next instruction in the block, 0 at the end */
    int uses;
    int bb;          /* its block; 0 for leaves */
    int64_t imm;
} RCC_Ins;
enum { RCC_VOL = 1, RCC_VARIADIC = 2, RCC_FOLDED = 4, RCC_NORET = 8, RCC_MARK = 16,
       RCC_TAIL = 2 /* RET: the last result is a function to go to instead */, RCC_WIDE = 2 /* MCOPY: there are vectors in it */, RCC_KEEP = 32, RCC_CEVAL = 64 /* C++: 1 when evaluated by the compiler */ };

typedef struct { int v; int16_t reg; uint8_t ty, pad; int off; } RCC_Arg;

typedef struct {
    int first, last;     /* instruction list */
    int next;            /* next block in layout order, 0 at the end */
    int succ[2];
    int tab, ntab;       /* extra successors in the pool (switch, igoto) */
    int pred, npred;     /* predecessors in the pool, set by RCC_cfg */
    int idom, rpo;
    int loop, up, depth; /* header of the innermost loop; for headers, of the next one out */
    uint8_t live, sealed, addrtaken, lpad;
    int label;           /* code offset, set by the emitter */
} RCC_Blk;

typedef struct {
    int64_t size;
    int align, off, leaf; /* frame offset; index of the leaf holding its address */
    int up;               /* saved stack pointers for VLAs: the enclosing one */
    uint8_t fixed;        /* incoming stack argument: off is given */
    uint8_t used, esc;
    int var;              /* first promoted variable, -1 if the slot must stay in memory */
} RCC_SlotI;

/* The IR of one function. Index 0 of every array means "none". */
struct RCC_Func {
    RCC_Decl *decl;
    RCC_Ins *ins; int nins, cins;
    RCC_Blk *blk; int nblk, cblk;
    RCC_SlotI *slot; int nslot, cslot;
    int *pool; int npool, cpool;
    RCC_Arg *arg; int narg, carg;
    int entry, tail;         /* first and last block in layout order */
    int64_t outsize;         /* bytes of outgoing stack arguments */
    int hasalloca, hascall, variadic, twice; /* twice: calls setjmp or the like */
    int vaoff_gp, vaoff_fp, vaoff_stk;
    int *lab; int nlab, clab;  /* pairs: block, link symbol that names its address */
    uint32_t asmloc;         /* unsupported inline assembly */
    int size;                /* instruction count, for the inliner */
};

/* ---- expressions ---- */

enum {
    /* arithmetic nodes reuse the RCC_ADD... opcodes above */
    RCC_N_CONST = 128, RCC_N_FCONST, RCC_N_VAR, RCC_N_DEREF, RCC_N_MEMBER, RCC_N_ADDR,
    RCC_N_CALL, RCC_N_CAST, RCC_N_ASSIGN, RCC_N_ASGOP, RCC_N_POSTOP, RCC_N_COND,
    RCC_N_LAND, RCC_N_LOR, RCC_N_LNOT, RCC_N_COMMA, RCC_N_REGION, RCC_N_VASTART,
    RCC_N_VAARG, RCC_N_VACOPY, RCC_N_ALLOCA, RCC_N_LABEL, RCC_N_BUILTIN, RCC_N_SLOT,
    RCC_N_TMP, RCC_N_VLASIZE, RCC_N_CPLX, RCC_N_ATOMIC /* sub: RCC_AT_..; a address, b operand, c expected */, RCC_N_EXT /* the nodes of r++ follow */
};

struct RCC_Node {
    uint8_t op, sub, sub2, paren;
    uint32_t loc;
    RCC_Type *ty;
    RCC_Node *a, *b, *c, *next;
    union {
        int64_t i;
        long double *f;
        RCC_Decl *d;
        RCC_Field *fld;
        struct { int first, last, val; } r; /* region: blocks, and result value */
    } u;
};

/* ---- link model: shared by the code generator, object files and linkers ---- */

enum { RCC_TEXT = 1, RCC_RODATA, RCC_DATA, RCC_BSS, RCC_TDATA, RCC_TBSS, RCC_INITARR,
       RCC_FINIARR, RCC_NSTDSEC };
enum { RCC_S_WRITE = 1, RCC_S_EXEC = 2, RCC_S_BSS = 4, RCC_S_TLS = 8, RCC_S_INIT = 16,
       RCC_S_FINI = 32, RCC_S_NOALLOC = 64, RCC_S_COMDAT = 128 };

enum {
    RCC_R_NONE, RCC_R_ABS64, RCC_R_ABS32, RCC_R_ABS32S, RCC_R_PC32, RCC_R_PC64, RCC_R_PLT32,
    RCC_R_GOTPC, RCC_R_GOTPCX, RCC_R_TPOFF32, RCC_R_GOTTPOFF, RCC_R_IMGREL, RCC_R_SECREL,
    RCC_R_SECIDX,
    RCC_R_CALL26, RCC_R_PAGE21, RCC_R_LO12, RCC_R_GOTPAGE21, RCC_R_GOTLO12,
    RCC_R_TPHI12, RCC_R_TPLO12, RCC_R_GOTTPPAGE21, RCC_R_GOTTPLO12, RCC_R_TPOFF64,
    RCC_R_TLVPAGE21, RCC_R_TLVLO12
};

typedef struct { uint32_t off; uint8_t type, sh; int sym; int64_t add; } RCC_Rel;

typedef struct {
    const char *name;
    int flags, align;
    RCC_Buf d;         /* contents; for BSS only d.n is used */
    RCC_Rel *rel; int nrel, crel, seen;
    uint64_t addr;     /* set when linking */
    uint64_t foff;
    int osec, symidx;
} RCC_Sec;

enum { RCC_LOCAL, RCC_GLOBAL, RCC_WEAK };
enum { RCC_ST_NONE, RCC_ST_FUNC, RCC_ST_OBJ, RCC_ST_TLS, RCC_ST_IFUNC };
enum { RCC_SEC_UNDEF = 0, RCC_SEC_ABS = -1, RCC_SEC_DYN = -2, RCC_SEC_COMMON = -3,
       RCC_SEC_IAT = -4 /* address of the import pointer of symbol number val */ };

typedef struct {
    const char *name;
    int sec;           /* section index, or one of RCC_SEC_* */
    uint8_t bind, type, hidden, refd;
    uint64_t val, size;
    int got, plt, tpgot;     /* 1-based slots, assigned when linking */
    int dyn, lib;            /* imported: dynamic symbol index, library */
    uint16_t ver;            /* imported: version index in that library */
    uint8_t copy, exported, fromlib;
    const char *impname;     /* imported from a DLL: its name there */
    RCC_Decl *decl;    /* its declaration, while compiling */
    int out;           /* symbol index in the output file */
} RCC_LSym;

typedef struct { /* a loaded shared library, or its import list */
    const char *name, *path;
    char *data;
    size_t size;
    void *handle;
    int used;
    int nver, vers[256];     /* output version index for each of its versions */
} RCC_Lib;

enum { RCC_DR_RELATIVE, RCC_DR_SYM, RCC_DR_GOT, RCC_DR_COPY, RCC_DR_IREL, RCC_DR_TPOFF };
typedef struct { int kind, sec, sym; uint64_t off; int64_t add; } RCC_DynRel;

/* ---- targets ---- */

typedef struct { /* integer registers are 0..31, float registers 32..63 */
    const uint8_t *iorder, *forder; /* allocation order, ends with 255 */
    uint64_t callee, wide;          /* callee-saved registers; those that keep a V128 */
    uint64_t (*clobbers)(RCC_State *S, RCC_Ins *i); /* besides scratch registers */
    int (*fold)(RCC_State *S, RCC_Ins *i, int k);   /* can operand k of i be read from memory? */
    int (*addr)(int idx, int sc, int64_t disp, int size); /* is this a valid address? */
    void (*mov)(RCC_State *S, int ty, int dst, int src);  /* between any two locations */
    void (*leaf)(RCC_State *S, int dst, int v);     /* materializes a leaf */
    void (*ins)(RCC_State *S, int v, int next);     /* next: the block laid out next */
    void (*prologue)(RCC_State *S);
    void (*finish)(RCC_State *S);   /* patches the prologue and branches */
    int (*vec)(int k, int mt);      /* is there an instruction for this RCC_V_..? */
    int scratch[2], fscratch[2];
} RCC_Arch;

typedef struct { const char *name; void *addr; } RCC_HostSym;
typedef struct RCC_Scope { RCC_Sym *sym; void *old; int kind; } RCC_Scope;
typedef struct { int blk, link, vla; uint32_t loc; uint8_t defined, addrtaken; RCC_Sym *sym; } RCC_Label;
typedef struct { int64_t lo, hi; int blk; } RCC_Case;
typedef struct RCC_Switch { struct RCC_Switch *up; int case0, deflt; RCC_Type *ty; } RCC_Switch;

/* How much stack the compiler may use, in bytes: less than the thread that it runs in has. */
#ifndef RCC_STACK
#if defined _WIN32 && !defined __RCC__
#define RCC_STACK 800000
#else
#define RCC_STACK 6000000
#endif
#endif

struct RCC_State {
    uintptr_t stack; /* an address at the beginning of the stack */
    /* options */
    int arch, os, opt, pic, shared, nostdlib, nostdinc, freestanding, ld64, verbose, werror;
    int nowarn, wall, staticlink, dbg, pponly, ms_bitfields, strip, unsigned_char, rdynamic, subsystem;
    int no_inline;
    const RCC_Arch *A;
    RCC_DiagFn *diag; void *diaguser;
    int nerrors, nwarn;
    jmp_buf *err;

    /* memory */
    RCC_Arena perm, tmp, toks; /* whole state, one function, macro expansion */
    RCC_Arena bodytoks;        /* tokens of the function being compiled */

    /* files and lexer */
    const char *p;             /* current position in the current file */
    int bol, indir, inif, nlab;
    RCC_File *files, **filetab; int nfilev, cfilev;
    uint32_t nextbase;
    RCC_Inc *inc; int ninc, cinc;
    const char **ipath; int nipath, cipath;
    const char **sysinc; int nsysinc, csysinc; /* -isystem */
    int nuserinc;              /* how many of ipath are not the system's */
    const char *incdef;        /* extra predefined-macro text */
    RCC_Buf defs;              /* -D and -U options as source text */
    RCC_Sym **syms; int nsyms, msyms;
    RCC_Ctx *ctx; int nctx, cctx;
    uint32_t exploc;
    RCC_Tok *tv; int ntv, ctv;
    int *ifs; int nifs, cifs;
    int counter, linedelta;
    const char *linefile;
    uint32_t lineloc; const char *lineptr; int lineno; RCC_File *linefilep;
    int *packs; int npacks, cpacks, pack;
    uint8_t cls[256];
    struct RCC_Uname { struct RCC_Uname *next; RCC_Sym *y; const char *text; } *unames; /* names written with \u */
    RCC_Sym *id_defined, *id_va_args, *id_va_opt, *id_has_embed, *id_has_include, *id_has_next, *id_has_attr, *id_has_cattr, *id_has_builtin, *id_pragma;
    RCC_Tok *replay, *replayend;
    RCC_SavedMacro *saved;     /* #pragma push_macro */

    /* parser */
    RCC_Tok tok, peek; int haspeek;
    RCC_Type types[RCC_LDOUBLE + 1], *cplx[RCC_LDOUBLE + 1];
    RCC_Type *t_size, *t_ptrdiff, *t_wchar, *t_valist, *t_charp, *t_voidp, *t_nullptr;
    RCC_Decl *cexpr; /* the constexpr object being initialized */
    int64_t ptrsize;
    int longsize, ldsize;
    RCC_Scope *scope; int nscope, cscope; int level;
    RCC_Decl *curfn, *fnhead, **fntail, *tenthead, *aliases;
    RCC_Decl *pending;
    int fnid;
    int nlazy;                 /* inline functions not parsed yet */
    int brk, cont, retslot, retblk, vlasp, brkvla, contvla;
    RCC_Switch *sw;
    RCC_Case *cases; int ncases, ccases;
    RCC_Label *labels; int nlabels, clabels, labelbase;
    int *ltaken; int nltaken, cltaken;
    int calldest;              /* where the next call puts its result, if that is returned in memory */
    int ibbase, ibdesg;        /* first relocation of the current initializer; it has designators */
    RCC_Buf ib; RCC_Rel *ibrel; int nibrel, cibrel; /* static initializers */
    RCC_Node *initpend;
    int strcount;

    /* IR of the current function */
    RCC_Func *f;
    int cur;                   /* current block */
    int leaftab[256];
    RCC_Func *freefn;

    /* optimizer */
    int *ord, nord;            /* blocks in reverse postorder */
    int *wl, nwl;
    struct RCC_Var *var; int nvar, cvar, varchg;
    struct RCC_Def { int b, var, v; } *def; int ndef, cdef;
    int *phis; int nphis, cphis; /* phis of loop headers to complete */
    int allesc;
    int quot[5];               /* the last division expanded: operands, block, signedness, quotient */
    struct RCC_Seg *seg; int nseg, cseg;
    struct RCC_Home { int off, wide; uint64_t *occ; } *homes; int nhome, chome;
    int *land; int nland, cland; /* retargeted jumps: block, successor number, old target */

    /* code generation */
    char *cp;                  /* where the next instruction byte goes */
    int *loc; int cloc;        /* value -> register, or negative frame offset */
    int frame;                 /* bytes of stack frame in use */
    uint64_t busy, usedcallee; /* registers holding values; callee-saved ones used */
    int regval[64], calleeoff[64];
    int *freehome; int nfree, cfree;
    int dead[300], ndead;
    int *fix; int nfix, cfix;  /* branch fixups: code offset, block, kind */
    int fnstart, prologue_at, ldtmp, regsave;
    int framesize;             /* arm64: set if the stack pointer never moves in this function */
    int noeh, narrow; /* C++ without exceptions; with narrowing in braces */
    int noframe;
    struct { uint64_t bits; int sym, unit; } fcache[64];
    int unit;

    /* link state */
    RCC_Sec *sec; int nsec, csec;
    RCC_LSym *lsym; int nlsym, clsym;
    RCC_Lib *dlls; int ndll, cdll;
    RCC_DynRel *dr; int ndr, cdr;
    int *weakal, nweakal, cweakal; /* COFF weak symbols, each followed by -default */
    int inlib;                 /* loading an archive member */
    const char *arname; char *ar; size_t arsize;
    int gotsec, pltsec, pie;   /* pie: the load address is not known */
    uint64_t tlsend;           /* thread pointer relative to the TLS block */
    RCC_Sym **groups; int ngroups, cgroups; /* COMDAT signatures seen */
    const char **libpath; int nlibpath, clibpath;
    const char *cxxlib; /* r++: name of the C++ library */
    const char *lang;     /* of -x, or NULL: by the name of the file */
    int cstd, cgnu;       /* -std for C: a year, and whether GNU extensions are on */
    int std, gnu;         /* the same for the current file, which may be C++ */
    const char *entry, *dynlinker, *soname, *rpath, *outfile;
    char *image; size_t imagesize;
    int relocated, defaultlibs, inmem, gotdata;
    RCC_HostSym *host; int nhost, chost;
    RCC_EXT_STATE
};

#define RCC_ALIGN(x, a) (((x) + (a) - 1) & ~((a) - 1))

/* the location of a place in the file being read */
#define RCC_LEXLOC(S, s) ((S)->inc[(S)->ninc - 1].f->base + (uint32_t)((s) - (S)->inc[(S)->ninc - 1].f->buf))

/* util.c */
static void *RCC_grow(RCC_State *S, void *p, int *cap, int elem);
static void *RCC_alloc(RCC_State *S, RCC_Arena *A, size_t n);
static void RCC_error(RCC_State *S, uint32_t loc, const char *fmt, ...);
static void RCC_warn(RCC_State *S, uint32_t loc, const char *fmt, ...);
static void RCC_since(RCC_State *S, uint32_t loc, int c, int cxx, int ext, const char *what);
/* the object format back ends */
static void RCC_copyalias(RCC_State *S, int sym, uint64_t at);

#endif
