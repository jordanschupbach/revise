# r++, the C++ compiler: "make r++" and "make test-rxx". The Makefile includes
# this file if it is there; rcc does not need it.

RXXSRC = $(wildcard rxx/*.[ch]) $(SRC)
RXXTESTS = $(wildcard tests/cxx/*.cpp tests/cxxerrors/*.cpp)

r++: $(B)/r++ $(B)/rxx.h

$(B)/r++: $(RXXSRC)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) rxx/rxx.c -o $@

# the single-file version, for embedding: a compiler for C and C++ with the same API as rcc.h
$(B)/rxx.h: $(RXXSRC) $(B)/amalgamate
	$(B)/amalgamate $@ r++ src/rcc.h rxx/rxx.c

# r++ builds itself, starting from rcc
test-rxx-bootstrap: $(B)/rcc
	sh tests/bootstrap.sh $(B)/rcc $(B) rxx/rxx.c

# the single-file version, compiled by rcc
test-rxx-api: $(B)/rcc $(B)/rxx.h
	$(B)/rcc tests/cxxapi.c -o $(B)/cxxapi && $(B)/cxxapi

# which version of C++ has which feature
test-rxx-std: $(B)/r++
	bash tests/std/run.sh $(B)/r++ c++ $(B)

# the expected output comes from g++ and clang++: see tests/cxx.sh
test-rxx: $(B)/r++ $(B)/test test-rxx-api test-rxx-bootstrap test-rxx-std
	@mkdir -p $(B)/cxx
	$(B)/test -rcc "$(LIMIT) $(B)/r++" -tmp $(B)/cxx -wrap "$(LIMIT)" $(RXXTESTS)
	$(B)/test -rcc "$(LIMIT) $(B)/r++" -tmp $(B)/cxx -wrap "$(LIMIT)" $(TESTS)
	bash tests/cxxdriver.sh $(B)/r++ $(B)
	bash tests/cxxlink.sh $(B)/r++ $(B)
	bash tests/cxxmodules.sh $(B)/r++ $(B)
	bash tests/cxxcross.sh $(B)/r++ $(B)

# fmt, nlohmann/json, pugixml and doctest: the results must be those of g++, except for
# doctest's, whose threads print in any order. "bash tests/cxxprojects.sh fetch DIR" downloads them.
CXXPROJECTS = $(B)/cxxprojects
test-rxx-projects: $(B)/r++
	CXX=g++ bash tests/cxxprojects.sh $(B)/cxxprojects-g++ $(CXXPROJECTS)
	for o in -O0 -O2; do \
	    CXX=$(B)/r++ CXXFLAGS=$$o bash tests/cxxprojects.sh $(B)/cxxprojects$$o $(CXXPROJECTS) && \
	    diff -r -x doctest $(B)/cxxprojects-g++/results $(B)/cxxprojects$$o/results || exit 1; \
	done

# -Wclobbered: gcc does not see that what it complains about never changes between setjmp and longjmp
check-rxx-warnings:
	@mkdir -p $(B)
	gcc $(STRICT) -Wno-overlength-strings -Wno-clobbered -O2 rxx/rxx.c -o $(B)/r++-gcc
	clang $(STRICT) -Wno-overlength-strings -O2 rxx/rxx.c -o $(B)/r++-clang

check-rxx-sanitize: $(B)/test
	gcc -std=c99 -g -O1 -w -fsanitize=address,undefined -fno-sanitize-recover rxx/rxx.c -o $(B)/r++-san
	ASAN_OPTIONS=detect_leaks=0 $(B)/test -rcc $(B)/r++-san -tmp $(B)/cxx -norun $(RXXTESTS)

# compared with g++ and clang++
bench-rxx:
	bash bench/cxx.sh

# random programs, compared with g++; needs csmith
fuzz-rxx: $(B)/r++
	FUZZCXX=g++ bash tests/fuzz.sh "$(B)/r++ -Wno-narrowing" $(B)/fuzzcxx $(SEEDS)

.PHONY: r++ test-rxx-std test-rxx-api test-rxx-bootstrap test-rxx test-rxx-projects check-rxx-warnings check-rxx-sanitize bench-rxx fuzz-rxx
