#!/usr/bin/env bash
# Compares rcc with TCC, GCC and Clang; prints Markdown tables.
# Usage: bench/run.sh [compile|output|size]...   (default: all three)
# Compiles Lua and SQLite too if "tests/projects.sh fetch build/projects" has
# downloaded them (PROJECTS names another directory).
#
# Times are the fastest of many runs, and the compilers take turns: other
# programs on the machine only ever add time, and then disturb all of them.
set -e
cd "$(dirname "$0")/.."
B=build/bench; mkdir -p $B
# every compiler we can build ourselves is built the same way
gcc -O2 -w src/rcc.c -o $B/rcc
strip $B/rcc -o $B/rcc.stripped
$B/rcc -O2 src/rcc.c -o $B/rcc-self
want() { case " $what " in *" $1 "*) return 0;; esac; return 1; }
what=${*:-size compile output}

# race ROUNDS COMMAND...: sets best[COMMAND] to its fastest time in microseconds
declare -A best
race() {
    local n=$1 i c s e; shift
    for ((i = 0; i < n; i++)); do
        for c; do
            case ${best[$c]} in failed|WRONG) continue;; esac
            s=${EPOCHREALTIME/[.,]/}
            if $c >/dev/null 2>&1; then
                e=$((${EPOCHREALTIME/[.,]/} - s))
                if [ -z "${best[$c]}" ] || [ $e -lt "${best[$c]}" ]; then best[$c]=$e; fi
            else best[$c]=failed; fi
        done
    done
}
ms() { case ${best[$1]} in failed|WRONG) echo "${best[$1]}";; *) awk "BEGIN {printf \"%.1f\", ${best[$1]} / 1000}";; esac; }

if want size; then
    echo "## Size"; echo
    echo "| | rcc | TCC |"; echo "|---|---|---|"
    tcc=$(readlink -f "$(command -v tcc)")
    libs=$(LD_TRACE_LOADED_OBJECTS=1 tcc | awk '/libtcc/ {print $3}')
    tsize=$(for f in "$tcc" $libs; do strip "$f" -o $B/t && stat -c %s $B/t; done | awk '{s += $1} END {print s}')
    echo "| stripped binary | $(($(stat -c %s $B/rcc.stripped) / 1024)) KiB | $((tsize / 1024)) KiB |"
    echo "| source lines | $(cat src/*.[ch] src/*/*.c | wc -l) | ${TCC_LINES:-not measured} |"
    echo
fi

if want compile; then
    echo "## Compile speed (milliseconds, source to object file)"; echo
    echo "| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |"
    echo "|---|---|---|---|---|---|---|---|---|"
    P=${PROJECTS:-build/projects}
    for n in rcc lua sqlite; do
        f=tests/projects/$n.c; rounds=100
        case $n in rcc) f=src/rcc.c;; sqlite) rounds=15;; esac
        [ $n = rcc ] || [ -d "$P/$n" ] || continue
        row="| $n |" a="-w -I$P/$n -c $f -o $B/t.o"
        race $rounds "$B/rcc $a" "$B/rcc-self $a" "$B/rcc -O2 $a" "tcc $a"
        slow=("gcc -O0" "gcc -O2" "clang -O0" "clang -O2") # seconds each: once, side by side
        for i in 0 1 2 3; do (c="${slow[i]} ${a/t.o/t$i.o}"; race 1 "$c"; echo "${best[$c]}" > $B/slow$i) & done; wait
        for i in 0 1 2 3; do best["${slow[i]} $a"]=$(cat $B/slow$i); done
        for c in "$B/rcc" "$B/rcc-self" "$B/rcc -O2" tcc "gcc -O0" "gcc -O2" "clang -O0" "clang -O2"; do row="$row $(ms "$c $a") |"; done
        echo "$row"
    done
    echo
fi

if want output; then
    echo "## Output speed (milliseconds to run)"; echo
    echo "| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |"; echo "|---|---|---|---|---|---|---|"
    for f in bench/output/*.c; do
        n=$(basename "$f" .c); row="| $n |"; ref=; i=0; progs=
        for c in "$B/rcc -O0" "$B/rcc -O2" tcc "gcc -O0" "gcc -O2" "clang -O2"; do
            i=$((i + 1)); p=$B/$n.$i; progs="$progs $p"
            $c -w "$f" -lm -o $p 2>/dev/null || { best[$p]=failed; continue; }
            got=$($p); [ -n "$ref" ] || ref=$got
            [ "$got" = "$ref" ] || best[$p]=WRONG
        done
        race 10 $progs
        for p in $progs; do row="$row $(ms $p) |"; done
        echo "$row"
    done
    echo
fi
