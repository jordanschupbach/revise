/* functions for atexit, also when running from memory */
#include <stdio.h>
#include <stdlib.h>
static void first(void) { puts("first"); }
static void second(void) { puts("second"); }
static void extra(void) { puts("extra"); }
int main(int argc, char **argv) {
    int i;
    (void)argv;
    atexit(first);
    atexit(second);
    for (i = 0; i < 3; i++) atexit(extra);
    puts("main");
    if (argc < 5) exit(0);
    return 1;
}
