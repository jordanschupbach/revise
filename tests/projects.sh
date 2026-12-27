# Real programs as tests: Lua (with its own test suite), SQLite and zlib.
# usage: projects.sh fetch PROJECTS       downloads them; needs curl, tar, unzip
#        projects.sh RCC DIR PROJECTS     builds and tests them, for every
#                                         system whose tools are here
set -u
# macOS has neither of these
command -v timeout > /dev/null || timeout() { shift; "$@"; }
command -v sha256sum > /dev/null || sha256sum() { shasum -a 256 "$@"; }
if [ "$1" = fetch ]; then
    set -e; mkdir -p "$2/dl"; cd "$2"
    get() { # name archive sha256 url
        curl -fsSL -o "dl/$2" "$4"; echo "$3  dl/$2" | sha256sum -c -; mkdir -p "$1"
        case $2 in *.zip) unzip -qjo "dl/$2" -d "$1";; *) tar xzf "dl/$2" -C "$1" --strip-components=1;; esac
    }
    get lua lua.tgz 2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6 https://www.lua.org/ftp/lua-5.4.9.tar.gz
    get luatests luatests.tgz 7d971845f545ffc09fbb3128a86b2c6524161c70d0fdf0154a16e8c00c343fca https://www.lua.org/tests/lua-5.4.9-tests.tar.gz
    get sqlite sqlite.zip 0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9 https://sqlite.org/2026/sqlite-amalgamation-3540100.zip
    get zlib zlib.tgz 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584 https://zlib.net/zlib-1.4.tar.gz
    exit
fi
mkdir -p "$2"
rcc=$1 dir=$(cd "$2" && pwd) p=$3 here=$(cd "$(dirname "$0")/projects" && pwd)
case $rcc in /*) ;; *) rcc=$PWD/$rcc;; esac
p=$(cd "$p" && pwd)
say() { if [ "$2" = 0 ]; then echo "$1: ok"; else echo "$1: FAILED (see $3)"; fi; }
try() { # name "flags" "runner" "flags for zlib"
    n=$1 f="$rcc $2 -w" run=$3 d=$dir/$1; rm -rf "$d"; mkdir -p "$d"
    (
        mkdir "$d/lua" && cp -r "$p"/luatests/. "$d/lua" && cd "$d/lua" &&
        $f -I"$p/lua" "$here/lua.c" -lm -o lua.exe > log 2>&1 && timeout 300 $run ./lua.exe -e"_U=true" all.lua >> log 2>&1 && grep -q "final OK" log
        say "$n lua" $? "$d/lua/log"
    ) &
    case $1 in macos*) echo "$n sqlite: skipped (needs headers from Apple)";; *) (
        mkdir "$d/sqlite" && cd "$d/sqlite" &&
        $f -I"$p/sqlite" "$here/sqlite.c" "$here/sqlite_shell.c" -lm -o sqlite.exe > log 2>&1 &&
        timeout 300 $run ./sqlite.exe -batch test.db < "$here/sqlite.sql" 2>> log | tr -d '\r' > out && diff out "$here/sqlite.out" >> log
        say "$n sqlite" $? "$d/sqlite/log"
    ) &;; esac
    (
        mkdir "$d/zlib" && cd "$d/zlib" &&
        $f $4 -I"$p/zlib" "$p/zlib/test/example.c" "$p"/zlib/*.c -o zlib.exe > log 2>&1 && timeout 60 $run ./zlib.exe >> log 2>&1
        say "$n zlib" $? "$d/zlib/log"
    ) &
}
{
    for o in -O0 -O2; do
        try "native$o" $o "" -DHAVE_UNISTD_H
        [ -n "${RCC_ARM64_LINUX_LIBRARY_PATH:-}" ] && command -v qemu-aarch64 > /dev/null && try "linux-arm64$o" "--target=aarch64-linux $o" qemu-aarch64 -DHAVE_UNISTD_H
        # with what tests/cross.sh made; its headers are glibc's, which would rename fopen to fopen64
        mac=$PWD/$(dirname "$2")/macos-arm64
        [ -x "$mac/macho_run" ] && RCC_ARM64_MACOS_INCLUDE_PATH=$RCC_ARM64_LINUX_INCLUDE_PATH RCC_ARM64_MACOS_LIBRARY_PATH=$mac \
            try "macos-arm64$o" "--target=aarch64-macos -D_FILE_OFFSET_BITS=32 $o" "qemu-aarch64 $mac/macho_run" -DHAVE_UNISTD_H
        [ -n "${RCC_X64_WINDOWS_LIBRARY_PATH:-}" ] && command -v wine > /dev/null && {
            WINEPREFIX=$dir/wine WINEDEBUG=-all DISPLAY=; export WINEPREFIX WINEDEBUG DISPLAY; mkdir -p "$WINEPREFIX"
            try "windows-x64$o" "--target=x86_64-windows $o" wine ""
        }
    done
    wait
} 2>&1 | tee "$dir/log"
! grep -q FAILED "$dir/log"
