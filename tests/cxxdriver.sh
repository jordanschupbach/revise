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
# vectors are copied whole, not in halves: movups (%rsi), %xmm0; movups %xmm0, (%rdi); ret
if [ "$(uname -sm)" = "Linux x86_64" ]; then
    code() { od -An -v -tx1 a.o | tr -d ' \n' | grep -q "$1"; }
    t "a copy of a vector" ok 'typedef float V __attribute__((vector_size(16))); void f(V *a, const V *b) { *a = *b; }' -O2
    t "in one piece" code 0f10060f1107c3
fi
# an alias for a function that is not there, when the table of symbols is full: an error, not a crash
grows() {
    local k j s
    for k in $(seq 8186 8194); do
        s=
        for ((j = 0; j < k; j++)); do s+="int g$j(int x) { return x + $j; }"$'\n'; done
        ok "${s}extern \"C\" void h() __attribute__((alias(\"missing\")));" -O2
        [ $? = 1 ] && has missing || return 1
    done
}
t "a full table of symbols" grows
# shared libraries: thread_local variables that they share with the program,
# several directories to look for them in, and arguments from a file
if [ "$(uname)" = Linux ]; then
    mkdir -p d1 d2
    cat > tls.h <<'END'
#include <string>
inline thread_local std::string s; inline thread_local int n = 5; extern int data;
void set(); bool see(int);
END
    printf '#include "tls.h"\nint data = 4;\nvoid set() { n = 9; s = "lib"; }\nbool see(int i) { return n == i && s == "main"; }\n' > l1.cpp
    printf 'int other() { return 3; }\n' > l2.cpp
    printf '#include "tls.h"\nint other();\nint main() { set(); if (n != 9 || s != "lib") return 1; n = 2; s = "main"; return see(2) && other() + data == 7 ? 0 : 2; }\n' > m.cpp
    printf -- '-L"d1" -l1\n-Ld2 -l2 -Wl,-rpath,%s\n-Wl,-rpath,%s' "$PWD/d1" "$PWD/d2" > args
    t "a shared library" "$rxx" -shared -fPIC l1.cpp -o d1/lib1.so
    t "another one" "$rxx" -shared -fPIC l2.cpp -o d2/lib2.so
    t "arguments from a file" "$rxx" m.cpp @args -o m.exe
    t "shared thread_local variables" ./m.exe
    if command -v g++ > /dev/null; then
        t "g++ links to them" g++ -std=c++17 m.cpp @args -o m.exe
        t "and shares the variables" ./m.exe
    fi
fi
echo "cxxdriver: $n passed"
exit $fail
