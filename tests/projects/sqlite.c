/* All of SQLite as one file. rcc has no 128-bit integers, which SQLite assumes
   of every compiler like GCC unless told otherwise. */
#define SQLITE_DISABLE_INTRINSIC
#define SQLITE_THREADSAFE 0
#define SQLITE_OMIT_LOAD_EXTENSION 1
#include "sqlite3.c"
