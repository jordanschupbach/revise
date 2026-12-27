/* All of Lua as one file. */
#ifndef _WIN32
#define LUA_USE_POSIX
#endif
#include "src/lprefix.h"
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define LUA_CORE
#define LUA_LIB
#define lua_c
#include "src/luaconf.h"
#undef LUAI_FUNC
#undef LUAI_DDEC
#undef LUAI_DDEF
#define LUAI_FUNC static
#define LUAI_DDEC(def)
#define LUAI_DDEF static
#undef LUA_API
#define LUA_API static
#undef LUALIB_API
#define LUALIB_API static
#undef LUAMOD_API
#define LUAMOD_API static
#include "src/lzio.c"
#include "src/lctype.c"
#include "src/lopcodes.c"
#include "src/lmem.c"
#include "src/lundump.c"
#include "src/ldump.c"
#include "src/lstate.c"
#include "src/lgc.c"
#include "src/llex.c"
#include "src/lcode.c"
#include "src/lparser.c"
#include "src/ldebug.c"
#include "src/lfunc.c"
#include "src/lobject.c"
#include "src/ltm.c"
#include "src/lstring.c"
#include "src/ltable.c"
#include "src/ldo.c"
#include "src/lvm.c"
#include "src/lapi.c"
#include "src/lauxlib.c"
#include "src/lbaselib.c"
#include "src/lcorolib.c"
#include "src/ldblib.c"
#include "src/liolib.c"
#include "src/lmathlib.c"
#include "src/loadlib.c"
#include "src/loslib.c"
#include "src/lstrlib.c"
#include "src/ltablib.c"
#include "src/lutf8lib.c"
#include "src/linit.c"
#include "src/lua.c"
