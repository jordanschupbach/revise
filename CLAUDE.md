# revise

A small, fast, embeddable C/C++ compiler, written in C99.

- **`rcc`**: the C compiler
- **`r++`**: the C++ compiler, a separate project built on top of `rcc`

These goals apply to every change. If a change would trade one goal against
another, say so and ask rather than quietly picking a side.

## Goals

1. **Fast compilation.** `rcc` builds itself and other C projects as fast as
   possible.
2. **Fast output.** It can also generate performant code.
3. **Small codebase.** It stays small enough to embed easily in other programs.
4. **Self-hosting.** It can compile its own source.
5. **Cross-platform.** It supports Linux, macOS and Windows.

## Rules

### Language and naming
- Write all of the codebase, including `r++`, in C99. Avoid compiler-specific
  extensions, since `rcc` must be able to compile the code too.
- Prefix code with `RCC_` to prevent name clashes in host programs. In the
  single-file builds, all sources share one translation unit, so file-local
  (`static`) names and macros can clash too.

### Project structure
- Keep `rcc` and `r++` separate, including in the build system. `rcc` must build
  and embed without any `r++` code, and must never depend on it.
- Keep the Linux, macOS and Windows backends separate from each other, and put
  as much as possible in common code. Duplicate code across backends only with a
  really good reason, stated in a comment.

### Build
- The build system must be able to generate single header/source file artifacts
  for embedding: one for C, one for C++ and, if necessary, a combined C/C++ one.
- Generate these files from the normal sources; never edit them by hand.
- Maintain the Nix flake (`flake.nix`): update it whenever tools or build steps
  change. The project must still build without Nix, which does not run natively
  on Windows.

## Before finishing a change

- Does `rcc` still compile itself, and do the tests pass?
- Do the single-file artifacts still generate and compile?
- Is platform-specific code confined to its backend?
- Did compile speed, output speed or code size get worse? Measure instead of
  guessing, and report any regression.

If a check cannot be run yet because that part does not exist, say so.
