# usage: link.sh RCC DIR: linking, alone and together with another compiler.
# Other targets: RCC includes --target, OTHER_CC is a compiler for the target,
# RUNNER runs its programs, and WINDOWS or MACOS is set for those systems.
rcc=$1 d=$2/link; other=${OTHER_CC:-gcc} run=${RUNNER:-}
mkdir -p "$d"; fail=0
want="7 lib 11 15"
go() { $run "$@" 2>&1 | tr -d '\r'; }
ok() { if [ "$2" = "$3" ]; then echo "link $1: ok"; else echo "link $1: FAILED (got '$2')"; fail=1; fi; }
have() { command -v "$1" >/dev/null; }
for o in -O0 -O2; do
    if have "$other"; then # calling convention, both ways
        $rcc $o -w -c tests/link/abi_main.c -o "$d/m1.o" && "$other" -w -O1 -c tests/link/abi_impl.c -o "$d/i1.o"
        "$other" -w -O1 -c tests/link/abi_main.c -o "$d/m2.o" && $rcc $o -w -c tests/link/abi_impl.c -o "$d/i2.o"
        ok "abi $o" "$($rcc "$d/m1.o" "$d/i1.o" -o "$d/a.exe" 2>&1 && go "$d/a.exe")" "abi ok"
        ok "abi reversed $o" "$($rcc "$d/m2.o" "$d/i2.o" -o "$d/b.exe" 2>&1 && go "$d/b.exe")" "abi ok"
        ok "abi, other linker $o" "$("$other" "$d/m1.o" "$d/i1.o" -o "$d/c.exe" 2>&1 && go "$d/c.exe")" "abi ok"
    fi
    $rcc $o -c tests/link/lib.c -o "$d/lib.o"
    ok "separate files $o" "$($rcc $o tests/link/use.c tests/link/lib.c -o "$d/s.exe" 2>&1 && go "$d/s.exe")" "$want"
    if [ -n "${WINDOWS:-}" ]; then
        $rcc $o -shared tests/link/lib.c -o "$d/t.dll"
        ok "DLL $o" "$($rcc $o -DUSE_DLL tests/link/use.c "$d/t.dll" -o "$d/e.exe" 2>&1 && go "$d/e.exe")" "$want"
        if have "$other"; then
            ok "DLL, other linker $o" "$("$other" -DUSE_DLL tests/link/use.c "$d/t.dll" -o "$d/e2.exe" 2>&1 && go "$d/e2.exe")" "$want"
            "$other" -shared tests/link/lib.c -o "$d/u.dll" -Wl,--out-implib,"$d/libu.dll.a"
            ok "other DLL $o" "$($rcc $o -DUSE_DLL tests/link/use.c -L"$d" -lu -o "$d/e3.exe" 2>&1 && go "$d/e3.exe")" "$want"
        fi
    elif [ -n "${MACOS:-}" ]; then
        $rcc $o -shared tests/link/lib.c -o "$d/libt.dylib" -install_name "$d/libt.dylib"
        ok "dylib $o" "$($rcc $o tests/link/use.c -L"$d" -lt -o "$d/e" 2>&1 && go "$d/e")" "$want"
        "$other" -shared tests/link/lib.c -o "$d/libu.dylib" -install_name "$d/libu.dylib"
        ok "other dylib $o" "$($rcc $o tests/link/use.c -L"$d" -lu -o "$d/e2" 2>&1 && go "$d/e2")" "$want"
        ok "dylib, other linker $o" "$("$other" tests/link/use.c "$d/libt.dylib" -o "$d/e3" 2>&1 && go "$d/e3")" "$want"
    else
        $rcc $o -shared -fPIC tests/link/lib.c -o "$d/libt.so" -Wl,-soname,libt.so
        for pie in "" -pie; do
            ok "shared library $pie $o" "$($rcc $pie $o tests/link/use.c -L"$d" -lt -o "$d/e" -Wl,-rpath,"$(cd "$d" && pwd)" 2>&1 && go "$d/e")" "$want"
        done
    fi
    if have ar; then
        rm -f "$d/libs.a"; ${AR:-ar} rcs "$d/libs.a" "$d/lib.o"
        ok "archive $o" "$($rcc $o tests/link/use.c "$d/libs.a" -o "$d/f.exe" 2>&1 && go "$d/f.exe")" "$want"
    fi
done
if [ -n "${WINDOWS:-}" ]; then # functions to call when threads start and end, in the order of the sections' names
    $rcc tests/link/tls_calls.c -o "$d/tc.exe" && ok "callbacks" "$(go "$d/tc.exe")" 12
    if have "$other"; then
        "$other" -c tests/link/tls_calls.c -o "$d/tc1.o" && $rcc "$d/tc1.o" -o "$d/tc1.exe" && ok "callbacks from $other" "$(go "$d/tc1.exe")" 12
        $rcc -c tests/link/tls_calls.c -o "$d/tc2.o" && "$other" "$d/tc2.o" -o "$d/tc2.exe" && ok "callbacks for $other" "$(go "$d/tc2.exe")" 12
    fi
fi
$rcc tests/link/use.c -o "$d/u" 2>"$d/log" && fail=1
grep -q "undefined symbols*: '_\?lib_" "$d/log" && echo "link undefined symbol: ok" || { echo "link undefined symbol: FAILED"; fail=1; }
exit $fail
