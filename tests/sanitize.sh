# usage: sanitize.sh RCC-SAN DIR: an rcc built with sanitizers compiles itself
# for every target, and all tests, without memory errors, undefined behaviour
# or leaks.
san=$1 dir=$2/sanitize; rm -rf "$dir"; mkdir -p "$dir"
export ASAN_OPTIONS=detect_leaks=1 san dir
one() {
    log=$dir/$(echo "$*" | tr -c 'a-zA-Z0-9\n' _)
    "$san" "$1" "$2" -w $(sed -n "1,9s/.*flags: \([^*]*\).*/\1/p" "$3") -c "$3" -o "$log.o" > "$log.log" 2>&1
    if grep -qE 'Sanitizer|runtime error' "$log.log"; then echo "$*: $(grep -m1 -E 'SUMMARY|runtime error' "$log.log")"; fi
    rm -f "$log.o"
}
for o in -O0 -O1 -O2; do
    for t in x86_64-linux aarch64-linux aarch64-macos x86_64-windows; do one --target=$t $o src/rcc.c & done
    wait
    for f in tests/run/*.c tests/errors/*.c; do one --target=x86_64-linux $o "$f" & done
    wait
done > "$dir/failed"
cat "$dir/failed"
[ ! -s "$dir/failed" ] && echo "sanitizers: ok"
