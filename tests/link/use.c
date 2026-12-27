#include <stdio.h>
#ifdef USE_DLL
__declspec(dllimport)
#endif
extern int lib_var, lib_table[]; const char *lib_name(void); int *lib_ptr(void); int lib_hidden(void);
static const char *(*fp)(void) = lib_name;
#ifdef USE_DLL
static int *elem; /* the address of an imported variable is not a constant */
#else
static int *elem = &lib_table[1];
#endif
int main(void) {
#ifdef USE_DLL
    elem = &lib_table[1];
#endif
    if (lib_ptr() != &lib_var || fp != lib_name) return puts("addresses differ"), 1;
    printf("%d %s %d %d\n", lib_var, fp(), *elem, lib_hidden());
    return 0;
}
