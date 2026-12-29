# rcc is one translation unit: "cc src/rcc.c -o rcc" is a complete build.
# This file only adds conveniences around that. On Windows, use build.bat.

CC = tcc
CFLAGS =
B = build
SRC = $(wildcard src/*.[ch] src/*/*.c)
TESTS = $(wildcard tests/run/*.c tests/errors/*.c)
LIMIT = $(shell command -v timeout >/dev/null && echo timeout 10)
STRICT = -std=c99 -pedantic -Wall -Wextra -Werror

all: $(B)/rcc $(B)/rcc.h

$(B)/rcc: $(SRC)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) src/rcc.c -o $@

# the single-file version, for embedding
$(B)/rcc.h: $(SRC) $(B)/amalgamate
	$(B)/amalgamate $@ rcc src/rcc.h src/rcc.c

$(B)/amalgamate: tools/amalgamate.c
	@mkdir -p $(B)
	$(CC) $< -o $@

$(B)/test: tools/test.c
	@mkdir -p $(B)
	$(CC) $< -o $@

test: test-run test-std test-driver test-api test-link test-bootstrap test-cross

test-run: $(B)/rcc $(B)/test
	$(B)/test -rcc "$(LIMIT) $(B)/rcc" -wrap "$(LIMIT)" $(TESTS)

# which version of C has which feature
test-std: $(B)/rcc
	bash tests/std/run.sh $(B)/rcc c $(B)

# command-line options, warnings and exit codes
test-driver: $(B)/rcc
	sh tests/driver.sh $(B)/rcc $(B)

test-api: $(B)/rcc $(B)/rcc.h
	$(B)/rcc tests/api.c -o $(B)/api && $(B)/api

# objects, archives and shared libraries, mixed with those of another compiler
test-link: $(B)/rcc
	MACOS=$(filter Darwin,$(shell uname)) sh tests/link.sh $(B)/rcc $(B)

# rcc builds itself three times; the last two results must be identical
test-bootstrap: $(B)/rcc
	sh tests/bootstrap.sh $(B)/rcc $(B)

# the other systems, as far as they can be tested from Linux
test-cross: $(B)/rcc $(B)/test
	sh tests/cross.sh $(B)/rcc $(B)

# Lua, SQLite and zlib; "sh tests/projects.sh fetch DIR" downloads them
PROJECTS = $(B)/projects
test-projects: $(B)/rcc
	sh tests/projects.sh $(B)/rcc $(B)/projects-out $(PROJECTS)

check-warnings:
	@mkdir -p $(B)
	gcc $(STRICT) -O2 src/rcc.c -o $(B)/rcc-gcc
	clang $(STRICT) -O2 src/rcc.c -o $(B)/rcc-clang

check-sanitize:
	@mkdir -p $(B)
	gcc -std=c99 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover src/rcc.c -o $(B)/rcc-san
	sh tests/sanitize.sh $(B)/rcc-san $(B)

# random programs, compared with gcc; needs csmith. Pick other seeds with SEEDS="FIRST LAST"
SEEDS = 1 200
fuzz: $(B)/rcc
	bash tests/fuzz.sh $(B)/rcc $(B)/fuzz $(SEEDS)

bench:
	bash bench/run.sh

# r++, the C++ compiler, is a project of its own on top of rcc
-include rxx/rxx.mk

clean:
	rm -rf $(B)

.PHONY: all test test-run test-driver test-api test-link test-bootstrap test-cross test-projects check-warnings check-sanitize fuzz bench clean
