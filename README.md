# revise

`rcc` is a small, fast, embeddable C compiler (C89 to C23), and `r++` a C++ compiler
(C++98 to C++26) built on top of it; both are written in C99. They have their own preprocessor,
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

`r++` is used the same way. It takes `.cpp`, `.cc`, `.cxx`, `.C`, `.c++`, `.cppm` and `.ixx` files as
C++ and `.c` files as C, also together in one command.

| option | |
|---|---|
| `-c`, `-E`, `-o FILE` | object file only, preprocess only, output name |
| `-O0`, `-O1`, `-O2` | optimization: none (default, fastest to compile) or on; `-O1` and `-O2` are the same today |
| `-IDIR`, `-isystem DIR`, `-DX=Y`, `-UX`, `-include FILE`, `-nostdinc` | preprocessor |
| `-LDIR`, `-lNAME`, `-shared`, `-static`, `-pie`, `-rdynamic`, `-nostdlib`, `-Wl,...` | linker |
| `-fPIC`, `-funsigned-char`, `-g` | code; `-g` keeps the symbol table, there is no line information |
| `-std=` | `c89`, `c95` (`iso9899:199409`), `c99`, `c11`, `c17`, `c23`, or `gnu89` and so on; `gnu17` is the default. `-ansi` is `c89` |
| `-std=`, `r++` only | `c++98`, `c++03`, `c++11`, `c++14`, `c++17`, `c++20`, `c++23`, `c++26`, or `gnu++98` and so on; `gnu++17` is the default |
| `-x c`, `-x c++`, `-x none` | language of the files after it, whatever their names |
| `-fno-exceptions`, `-stdlib=libc++`, `-Wno-narrowing` | `r++` only: no clean-up code for exceptions, LLVM's library instead of libstdc++, allow narrowing in braces |
| `-fcontract-evaluation-semantic=` | `r++` only: what C++26 contracts do: `ignore`, `observe`, `enforce` (default) or `quick_enforce` |
| `-MD`, `-MMD`, `-MF FILE`, `-MT NAME` | makefile fragment with the headers used |
| `-w`, `-Wall`, `-Werror` | warnings |
| `--target=` | `x86_64-linux`, `aarch64-linux`, `aarch64-macos`, `x86_64-windows` |

Other `-f`, `-m` and `-W` options are accepted and ignored.

**Versions of the languages.** A feature that the chosen version does not have
is an error that names the version it needs. The `gnu` versions also allow what
GCC allowed before it was standard, such as `//` in `gnu89`. System headers may
use everything. One command can name a version of each language: `-std=c99`
does not change how C++ files are compiled. `tests/std/c.txt` and
`tests/std/c++.txt` list the features with their versions; those marked `!` are
missing. In a function or template that is never used, only the outline is
checked.

**Modules** (C++20). Compiling a file with `export module NAME;` also writes
`NAME.rcm` into the current directory, and `import NAME;` reads it from there or
from the directories given with `-I`. So interfaces come first:

    r++ -std=c++20 shapes.cppm main.cpp -o program

`import <header>;` includes the header once. `import std;` works without preparation
in C++23. A `.rcm` file only suits the `r++` that wrote it; the objects can be linked
with those of g++. Macros of headers included at the top of an interface are
visible to files that import it, and names that an interface declares `static` can clash
with those of an implementation file.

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

What nests too deeply is an error. The limit suits a thread with 8 MiB of stack, or
1 MiB on Windows; define `RCC_STACK`, in bytes, to compile in a smaller one.

## What is missing in both

- C23: decimal floating point, which the standard makes optional. `_BitInt` has at
  most 64 bits, the least that the standard allows.
- `<threads.h>` is there if the C library of the system has it.
- Extensions: inline assembly (only empty statements), vector types, nested
  functions, 128-bit integers (`r++` has them), `_Float16`, variable-length arrays as structure members. `rcc` defines `__GNUC__` because the system
  headers need it; code that then assumes 128-bit integers must be told not to
  (SQLite: `-DSQLITE_DISABLE_INTRINSIC`).
- Structures aligned to more than 16 bytes, passed by value on the stack, may
  arrive less aligned.
- Thread-local variables in code that runs from memory, and linking objects of other
  compilers that use thread-local variables and were made with `-fPIC`.
- Debugging information, `-S`.
- `sqrt` does not set `errno` when optimizing.
- Functions that use `setjmp` or computed `goto` are not optimized.

## What is missing in r++

- C++23: characters by name (`\N{...}`), whose table would add hundreds of KiB, and the
  optional types of `<stdfloat>`.
- C++26: some corners of reflection, and some wrong uses of it that should be errors. The
  library is the installed one: `<meta>` is built in, other new headers are there if
  libstdc++ or libc++ has them. libstdc++ has `<simd>` only for x86-64.
- Vector types (`vector_size`) and `<simd>` use SSE2 or NEON instructions, 16 bytes at a time. What
  has none is computed one element at a time: division of integers, a different shift for
  each element, conversions between elements of different sizes, and vectors of less than
  8 bytes. Loops are not turned into vector code. Vectors are passed to functions as g++ does
  (clang++ differs from it for less than 8 and more than 16 bytes). There are no `<immintrin.h>` intrinsics, but
  `__builtin_elementwise_sqrt` takes roots, as in clang++.
- C++98: `export` in front of templates is ignored, with a warning.
- Some wrong programs compile: errors in functions that are never used, and some
  wrong uses of `consteval` functions and friends.
- The constraints of templates are not part of the names in object files, so two that differ
  only in those can clash with each other, and with objects of the newest g++.
- Extensions: decimal types, `ifunc`, conversions from member function pointers to
  functions, local labels, user-defined literals of the GNU kinds; and
  variable-length arrays.
- Rare corners of the language: `make test-rxx` compares with g++; of GCC's own
  run-time tests for C++20 and C++23, 284 of 294 pass.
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
