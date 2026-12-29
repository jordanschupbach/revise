# usage: cxx.sh [FILE.cpp...]: writes the expected output (.out) of the C++ tests
# with g++, and reports where clang++ disagrees. CXX2 names another clang++.
set -e
cd "$(dirname "$0")/.."
D=build/cxxref; mkdir -p $D
[ $# -gt 0 ] || set -- tests/cxx/*.cpp
for f; do
    b=$(basename "$f" .cpp); std=$(sed -n "1,9s/.*flags: \([^*]*\).*/\1/p" "$f")
    ${CXX:-g++} -std=c++17 $std -w -O0 -pthread "$f" -o "$D/$b.1" && "$D/$b.1" > "tests/cxx/$b.out" || echo "$b: g++ failed"
    ${CXX2:-clang++} -std=c++17 $std -w -O0 -pthread "$f" -o "$D/$b.2" && "$D/$b.2" | cmp - "tests/cxx/$b.out" || echo "$b: clang++ differs"
done
