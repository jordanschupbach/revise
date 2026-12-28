# usage: driver.sh RCC DIR: command-line options, warnings and exit codes
case $1 in /*) rcc=$1;; *) rcc=$PWD/$1;; esac
rm -rf "$2/driver"; mkdir -p "$2/driver/inc"; cd "$2/driver" || exit 1
fail=0
t() { # name condition...: the condition is a command that must succeed
    n=$1; shift; if "$@" > /dev/null 2>&1; then echo "driver $n: ok"; else echo "driver $n: FAILED"; fail=1; fi
}
not() { ! "$@"; }
has() { grep -qF -e "$2" "$1"; }
code() { want=$1; shift; "$@" > out 2>&1; [ $? = "$want" ]; }

echo 'int shared_value(void);' > inc/dep.h
echo '#define FORCED 5' > forced.h
cat > a.c <<'C'
#include <stdio.h>
#include "dep.h"
#ifndef N
#define N 1
#endif
int main(int argc, char **argv) { printf("%d %s %d\n", argc, argc > 1 ? argv[1] : "-", N); return shared_value(); }
C
echo 'int shared_value(void) { return 3; }' > b.c
t "several objects" "$rcc" -Iinc -c a.c b.c
t "default names" test -f a.o -a -f b.o
t "link objects" "$rcc" a.o b.o -o prog
t "exit code" code 3 ./prog x
t "arguments" has out "2 x 1"
t "separate -I and -D" "$rcc" -I inc -D N=7 a.c b.c -o prog
code 3 ./prog; t "-D value" has out "1 - 7"
"$rcc" -DN=7 -UN -Iinc a.c b.c -o prog; code 3 ./prog; t "-U" has out "1 - 1"
echo 'int main(void) { return FORCED; }' > f.c
cp b.c b.txt; t "-x" "$rcc" -x c b.txt -x none a.o -o prog
t "-include" code 5 "$rcc" -include forced.h -run f.c
echo 'int main(int argc, char **argv) { return argc * 10 + (argv[1][0] - 48); }' > r.c
t "-run passes arguments" code 32 "$rcc" -run r.c 2 -c
"$rcc" -E -DN=9 -Iinc a.c > pre.i; t "-E" has pre.i 'int shared_value(void);'
t "-E output compiles" "$rcc" -c pre.i -o pre.o
"$rcc" -MMD -MF a.d -MT target.o -Iinc -c a.c -o a.o
t "-MT" has a.d "target.o:"
t "-MMD lists own headers" has a.d "inc/dep.h"
t "-MMD leaves out system headers" not has a.d "stdio.h"
"$rcc" -MD -Iinc -c a.c -o a.o
t "-MD lists system headers" has a.d "stdio.h"

echo 'int main(void) { char *p = 5; return p == 0; }' > w.c
t "warning is no error" code 0 "$rcc" -c w.c
t "warning text" has out "w.c:1:28: warning:"
t "-Werror" code 1 "$rcc" -Werror -c w.c
code 0 "$rcc" -w -c w.c; t "-w" test ! -s out

t "missing file" code 1 "$rcc" -c nothing.c
t "names the missing file" has out "nothing.c"
t "unknown option" code 1 "$rcc" --nonsense a.c
t "no input" code 1 "$rcc"
t "-o with several objects" code 1 "$rcc" -c a.c b.c -o x.o
t "failed compile leaves no output" code 1 "$rcc" -c nothing.c -o no.o
t "no output file" test ! -f no.o
t "--version" code 0 "$rcc" --version
t "--help" code 0 "$rcc" --help
# the directories of a static C library and of libgcc
if [ -n "${RCC_STATIC_LIBC:-}" ]; then
    echo '#include <stdio.h>
#include <math.h>
#include <stdlib.h>
int main(int c, char **v) { char *p = malloc(10); p[0] = 0; printf("%.3f %s\n", sqrt(c * 2.0), p); return 4; }' > s.c
    t "-static" env RCC_LIBRARY_PATH="$RCC_STATIC_LIBC:$RCC_LIBRARY_PATH" "$rcc" -static s.c -lm -o static
    t "static program runs" code 4 ./static
    t "static program prints" has out "1.414"
fi
exit $fail
