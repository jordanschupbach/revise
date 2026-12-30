# usage: cxxcross.sh R++ DIR: the C++ tests for every other system that can be
# tried from Linux, and objects mixed with those of another compiler there. A
# result is right if it is the one in tests/cxx, or what the other compiler's
# program prints (types differ in size). Systems whose tools are missing are skipped.
rxx=$1; mkdir -p "$2"; dir=$(cd "$2" && pwd); fail=0; ulimit -c 0; unset RCC_RPATH
have() { for i; do command -v "$i" >/dev/null || return 1; done; }
incs() { "$1" -x c++ -E -v /dev/null 2>&1 | sed -n 's/^ \(\/.*c++.*\)/\1/p' | while read -r i; do (cd "$i" && pwd); done | tr '\n' ':'; } # where a compiler has its C++ headers
libs() { "$1" '-###' x.cpp -o x 2>&1 | grep -o ' "*-L[^ "]*' | sed 's/.*-L//' | while read -r i; do (cd "$i" 2>/dev/null && pwd); done | awk '!a[$0]++' | tr '\n' ':'; }
one() { # -Ox test.cpp
    b=$(basename "$2" .cpp); p=$DIR/$b$1; std=$(sed -n "1,9s/.*flags: \([^*]*\).*/\1/p" "$2")
    $RXX -w $std $1 "$2" -o "$p.exe" -pthread > "$p.log" 2>&1 || { echo "$b $1: FAILED: $(head -1 "$p.log" | cut -c1-200)"; return; }
    timeout 60 $RUNNER "$p.exe" 2>"$p.err" | tr -d '\r' > "$p.out"
    cmp -s "$p.out" "tests/cxx/$b.out" && { echo "$b $1: ok"; return; }
    [ "$REF" ] && $REF -std=c++17 $std -w -O1 -D_USE_MATH_DEFINES "$2" -o "$p.ref.exe" 2>/dev/null && timeout 60 $RUNNER "$p.ref.exe" 2>/dev/null | tr -d '\r' | cmp -s "$p.out" - && { echo "$b $1: ok"; return; }
    echo "$b $1: FAILED: $(diff "$p.out" "tests/cxx/$b.out" | sed -n 2p | cut -c1-120) $(head -1 "$p.err" | cut -c1-120)"
}
export -f one
suite() { # name flags runner other-compiler tests-to-skip
    export DIR=$dir/cxx-$1 RXX="$rxx $2" RUNNER=$3 REF=$REF; mkdir -p "$DIR"
    for o in -O0 -O2; do for t in tests/cxx/*.cpp; do case " $5 " in *" $(basename "$t" .cpp) "*) ;; *) echo "$o $t";; esac; done; done |
        xargs -P "$(nproc 2>/dev/null || sysctl -n hw.ncpu)" -L 1 bash -c 'one "$0" "$1"' > "$DIR/log"
    grep -v ": ok" "$DIR/log"
    OTHER_CXX=$4 bash tests/cxxlink.sh "$RXX" "$DIR" > "$DIR/link.log"; l=$?; grep -v "combinations ok" "$DIR/link.log"
    bash tests/cxxmodules.sh "$RXX" "$DIR" > "$DIR/mod.log" || l=1; grep -v "^cxxmodules: [0-9]* ok" "$DIR/mod.log"
    echo "$1: $(grep -c ": ok" "$DIR/log") C++ tests ok, $(sed -n 's/cxxlink: \(.* ok\)/\1/p' "$DIR/link.log")"
    [ $l = 0 ] && ! grep -qv ": ok" "$DIR/log"
}
arm=aarch64-unknown-linux-gnu win=x86_64-w64-mingw32
if have qemu-aarch64 $arm-g++; then
    A=$(incs $arm-g++) L=$(cd "$(dirname "$($arm-g++ -print-file-name=libstdc++.so.6)")" && pwd)
    export RCC_ARM64_LINUX_CXX_INCLUDE_PATH=${RCC_ARM64_LINUX_CXX_INCLUDE_PATH:-$A} RCC_ARM64_LINUX_LIBRARY_PATH=$RCC_ARM64_LINUX_LIBRARY_PATH:$L RCC_ARM64_LINUX_RPATH=${RCC_ARM64_LINUX_RPATH:-$L}
    REF=$arm-g++ suite linux-arm64 --target=aarch64-linux qemu-aarch64 $arm-g++ simd || fail=1 # libstdc++ 16 has <simd> only for x64
    if have clang ld64.lld; then # programs for macOS run with Linux's libstdc++ in place of libc++: see macho_run.c
        m=$dir/cxx-macos-arm64; mkdir -p "$m"
        $arm-gcc -O1 tests/macho_run.c -o "$m/macho_run" -Wl,--no-as-needed -L"$L" -lstdc++ -lgcc_s -lm -Wl,-rpath,"$L"
        tbd() { # name more-symbols library...: what a library has, with the '_' of macOS
            n=$1 more=$2; shift 2
            printf -- '--- !tapi-tbd\ntbd-version: 4\ntargets: [ arm64-macos ]\ninstall-name: /usr/lib/%s\nexports:\n  - targets: [ arm64-macos ]\n    symbols: [ %s%s ]\n...\n' "$n" \
                "$($arm-nm -D --defined-only "$@" | sed -n 's/.* [TWiDBVRu] \([A-Za-z_][A-Za-z0-9_.]*\)@.*/_\1/p' | sort -u | tr '\n' ',' | sed 's/,$//; s/,/, /g')" "$more"
        }
        tbd libSystem.B.dylib ", _atexit, _sys_icache_invalidate, __tlv_bootstrap, __tlv_atexit, dyld_stub_binder" "$($arm-gcc -print-file-name=libc.so.6)" "$($arm-gcc -print-file-name=libm.so.6)" "$L/libgcc_s.so.1" > "$m/libSystem.tbd"
        tbd libc++.1.dylib "" "$L/libstdc++.so.6" > "$m/libc++.tbd"
        # new2 prints how many bytes new[] adds, which is more there; projects1 has names from glibc
        # Mixed objects: clang's linker leaves out the unwind tables that the stand-in can read
        cat > "$m/clang++" <<SH
