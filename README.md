# revise

`rcc` is a small, fast, embeddable C99 compiler, and `r++` a C++17 compiler built
on top of it; both are written in C99. They have their own preprocessor,
optimizer, assembler and linker, compile themselves, and each builds from one
command with no dependencies:

    cc src/rcc.c -o rcc
    cc rxx/rxx.c -o r++

They produce programs, shared libraries and object files for x86-64 and arm64
Linux, arm64 macOS and x86-64 Windows, from any of them, and can also run code
directly from memory. `rcc` does not need anything in `rxx/`.

macOS and Windows have been tested from Linux only so far, with a stand-in
loader and Wine; the CI workflow is there to run on the real systems.

## Building

| | |
|---|---|
| Linux, macOS | `make` for `rcc`, `make r++` for `r++` (uses `tcc`; `make CC=cc` for another compiler) |
| Windows | `build.bat` for both, with MSVC, gcc or tcc |
| Nix | `nix develop` for a shell with every tool, `nix build` for `rcc`, `nix build .#rxx` for `r++` |

`make` also writes `build/rcc.h`, the single-file version, and `make r++` writes
`build/rxx.h`. `make test` and `make test-rxx` run the tests, `make bench` and
`make bench-rxx` the benchmarks; results are in `bench/RESULTS.md`.

## Command line

    rcc [options] file...                      compile and link
    rcc [options] -run file.c [arguments]      compile and run from memory

`r++` is used the same way. It takes `.cpp`, `.cc`, `.cxx`, `.C` and `.c++` files as
C++ and `.c` files as C, also together in one command.

| option | |
|---|---|
| `-c`, `-E`, `-o FILE` | object file only, preprocess only, output name |
| `-O0`, `-O1`, `-O2` | optimization: none (default, fastest to compile) or on; `-O1` and `-O2` are the same today |
| `-IDIR`, `-isystem DIR`, `-DX=Y`, `-UX`, `-include FILE`, `-nostdinc` | preprocessor |
| `-LDIR`, `-lNAME`, `-shared`, `-static`, `-pie`, `-rdynamic`, `-nostdlib`, `-Wl,...` | linker |
| `-fPIC`, `-funsigned-char`, `-g` | code; `-g` keeps the symbol table, there is no line information |
| `-x c`, `-x c++`, `-x none` | language of the files after it, whatever their names |
| `-fno-exceptions`, `-stdlib=libc++`, `-Wno-narrowing` | `r++` only: no clean-up code for exceptions, LLVM's library instead of libstdc++, allow narrowing in braces |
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

**The C++ library.** `r++` uses libstdc++, and libc++ on macOS. It looks for the headers
in the usual places, and first in the directories named by `RCC_CXX_INCLUDE_PATH`
(or `RCC_X64_WINDOWS_CXX_INCLUDE_PATH` and so on): those that
`g++ -x c++ -E -v /dev/null` prints with `c++` in them. If the library is not where the loader of
the system looks, `RCC_RPATH` names its directory for the programs. On Windows,
programs contain libstdc++, but `-run` needs `libstdc++-6.dll` on the `PATH`.
Objects follow the ABI of the system, so they can be linked with those of g++
and clang++.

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

`build/rxx.h` is used in the same way and compiles both C and C++; a file name
like `demo.cpp` makes `RCC_compile_string` take the source as C++. Use one of the
two files, not both.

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

## What is missing in both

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

## What is missing in r++

- Everything after C++17: concepts, coroutines, modules, `<=>`.
- Access to private members is not checked in general, so some wrong programs compile.
- Extensions: vector types, decimal types, `ifunc`, conversions from member function pointers to
  functions, local labels, user-defined literals of the GNU kinds; and
  variable-length arrays.
- Letters outside ASCII written as `\u` in names.
- Rare corners of the language: some covariant returns through virtual bases,
  ambiguity between nested `initializer_list` constructors, and lifetimes of
  temporaries in array members of aggregates.
- `thread_local` variables cannot be shared with objects of MinGW's g++, or be
  used in code that runs from memory.
- `r++` presents itself as GCC 9. With `-stdlib=libc++`, code that knows only
  clang to use libc++ may need help: doctest needs
  `-DDOCTEST_CONFIG_USE_STD_HEADERS`, and fmt 11.2 `-include stdlib.h` (with clang++ too).

## Tests

| command | |
|---|---|
| `make test` | features, errors, options, API, linking with other compilers' objects, self-compilation three times over, and the other targets through qemu and wine |
| `make test-projects` | Lua (its own test suite), SQLite and zlib; first `sh tests/projects.sh fetch build/projects` |
| `make test-rxx` | the same for `r++`: its tests on every target, objects mixed with those of g++ and clang++, the embedding API, self-compilation, and the C tests |
| `make test-rxx-projects` | the tests of fmt, nlohmann/json, pugixml and doctest, which must give the results they give with g++; first `bash tests/cxxprojects.sh fetch build/cxxprojects` |
| `make fuzz`, `make fuzz-rxx` | random programs from csmith, compared with gcc and g++ |
| `make check-warnings`, `make check-sanitize`, and `check-rxx-` for `r++` | gcc and clang with strict warnings; address and undefined-behaviour sanitizers |
