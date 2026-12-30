#!/usr/bin/env bash
# usage: run.sh "COMPILER [options]" c|c++ DIR [REFERENCE...]
# Compiles every line of tests/std/c.txt or c++.txt in every version, and checks
# that it is accepted in exactly the versions the table names. Each REFERENCE,
# such as gcc, is held against the table in the same way, in the strict modes.
# Runs in DIR, because a module writes a file into the current directory.
# A name that begins with "!" is a feature that COMPILER does not have yet.
ulimit -c 0; cc=$1 lang=$2 dir=$3/std-$2; shift 3
mkdir -p "$dir"; list=$PWD/tests/std/$lang.txt; dir=$(cd "$dir" && pwd)
case ${cc%% *} in /*) ;; */*) cc=$PWD/$cc ;; esac
cd "$dir" || exit 1
if [ $lang = c ]; then vs="89 95 99 11 17 23" ext=c; else vs="98 11 14 17 20 23 26" ext=cpp; fi
year() { case $1 in 8? | 9?) echo "19$1" ;; -) echo 9999 ;; *) echo "20$1" ;; esac; }
one() { # compiler, file, flag, wanted: 1 or 0, name
    if $1 "$3" -c "$2" -o "$2.${3#-std=}.o" > "$2.${3#-std=}.log" 2>&1; then r=1; else r=0; fi
    grep -qE 'Segmentation fault|core dumped|runtime error|Sanitizer' "$2.${3#-std=}.log" && r=crash
    case $REF$5 in '!'*) case $r$4 in 01) echo missing; return ;; 11) echo "$5 with $3: works now, so remove the '!'"; return ;; esac ;; esac
    [ $r = "$4" ] && echo ok || echo "$5 with $3: $([ "$4" = 1 ] && echo 'is refused:' "$(grep -m1 error "$2.${3#-std=}.log" | sed 's/.*error: //' | cut -c1-90)" || echo 'is accepted')"
}
export -f one
table() { # mode: all, or strict for the references
    n=0
    while IFS='|' read -r name first last gnu code; do
        case $name in '#'* | '') continue ;; esac
        name=$(echo $name); first=$(year $first) last=$(year $last) gnu=$(echo $gnu); n=$((n + 1))
        printf '%b\n' "${code# }" > "$dir/$n.$ext"
        for v in $vs; do
            y=$(year $v); [ $v != 95 ] || vv=iso9899:199409; [ $v = 95 ] || vv=$lang$v
            [ $y -ge $first ] && [ $y -le $last ] && w=1 || w=0
            printf '%s\0' "$dir/$n.$ext" "-std=$vv" $w "$name"
            [ "$1" = all ] && [ $v != 95 ] || continue
            case $gnu in y) w=1 ;; n) ;; -) w=0 ;; *) [ $y -ge $(year $gnu) ] && w=1 ;; esac
            printf '%s\0' "$dir/$n.$ext" "-std=gnu${lang#c}$v" $w "$name"
        done
    done < "$list"
}
export REF
check() { # compiler, mode
    table "$2" | xargs -0 -P "$(nproc 2>/dev/null || sysctl -n hw.ncpu)" -n 4 bash -c 'one "$0" "$@"' "$1" > "$dir/log"
    m=$(grep -c '^missing$' "$dir/log"); sed -i.bak '/^missing$/d' "$dir/log"
    grep -v '^ok$' "$dir/log" | sort
    echo "std $lang, ${1%% *}: $(grep -c '^ok$' "$dir/log") of $(wc -l < "$dir/log" | tr -d ' ') as in the table, $m missing"
    grep -q '^ok$' "$dir/log" && ! grep -qv '^ok$' "$dir/log"
}
for ref; do REF=1 check "$ref -pedantic-errors -Wno-unused -Wno-cpp" strict; done
check "$cc" all
