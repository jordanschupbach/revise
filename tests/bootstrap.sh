# usage: bootstrap.sh RCC DIR: compiles rcc with itself until the output settles
set -e
for o in -O0 -O2; do
    "$1" $o src/rcc.c -o "$2/stage1"
    "$2/stage1" $o src/rcc.c -o "$2/stage2"
    "$2/stage2" $o src/rcc.c -o "$2/stage3"
    cmp "$2/stage2" "$2/stage3"
    echo "bootstrap $o: ok"
done
