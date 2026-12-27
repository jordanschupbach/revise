# usage: fuzz.sh "RCC FLAGS" DIR FIRST LAST: random programs from csmith, seeds
# FIRST to LAST, must print the same checksum as when gcc compiles them.
# RUNNER runs the programs; the inputs of failures stay in DIR.
rcc=$1 dir=$2; mkdir -p "$dir"
inc=$(dirname "$(find "$(dirname "$(dirname "$(readlink -f "$(command -v csmith)")")")" -name csmith.h | head -1)")
export rcc dir inc RUNNER
one() {
    f=$dir/$1
    csmith --seed "$1" --max-funcs 6 --no-packed-struct > "$f.c" || return
    gcc -O0 -w -I"$inc" "$f.c" -o "$f.gcc" 2>/dev/null || return
    want=$(timeout 2 "$f.gcc" 2>&1) || { rm -f "$f.c" "$f.gcc"; return; } # does not end soon enough
    for o in -O0 -O1 -O2; do
        if ! timeout 20 $rcc $o -w -I"$inc" "$f.c" -lm -o "$f$o" > "$f.log" 2>&1; then echo "$f.c $o: $(grep -m1 error "$f.log" || echo crash)"; bad=1; continue; fi
        got=$(timeout 30 $RUNNER "$f$o" 2>&1 | tr -d '\r')
        [ "$got" = "$want" ] || { echo "$f.c $o: got '$got', want '$want'"; bad=1; }
    done
    rm -f "$f.gcc" "$f.log" "$f-O0" "$f-O1" "$f-O2"; [ -n "$bad" ] || { rm -f "$f.c"; echo ok; }
}
export -f one
seq "$3" "$4" | xargs -P "${JOBS:-8}" -I{} bash -c 'one {}' > "$dir/log" 2>/dev/null
grep -v '^ok' "$dir/log"; echo "$(grep -c '^ok' "$dir/log") programs ok"; ! grep -qv '^ok' "$dir/log"
