# usage: cross.sh RCC DIR: the feature and link tests for every other system
# that can be tried from Linux. A system whose tools are missing is skipped.
rcc=$1 dir=$2; fail=0
have() { for i; do command -v "$i" >/dev/null || return 1; done; }
report() { # name: prints the failures and the totals
    grep -v ": ok" "$dir/$1/log" | head -40; cat "$dir/$1/link.log" | grep -v ": ok"
    echo "$1: $(tail -1 "$dir/$1/log"); $(grep -c ": ok" "$dir/$1/link.log") link and self-build tests ok"
    [ -f "$dir/$1/ok" ] || fail=1
}
# rcc built for the other system must build itself there, bit for bit
selfbuild() { # name flags runner prefix-of-environment-names
    d=$dir/$1; eval "inc=\$RCC_$4_INCLUDE_PATH lib=\$RCC_$4_LIBRARY_PATH ldso=\$RCC_$4_DYNAMIC_LINKER"
    if [ "$3" = wine ]; then inc="Z:$inc" lib=$(echo "Z:$lib" | sed 's/:\//;Z:\//g; s/^Z;Z/Z/'); fi
    mkdir -p "$d/two"; $rcc $2 src/rcc.c -o "$d/rcc.exe" || return
    RCC_INCLUDE_PATH=$inc RCC_LIBRARY_PATH=$lib RCC_DYNAMIC_LINKER=$ldso timeout 100 $3 "$d/rcc.exe" src/rcc.c -o "$d/two/rcc.exe" && cmp "$d/rcc.exe" "$d/two/rcc.exe" && echo "self-build: ok"
}
suite() { # name flags runner prefix: runs everything for one system
    mkdir -p "$dir/$1"; rm -f "$dir/$1/ok"
    "$dir/test" -rcc "timeout 10 $rcc $2" -tmp "$dir/$1" -norun -wrap "timeout 30 $3" tests/run/*.c > "$dir/$1/log" 2>&1; a=$?
    RUNNER=$3 sh tests/link.sh "$rcc $2" "$dir/$1" > "$dir/$1/link.log" 2>&1; b=$?
    selfbuild "$@" >> "$dir/$1/link.log" 2>&1 && [ $a = 0 ] && [ $b = 0 ] && touch "$dir/$1/ok"
}
arm=aarch64-unknown-linux-gnu-gcc win=x86_64-w64-mingw32
if have qemu-aarch64 $arm; then
    OTHER_CC=$arm suite linux-arm64 --target=aarch64-linux qemu-aarch64 ARM64_LINUX &
    if have clang ld64.lld; then # no Mac needed: see macho_run.c
        m=$dir/macos-arm64; mkdir -p "$m"
        $arm -O1 tests/macho_run.c -o "$m/macho_run" -lm
        # what the tests use, from glibc's list of functions; macOS names start with '_'
        names=$(aarch64-unknown-linux-gnu-nm -D --defined-only "$($arm -print-file-name=libc.so.6)" "$($arm -print-file-name=libm.so.6)" | sed -n 's/.* [TWiDBV] \([a-z_][A-Za-z0-9_]*\)@.*/_\1/p' | sort -u | tr '\n' ',' | sed 's/,$//; s/,/, /g')
        cat > "$m/libSystem.tbd" <<TBD
--- !tapi-tbd
tbd-version: 4
targets: [ arm64-macos ]
install-name: /usr/lib/libSystem.B.dylib
exports:
  - targets: [ arm64-macos ]
    symbols: [ $names, _atexit, _sys_icache_invalidate, __tlv_bootstrap, dyld_stub_binder ]
...
TBD
        cat > "$m/clang" <<SH
#!/bin/sh
# clang and lld as a compiler for macOS, with glibc's headers
case " \$* " in *" -c "*) exec clang --target=arm64-apple-macos11 -fno-stack-protector -U__nonnull -isystem "$RCC_ARM64_LINUX_INCLUDE_PATH" "\$@" 2>"$m/clang.log";; esac
i=0; args=
for a; do case \$a in *.c) i=\$((i+1)); "\$0" -c "\$a" -o "$m/clang\$i.o" || exit; a=$m/clang\$i.o;; -shared) a=-dylib;; esac; args="\$args \$a"; done
exec ld64.lld -arch arm64 -platform_version macos 11.0 11.0 \$args "$m/libSystem.tbd"
SH
        chmod +x "$m/clang"
        export RCC_ARM64_MACOS_INCLUDE_PATH="$RCC_ARM64_LINUX_INCLUDE_PATH" RCC_ARM64_MACOS_LIBRARY_PATH="$m"
        MACOS=1 AR=llvm-ar OTHER_CC=$m/clang suite macos-arm64 --target=aarch64-macos "qemu-aarch64 $m/macho_run" ARM64_MACOS &
    else echo "macos-arm64: skipped (needs clang and ld64.lld)"; fi
else echo "linux-arm64, macos-arm64: skipped (need $arm and qemu-aarch64)"; fi
if have wine $win-gcc; then
    WINEPREFIX=$(mkdir -p "$dir/wine" && cd "$dir/wine" && pwd) WINEDEBUG=-all DISPLAY=; export WINEPREFIX WINEDEBUG DISPLAY
    WINDOWS=1 OTHER_CC=$win-gcc AR=$win-ar suite windows-x64 --target=x86_64-windows wine X64_WINDOWS &
else echo "windows-x64: skipped (needs $win-gcc and wine)"; fi
wait
for t in linux-arm64 macos-arm64 windows-x64; do [ -f "$dir/$t/link.log" ] && report $t; done
exit $fail
