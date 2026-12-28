# usage: fuzz.sh "RCC FLAGS" DIR FIRST LAST: random programs from csmith, seeds
# FIRST to LAST, must print the same checksum as when gcc compiles them.
# RUNNER runs the programs; the inputs of failures stay in DIR. FUZZCXX=g++ makes C++
# programs instead, for r++.
rcc=$1 dir=$2; mkdir -p "$dir"
inc=$(dirname "$(find "$(dirname "$(dirname "$(readlink -f "$(command -v csmith)")")")" -name csmith.h | head -1)")
x=c; [ -z "$FUZZCXX" ] || x=cpp
export rcc dir inc RUNNER FUZZCXX x
one() {
    f=$dir/$1
    csmith --seed "$1" --max-funcs 6 --no-packed-struct ${FUZZCXX:+--lang-cpp --cpp11} > "$f.$x" || return
    ${FUZZCXX:-gcc} ${FUZZCXX:+-Wno-narrowing} -O0 -w -I"$inc" "$f.$x" -o "$f.gcc" 2>/dev/null || return
    want=$(timeout 2 "$f.gcc" 2>&1) || { rm -f "$f.$x" "$f.gcc"; return; } # does not end soon enough
    for o in -O0 -O1 -O2; do
        if ! timeout 20 $rcc $o -w -I"$inc" "$f.$x" -lm -o "$f$o" > "$f.log" 2>&1; then echo "$f.$x $o: $(grep -m1 error "$f.log" || echo crash)"; bad=1; continue; fi
        got=$(timeout 30 $RUNNER "$f$o" 2>&1 | tr -d '\r')
        [ "$got" = "$want" ] || { echo "$f.$x $o: got '$got', want '$want'"; bad=1; }
    done
    rm -f "$f.gcc" "$f.log" "$f-O0" "$f-O1" "$f-O2"; [ -n "$bad" ] || { rm -f "$f.$x"; echo ok; }
}
export -f one
seq "$3" "$4" | xargs -P "${JOBS:-8}" -I{} bash -c 'one {}' > "$dir/log" 2>/dev/null
grep -v '^ok' "$dir/log"; echo "$(grep -c '^ok' "$dir/log") programs ok"; grep -q ^ok "$dir/log" && ! grep -qv ^ok "$dir/log"
