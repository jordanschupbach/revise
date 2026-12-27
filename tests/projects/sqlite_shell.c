/* The command line of SQLite; it cannot share a file with the library. */
#define SQLITE_THREADSAFE 0
#define SQLITE_OMIT_LOAD_EXTENSION 1
#include <shell.c>
