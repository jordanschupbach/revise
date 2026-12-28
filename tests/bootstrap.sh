# usage: bootstrap.sh RCC DIR [SOURCE]: compiles rcc, or SOURCE, with itself until the output settles
set -e
s=${3:-src/rcc.c} n=$2/$(basename "${3:-stage}" .c)
for o in -O0 -O2; do
    "$1" $o "$s" -o "${n}1"
    "${n}1" $o "$s" -o "${n}2"
    "${n}2" $o "$s" -o "${n}3"
    cmp "${n}2" "${n}3"
    echo "bootstrap $s $o: ok"
done
