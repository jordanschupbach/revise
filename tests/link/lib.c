int lib_var = 7; int lib_table[3] = {10, 11, 12}; static int hidden = 5;
const char *lib_name(void) { return "lib"; }
int *lib_ptr(void) { return &lib_var; }
static void __attribute__((constructor)) init(void) { hidden += 10; }
int lib_hidden(void) { return hidden; }
