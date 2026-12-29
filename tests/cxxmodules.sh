# usage: cxxmodules.sh R++ DIR: modules, from the files in tests/cxxmodules in the
# order of their names, and which names they hide. RUNNER runs the programs.
rxx=$1 d=$2/cxxmodules; run=${RUNNER:-}; src=$PWD/tests/cxxmodules; fail=0; n=0
case $rxx in /*) ;; */*) rxx=$PWD/$rxx;; esac
mkdir -p "$d"; cd "$d" || exit 1
for o in -O0 -O2; do
    objs=
    for f in "$src"/[1-9]*; do b=$(basename "$f"); $rxx -std=c++20 $o -c "$f" -o "$b.o" || { echo "cxxmodules: FAILED: $b $o"; exit 1; }; objs="$objs $b.o"; done
    if $rxx $objs -o a.exe && $run ./a.exe | tr -d '\r' > out && cmp -s out "$src/expected.txt"; then n=$((n + 1)); else echo "cxxmodules: FAILED: $o"; diff out "$src/expected.txt" | head -5; fail=1; fi
done
is() { # 0 (valid) or 1, and the code
    echo "$2" > is.cpp; $rxx -std=c++20 -c is.cpp -o is.o > is.log 2>&1; r=$?
    if [ $r = "$1" ]; then n=$((n + 1)); else echo "cxxmodules: FAILED: '$2' should be $([ "$1" = 0 ] && echo valid || echo wrong): $(head -1 is.log)"; fail=1; fi
}
is 0 'import base; int x = base_value;'
is 1 'import base; int x = basepriv;'
is 0 'import base; int basepriv(); int x = basepriv();'
is 1 'import math; int x = hidden(1);'
is 1 'import math; Secret s;'
is 0 'import math; struct Secret { char c; }; static_assert(sizeof(Secret) == 1);'
is 0 'import shape.core; Part p; Circle c; ops::V v;'
is 1 'import shape.core; int x = partpriv();'
is 1 'import shape.core; int x = base_value;'
is 0 'import shape.core; import base; int x = base_value;'
is 1 'import missing;'
is 1 'export int x;'
is 1 'export module q; export { export int x; }'
is 0 'int import = 3, module = 4; int f() { return import + module; }'
echo "cxxmodules: $n ok"
exit $fail
