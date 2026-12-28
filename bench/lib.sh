# Timing for the benchmark scripts, which source this file.
#
# Times are the fastest of many runs, and the compilers take turns: other
# programs on the machine only ever add time, and then disturb all of them.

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

# want NAME: was this table asked for in $what?
want() { case " $what " in *" $1 "*) return 0;; esac; return 1; }
