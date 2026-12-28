# usage: cxxlink.sh R++ DIR: links objects of r++ with those of another C++
# compiler, in both directions, with either linker. Other targets: R++ includes
# --target, OTHER_CXX is a compiler for the target and RUNNER runs its programs.
rxx=$1 d=$2/cxxlink; run=${RUNNER:-}
mkdir -p "$d"; fail=0; n=0
for other in ${OTHER_CXX:-g++ clang++}; do
    command -v "$other" >/dev/null || { echo "cxxlink: $other is not here, skipped"; continue; }
    for o in -O0 -O2; do
        for f in main lib; do
            $rxx $o -c tests/cxxlink/$f.cpp -o "$d/r$f.o" &
            "$other" -std=c++17 -w $o -c tests/cxxlink/$f.cpp -o "$d/o$f.o" &
        done
        wait
        for m in r:r r:o o:r o:o; do for l in "$rxx" "$other"; do
            if $l "$d/${m%:*}main.o" "$d/${m#*:}lib.o" -o "$d/a.exe" > "$d/log" 2>&1 && $run "$d/a.exe" 2>&1 | tr -d '\r' > "$d/out" && cmp -s "$d/out" tests/cxxlink/expected.txt; then n=$((n + 1))
            else echo "cxxlink: FAILED: $m with $other $o, linked by $l"; head -3 "$d/log"; diff "$d/out" tests/cxxlink/expected.txt | head -5; fail=1; fi
        done; done
    done
done
echo "cxxlink: $n combinations ok"
exit $fail
