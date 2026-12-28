#!/usr/bin/env bash
# Builds the tests of real C++ projects and runs them.
#   CXX=build/r++ CXXFLAGS=-O2 bash tests/cxxprojects.sh OUT DIR
#   bash tests/cxxprojects.sh fetch DIR     downloads them: fmt, nlohmann/json, pugixml, doctest
# Each test leaves OUT/results/NAME; compare those of two compilers with diff -r.
if [ "$1" = fetch ]; then # cxxprojects.sh fetch DIR
    set -e; mkdir -p "$2/dl"; cd "$2"
    get() { # name sha256 repository tag
        curl -fsSL -o "dl/$1.tgz" "https://github.com/$3/archive/refs/tags/$4.tar.gz"; echo "$2  dl/$1.tgz" | sha256sum -c -
        mkdir -p "$1"; tar xzf "dl/$1.tgz" -C "$1" --strip-components=1
    }
    get fmt bc23066d87ab3168f27cef3e97d545fa63314f5c79df5ea444d41d56f962c6af fmtlib/fmt 11.2.0
    get json 4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187 nlohmann/json v3.12.0
    get pugixml b39647064d9e28297a34278bfb897092bf33b7c487906ddfc094c9e8868bddcb zeux/pugixml v1.15
    get doctest 73381c7aa4dee704bd935609668cf41880ea7f19fa0504a200e13b74999c2d70 doctest/doctest v2.4.12
    exit
fi
cxx=${CXX:-build/r++} out=$1 dir=$(cd "$2" && pwd) jobs=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu)}
case $cxx in */*) cxx=$(cd "$(dirname "$cxx")" && pwd)/$(basename "$cxx") ;; esac
mkdir -p "$out/o" "$out/results" "$out/inc"
out=$(cd "$out" && pwd)
rm -f "$out"/o/* "$out"/results/*
export cxx out dir CXXFLAGS
# the tests of json that read files from another repository find none
echo "#define TEST_DATA_DIRECTORY \"$out/none\"" > "$out/inc/test_data.hpp"

compile() { # object, source, flags
    o=$1 src=$2
    shift 2
    $cxx -std=c++17 ${CXXFLAGS:--O0} -w "$@" -c "$src" -o "$out/o/$o.o" > "$out/o/$o.log" 2>&1 || { echo "FAIL compile $src: $(grep -m1 error "$out/o/$o.log")"; echo "does not compile" > "$out/results/$o"; }
}
run() { # name, working directory, filter for the output, objects
    n=$1 wd=$2 f=$3
    shift 3
    objs=()
    for o; do objs+=("$out/o/$o.o"); [ -f "$out/o/$o.o" ] || return; done
    if ! $cxx $CXXFLAGS "${objs[@]}" -o "$out/o/$n" -lpthread > "$out/o/$n.log" 2>&1; then echo "FAIL link $n: $(head -1 "$out/o/$n.log")"; echo "does not link" > "$out/results/$n"; return; fi
    (cd "$wd" && timeout 300 "$out/o/$n" > "$out/o/$n.txt" 2>&1; echo "exit $?" >> "$out/o/$n.txt") 2> /dev/null
    grep -aE "$f|^exit" "$out/o/$n.txt" > "$out/results/$n"
}
export -f compile run

{
    for f in "$dir"/pugixml/tests/*.cpp "$dir"/pugixml/src/pugixml.cpp; do
        case $f in */fuzz_*) ;; *) echo "pugi-$(basename "$f" .cpp) $f -I$dir/pugixml/src" ;; esac
    done
    for f in "$dir"/fmt/src/{format,os}.cc "$dir"/fmt/test/*-test.cc "$dir"/fmt/test/{util,gtest-extra,test-main}.cc "$dir"/fmt/test/gtest/gmock-gtest-all.cc; do
        case $f in *module*) continue ;; *impl-test* | *header-only* | *scan-test*) h=" -DFMT_HEADER_ONLY=1" ;; *) h= ;; esac
        echo "fmt-$(basename "$f" .cc) $f -I$dir/fmt/include -I$dir/fmt/src -I$dir/fmt/test/gtest -I$dir/fmt/test -DGTEST_HAS_PTHREAD=0 -DFMT_USE_BITINT=0$h"
    done
    for f in "$dir"/json/tests/src/unit*.cpp; do
        echo "json-$(basename "$f" .cpp) $f -I$dir/json/include -I$dir/json/tests/thirdparty/doctest -I$dir/json/tests/thirdparty/fifo_map -I$dir/json/tests/src -I$out/inc"
    done
    for f in "$dir"/doctest/examples/all_features/*.cpp; do
        case $f in *assert_returns_disabled*) continue ;; esac
        echo "doct-$(basename "$f" .cpp) $f -I$dir/doctest -I$dir/doctest/doctest -I$dir/doctest/doctest/parts -DDOCTEST_CONFIG_COLORS_NONE -DDOCTEST_CONFIG_NO_POSIX_SIGNALS"
    done
} | xargs -P "$jobs" -L 1 bash -c 'compile "$@"' _

pugi= doct=
for f in "$out"/o/pugi-*.o; do f=${f##*/}; pugi="$pugi ${f%.o}"; done
for f in "$out"/o/doct-*.o; do f=${f##*/}; doct="$doct ${f%.o}"; done
{
    echo "pugixml $dir/pugixml FAIL|Test|tests $pugi"
    echo "doctest $dir/doctest . $doct"
    for f in "$dir"/fmt/test/*-test.cc; do
        n=fmt-$(basename "$f" .cc)
        case $n in *module* | *posix-mock* | *enforce* | *noexception*) continue ;; esac
        lib="fmt-format fmt-os"
        case $n in *impl-test* | *header-only* | *scan-test*) lib= ;; esac
        echo "$n $out FAILED|PASSED|tests.ran $n fmt-test-main fmt-util fmt-gtest-extra fmt-gmock-gtest-all $lib"
    done
    for f in "$dir"/json/tests/src/unit-*.cpp; do
        n=json-$(basename "$f" .cpp)
        echo "$n $out test.cases:|assertions:|ERROR $n json-unit"
    done
} | sed 's/|\([a-z]*\)\./|\1./' | xargs -P "$jobs" -L 1 bash -c 'run "$@"' _
echo "$(cat "$out"/results/* | grep -c '^exit 0') programs succeed, $(cat "$out"/results/* | grep -c '^exit [1-9]\|^does not') do not"
grep -q "^exit 0" "$out"/results/* # fails if nothing ran
