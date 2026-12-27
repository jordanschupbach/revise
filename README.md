# revise

`rcc` is a small, fast, embeddable C99 compiler written in C99. It has its own
preprocessor, optimizer, assembler and linker, compiles itself, and builds from
one command with no dependencies:

    cc src/rcc.c -o rcc

It produces programs, shared libraries and object files for x86-64 and arm64
Linux, arm64 macOS and x86-64 Windows, from any of them, and can also run C
directly from memory. (`r++`, a C++ compiler on top of it, is not started.)

## Building

| | |
|---|---|
| Linux, macOS | `make` (uses `tcc`; `make CC=cc` for another compiler) |
| Windows | `build.bat`, with MSVC, gcc or tcc |
| Nix | `nix develop` for a shell with every tool, `nix build` for `rcc` itself |

`make` also writes `build/rcc.h`, the single-file version. `make test` runs the
tests, `make bench` the benchmarks; results are in `bench/RESULTS.md`.

## Command line

    rcc [options] file...                      compile and link
    rcc [options] -run file.c [arguments]      compile and run from memory

| option | |
|---|---|
| `-c`, `-E`, `-o FILE` | object file only, preprocess only, output name |
| `-O0`, `-O1`, `-O2` | optimization: none (default, fastest to compile) or on; `-O1` and `-O2` are the same today |
| `-IDIR`, `-isystem DIR`, `-DX=Y`, `-UX`, `-include FILE`, `-nostdinc` | preprocessor |
| `-LDIR`, `-lNAME`, `-shared`, `-static`, `-pie`, `-rdynamic`, `-nostdlib`, `-Wl,...` | linker |
| `-fPIC`, `-funsigned-char`, `-g` | code; `-g` keeps the symbol table, there is no line information |
| `-MD`, `-MMD`, `-MF FILE`, `-MT NAME` | makefile fragment with the headers used |
| `-w`, `-Wall`, `-Werror` | warnings |
| `--target=` | `x86_64-linux`, `aarch64-linux`, `aarch64-macos`, `x86_64-windows` |

Other `-f`, `-m`, `-W` and `-std=` options are accepted and ignored.

**Headers and libraries.** `rcc` uses the C library of the system. It looks in
the usual places, and first in the directories named by `RCC_INCLUDE_PATH` and
`RCC_LIBRARY_PATH`; `RCC_DYNAMIC_LINKER` sets the loader of Linux programs. For
another target the names are, for example, `RCC_X64_WINDOWS_INCLUDE_PATH` or
`RCC_ARM64_LINUX_LIBRARY_PATH`. Windows needs the headers and libraries of
mingw-w64. On Linux, `-static` with glibc also needs the directory of `libgcc.a`
(`dirname $(gcc -print-libgcc-file-name)`). macOS needs the SDK, found through `SDKROOT` or in its usual place.

## Embedding

Copy `build/rcc.h` into your project. In one C file:

```c
#define RCC_IMPLEMENTATION
#include "rcc.h"

static int twice(int x) { return 2 * x; }

int main(void) {
    union { void *p; int (*fn)(int); } f;
    RCC_State *S = RCC_new();
    RCC_option(S, "-O2");
    f.fn = twice;
    RCC_define_symbol(S, "twice", f.p);
    if (RCC_compile_string(S, "demo.c", "int twice(int); int f(int x) { return twice(x) + 1; }") || RCC_relocate(S)) return 1;
    f.p = RCC_symbol(S, "f");
    printf("%d\n", f.fn(20)); /* 41 */
    RCC_delete(S);            /* also frees the compiled code */
    return 0;
}
```

Everywhere else, include it without the `#define`. From C++, include it the same
way for the declarations and keep the implementation in a C file. Every name
starts with `RCC_`. All state is in the `RCC_State`, so independent states can be
used from different threads. Errors go to `stderr`, or to the function given to
`RCC_set_diag`; functions return -1 after an error, and the state can then only
be deleted.

| function | |
|---|---|
| `RCC_new`, `RCC_delete` | one output: a program, an object file or code in memory |
| `RCC_option` | any option from the table above that takes no separate argument |
| `RCC_compile_string`, `RCC_add_file` | adds C source, objects, archives or shared libraries |
| `RCC_write_exe`, `RCC_write_object` | writes the output; `-shared` makes `RCC_write_exe` write a library |
| `RCC_define_symbol`, `RCC_relocate`, `RCC_symbol`, `RCC_run` | code in memory |

## What is missing

- C99: `_Complex`, and variable-length arrays as structure members.
- Extensions: inline assembly (only empty statements), vector types, nested
  functions, 128-bit integers. `rcc` defines `__GNUC__` because the system
  headers need it; code that then assumes 128-bit integers must be told not to
  (SQLite: `-DSQLITE_DISABLE_INTRINSIC`).
- Structures aligned to more than 16 bytes, passed by value on the stack, may
  arrive less aligned.
- Thread-local variables in code that runs from memory.
- Debugging information, `-S`.
- `sqrt` does not set `errno` when optimizing.
- Functions that use `setjmp` or computed `goto` are not optimized.

## Tests

| command | |
|---|---|
| `make test` | features, errors, options, API, linking with other compilers' objects, self-compilation three times over, and the other targets through qemu and wine |
| `make test-projects` | Lua (its own test suite), SQLite and zlib; first `sh tests/projects.sh fetch build/projects` |
| `make fuzz` | random programs from csmith, compared with gcc |
| `make check-warnings`, `make check-sanitize` | gcc and clang with strict warnings; address and undefined-behaviour sanitizers |
