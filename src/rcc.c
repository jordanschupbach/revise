/* The whole compiler as one translation unit: "cc src/rcc.c -o rcc" builds it.
   Define RCC_NO_MAIN to build the library without the command-line program. */
#include "internal.h"
#include "util.c"
#include "host.c"
#include "pp.c"
#include "ir.c"
#include "type.c"
#include "gen.c"
#include "parse.c"
#include "complex.c"
#include "atomic.c"
#include "decl.c"
#include "opt.c"
#include "cg.c"
#include "ra.c"
#include "arch/x64.c"
#include "arch/arm64.c"
#include "link.c"
#include "runtime.c"
#include "os/linux.c"
#include "os/windows.c"
#include "os/macos.c"
#include "load.c"
#include "run.c"
#include "api.c"

#ifndef RCC_NO_MAIN
int main(int argc, char **argv) { return RCC_main(argc, argv); }
#endif