#!/usr/bin/env bash
case " \$* " in *" -c "*) IFS=:; dirs=$RCC_ARM64_LINUX_CXX_INCLUDE_PATH:$RCC_ARM64_LINUX_INCLUDE_PATH; for i in \$dirs; do [ -d "\$i" ] && set -- "\$@" -isystem "\$i"; done
    exec clang -x c++ --target=arm64-apple-macos11 -femit-dwarf-unwind=always -fno-stack-protector -U__nonnull -D_GNU_SOURCE -D__Float32x4_t=float -D__Float64x2_t=float -nostdinc++ "\$@" 2>"$m/clang.log";; esac
exec $rxx --target=aarch64-macos "\$@"
SH
        chmod +x "$m/clang++"
        export RCC_ARM64_MACOS_CXX_INCLUDE_PATH=$RCC_ARM64_LINUX_CXX_INCLUDE_PATH RCC_ARM64_MACOS_INCLUDE_PATH=$RCC_ARM64_LINUX_INCLUDE_PATH RCC_ARM64_MACOS_LIBRARY_PATH=$m
        REF= suite macos-arm64 "--target=aarch64-macos -D__Float32x4_t=float -D__Float64x2_t=float -D_GNU_SOURCE" "qemu-aarch64 $m/macho_run" "$m/clang++" "new2 projects1 simd" || fail=1
    else echo "macos-arm64: skipped (needs clang and ld64.lld)"; fi
else echo "linux-arm64, macos-arm64: skipped (need $arm-g++ and qemu-aarch64)"; fi
if have wine $win-g++; then
    WINEPREFIX=${WINEPREFIX:-$(mkdir -p "$dir/wine" && cd "$dir/wine" && pwd)} WINEDEBUG=-all DISPLAY=; export WINEPREFIX WINEDEBUG DISPLAY
    A=$(incs $win-g++) L=$(libs $win-g++)$(dirname "$($win-g++ -print-file-name=libstdc++.a)")
    WINEPATH=$(echo "$L" | tr ':' '\n' | sed -n 's/\(.*\)\/lib$/Z:\1\/bin;Z:&/p' | tr '\n' ';'); export WINEPATH # its programs need DLLs
    export RCC_X64_WINDOWS_CXX_INCLUDE_PATH=${RCC_X64_WINDOWS_CXX_INCLUDE_PATH:-$A} RCC_X64_WINDOWS_LIBRARY_PATH=$RCC_X64_WINDOWS_LIBRARY_PATH:$L
    export RCC_X64_WINDOWS_INCLUDE_PATH=$RCC_X64_WINDOWS_INCLUDE_PATH:$($win-g++ -x c++ -E -v /dev/null 2>&1 | sed -n 's/^ \(\/[^ ]*mcfgthread[^ ]*\)$/\1/p')
    REF=$win-g++ suite windows-x64 --target=x86_64-windows wine $win-g++ || fail=1
    if [ "$(find $(echo "$L" | tr ':' ' ') -maxdepth 1 -name 'libstdc++-6.dll' 2>/dev/null)" ]; then # r++ as a Windows program, running programs from memory
        paths() { echo "$1" | sed 's,:/,;Z:/,g; s,^/,Z:/,'; }
        DIR=$dir/cxx-windows-x64; export DIR
        $rxx --target=x86_64-windows -O2 rxx/rxx.c -o "$DIR/r++.exe" || fail=1
        RCC_INCLUDE_PATH=$(paths "$RCC_X64_WINDOWS_INCLUDE_PATH") RCC_LIBRARY_PATH=$(paths "$RCC_X64_WINDOWS_LIBRARY_PATH") RCC_CXX_INCLUDE_PATH=$(paths "$RCC_X64_WINDOWS_CXX_INCLUDE_PATH"); export RCC_INCLUDE_PATH RCC_LIBRARY_PATH RCC_CXX_INCLUDE_PATH
        grep -L "skip-run:" tests/cxx/*.cpp | xargs -P "$(nproc 2>/dev/null || sysctl -n hw.ncpu)" -I{} bash -c 'b=$(basename {} .cpp); p=$DIR/$b.mem; timeout 60 wine "$DIR/r++.exe" -w $(sed -n "1,9s/.*flags: \([^*]*\).*/\1/p" {}) -O1 -run {} 2>"$p.err" | tr -d "\r" > "$p"
            cmp -s "$p" tests/cxx/$b.out || cmp -s "$p" "$DIR/$b-O0.out" && echo ok || echo "$b from memory: FAILED: $(head -1 "$p.err" | cut -c1-200)"' > "$DIR/memlog"
        grep -v ^ok "$DIR/memlog" && fail=1
        echo "windows-x64, as a Windows program, from memory: $(grep -c ^ok "$DIR/memlog") C++ tests ok"
    fi
else echo "windows-x64: skipped (needs $win-g++ and wine)"; fi
exit $fail
