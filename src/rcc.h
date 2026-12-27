/* rcc: a small, fast, embeddable C compiler. Public API. */
#ifndef RCC_H
#define RCC_H
#ifdef __cplusplus
extern "C" {
#endif

#define RCC_VERSION "0.1.0"

typedef struct RCC_State RCC_State;

/* Receives each diagnostic as one string, without a trailing newline. */
typedef void RCC_DiagFn(void *user, const char *msg);

/* A state holds one output (program, object or in-memory image). Any number of
   states can exist at once; the library has no global mutable state. */
RCC_State *RCC_new(void);
void RCC_delete(RCC_State *S);
void RCC_set_diag(RCC_State *S, RCC_DiagFn *fn, void *user);

/* Applies one command-line style option, e.g. "-O2", "-Idir", "-DX=1", "-lm",
   "-shared", "--target=x86_64-linux". Returns 0, or -1 if it is unknown. */
int RCC_option(RCC_State *S, const char *opt);

/* All of these return 0 on success and -1 after reporting an error. */
int RCC_add_file(RCC_State *S, const char *path); /* .c, .o, .a, .so, .dll */
int RCC_compile_string(RCC_State *S, const char *name, const char *src);
int RCC_write_object(RCC_State *S, const char *path);
int RCC_write_exe(RCC_State *S, const char *path);

/* In-memory use: define host symbols, relocate, then look up or run. */
int RCC_define_symbol(RCC_State *S, const char *name, void *addr);
int RCC_relocate(RCC_State *S);
void *RCC_symbol(RCC_State *S, const char *name);
int RCC_run(RCC_State *S, int argc, char **argv);

/* The command-line driver, as used by the rcc program. */
int RCC_main(int argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif
