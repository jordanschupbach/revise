#!/usr/bin/env bash
# Compares r++ with g++ and clang++; prints Markdown tables.
# Usage: bench/cxx.sh [size|compile|output|binary]...   (default: all)
# Compiles fmt, nlohmann/json and pugixml too if "tests/cxxprojects.sh fetch
# build/cxxprojects" has downloaded them (PROJECTS names another directory).
# RXX, GXX and CLANGXX name other compilers.
set -e
cd "$(dirname "$0")/.."
. bench/lib.sh
B=build/benchcxx; mkdir -p $B
gcc -O2 -w -DNDEBUG rxx/rxx.c -o $B/r++ 2>/dev/null
[ -n "$RXX" ] || RXX=$B/r++
what=${*:-size compile output binary}
G=${GXX:-g++} C=${CLANGXX:-clang++}
all=("$RXX -O0" "$RXX -O2" "$G -O0" "$G -O2" "$C -O0" "$C -O2")
head="r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |"

if want size; then
    strip $B/r++ -o $B/r++.stripped; gcc -O2 -w src/rcc.c -o $B/rcc; strip $B/rcc
    echo "## Size"; echo
    echo "| | r++ | of which rcc |"; echo "|---|---|---|"
    echo "| stripped binary | $(($(stat -c %s $B/r++.stripped) / 1024)) KiB | $(($(stat -c %s $B/rcc) / 1024)) KiB |"
    echo "| source lines | $(cat rxx/*.[ch] src/*.[ch] src/*/*.c | wc -l) | $(cat src/*.[ch] src/*/*.c | wc -l) |"
    echo
fi

if want compile; then
    echo "## Compile speed (milliseconds, source to object file)"; echo
    echo "| input | $head"; echo "|---|---|---|---|---|---|---|"
    P=${PROJECTS:-build/cxxprojects}
    printf '#include <iostream>\nint main() { std::cout << "hello\\n"; }\n' > $B/hello.cpp
    for h in algorithm any array atomic bitset chrono condition_variable deque filesystem fstream functional future iomanip iostream iterator \
        limits list map memory mutex numeric optional queue random regex set sstream string string_view thread tuple unordered_map variant vector; do echo "#include <$h>"; done > $B/headers.cpp
    printf '#include <iostream>\n#include <nlohmann/json.hpp>\nint main() { auto j = nlohmann::json::parse("[1, {\\"a\\": 2.5}]"); std::cout << j.dump(2) << j[1].value("a", 0.0); }\n' > $B/nlohmann.cpp
    for f in $B/hello.cpp bench/cxx/json.cpp $B/headers.cpp "$P/pugixml/src/pugixml.cpp" "$P/fmt/src/format.cc" $B/nlohmann.cpp; do
        n=$(basename "${f%.*}"); [ -f "$f" ] || continue; [ $n != nlohmann ] || [ -d "$P/json" ] || continue
        a="-std=c++17 -w -I$P/fmt/include -I$P/json/include -c $f -o $B/t.o"; row="| $n |"
        race 20 "${all[0]} $a" "${all[1]} $a"
        for i in 2 3 4 5; do (c="${all[i]} ${a/t.o/t$i.o}"; race 3 "$c"; echo "${best[$c]}" > $B/slow$i) & done; wait # side by side
        for i in 2 3 4 5; do best["${all[i]} $a"]=$(cat $B/slow$i); done
        for c in "${all[@]}"; do row="$row $(ms "$c $a") |"; done
        echo "$row"
    done
    echo
fi

if want output || want binary; then
    sizes=
    for f in bench/cxx/*.cpp; do
        n=$(basename "$f" .cpp); ref=; i=0; progs=; s="| $n |"
        for c in "${all[@]}"; do
            i=$((i + 1)); p=$B/$n.$i; progs="$progs $p"
            $c -std=c++17 -w "$f" -o $p 2>/dev/null || { best[$p]=failed; s="$s failed |"; continue; }
            got=$($p); [ -n "$ref" ] || ref=$got
            [ "$got" = "$ref" ] || best[$p]=WRONG
            strip $p -o $B/t; s="$s $(awk "BEGIN {printf \"%.1f\", $(stat -c %s $B/t) / 1024}") |"
        done
        sizes="$sizes$s
"
        want output || continue
        race 10 $progs
        row="| $n |"; for p in $progs; do row="$row $(ms $p) |"; done; rows="$rows$row
"
    done
    if want output; then echo "## Output speed (milliseconds to run)"; echo; echo "| program | $head"; echo "|---|---|---|---|---|---|---|"; echo "$rows"; fi
    if want binary; then echo "## Size of the programs (KiB, stripped)"; echo; echo "| program | $head"; echo "|---|---|---|---|---|---|---|"; echo "$sizes"; fi
fi
