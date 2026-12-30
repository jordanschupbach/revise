# usage: cxxdriver.sh R++ DIR: the options that only r++ has.
rxx=$1; case $rxx in /*) ;; *) rxx=$PWD/$rxx ;; esac
mkdir -p "$2/cxxdriver" && cd "$2/cxxdriver" || exit 1
n=0 fail=0
t() { if "${@:2}"; then n=$((n + 1)); else echo "cxxdriver: FAILED: $1"; fail=1; fi; }
ok() { printf '%s\n' "$1" > a.cpp; "$rxx" "${@:2}" -c a.cpp -o a.o > out 2>&1; }
no() { ! ok "$@"; }
has() { grep -qF -- "$1" out; }
lacks() { ! has "$1"; }

# every version has three names or fewer, and a strict and a GNU form
while read -r value names; do
    for v in $names; do
        for g in c gnu; do
            t "-std=$g++$v" ok "static_assert(__cplusplus == $value, \"\");" -std=$g++$v
        done
        t "-std=c++$v is strict" ok '#if !defined __STRICT_ANSI__ || defined linux
#error
#endif' -std=c++$v
        t "-std=gnu++$v is not" ok '#ifdef __STRICT_ANSI__
#error
#endif' -std=gnu++$v
    done
done <<'END'
201103L 11 0x
201402L 14 1y
201703L 17 1z
202002L 20 2a
202302L 23 2b
202400L 26 2c
END
for v in 98 03; do for g in c gnu; do
    t "-std=$g++$v" ok 'int a[__cplusplus == 199711L ? 1 : -1];' -std=$g++$v
done; done
t "C++17 is the default" ok 'static_assert(__cplusplus == 201703L);'
t "the last -std counts" ok 'static_assert(__cplusplus == 202400L);' -std=c++11 -std=c++26
t "-ansi" ok 'int a[__cplusplus == 199711L ? 1 : -1];' -ansi
t "an unknown version" no 'int x;' -std=c++27
t "is named" has 'c++27'
t "a feature that is too new" no 'consteval { }' -std=c++23
t "says which version has it" has '-std=c++26'
t "-std for C does not change C++" ok 'static_assert(__cplusplus == 201703L);' -std=c99

# headers in every version
for v in 11 14 17 20 23 26; do
    t "headers with -std=c++$v" ok '#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <algorithm>
#include <iostream>
#include <thread>' -std=c++$v
done

# contracts
con='int f(int i) pre(i > 0) { return i; } extern "C" int puts(const char *); int main() { f(0); puts("end"); }'
runs() { printf '%s\n' "$con" > c.cpp; "$rxx" -std=c++26 $3 c.cpp -o c.exe && { ./c.exe; } > out 2>&1; r=$?; [ "$1" = 0 ] && [ $r = 0 ] || { [ "$1" = 1 ] && [ $r != 0 ]; }; }
t "a violated contract ends the program" runs 1 x
t "and is reported" has 'int f(int): contract violation: pre(i > 0)'
t "enforce" runs 1 x -fcontract-evaluation-semantic=enforce
t "observe" runs 0 x -fcontract-evaluation-semantic=observe
t "observe reports it" has 'contract violation'
t "observe goes on" has end
t "ignore" runs 0 x -fcontract-evaluation-semantic=ignore
t "ignore does not report it" test "$(cat out)" = end
t "quick_enforce" runs 1 x -fcontract-evaluation-semantic=quick_enforce
t "quick_enforce does not report it" lacks "contract violation"
t "an unknown semantic" no 'int x;' -std=c++26 -fcontract-evaluation-semantic=maybe
echo "cxxdriver: $n passed"
exit $fail
