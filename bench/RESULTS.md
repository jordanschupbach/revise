# Benchmark results

Produced by `make bench` (see `run.sh`). Every compiler that can be built from
source here, rcc included, was built with `gcc -O2`; "rcc built by itself" is
rcc compiled by rcc. Each phase adds a section, newest first, so regressions
show up as a change between sections. Same machine throughout: x86-64 Linux.

Since phase 8, times are the fastest of many interleaved runs instead of the
mean, because other programs were running on the machine; do not compare them
too closely with older sections.

# After phase 9 (real projects)

## Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 410 KiB | 391 KiB |
| source lines | 13587 | not measured |

## Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc | 13.1 | 17.2 | 42.5 | 11.9 | 761.0 | 6184.6 | 207.2 | 3702.6 |
| lua | 17.2 | 22.0 | 36.2 | 17.4 | 756.4 | 4539.4 | 229.1 | 2767.2 |
| sqlite | 55.1 | 71.5 | 140.8 | 45.5 | 2453.4 | 18041.2 | 670.2 | 10354.5 |

Lua 5.4.9 and SQLite 3.54.1 are each compiled as one file. gcc and clang ran
once, side by side. Output speed was not measured again: only the front end
changed since phase 8.

# After phase 8 (optimizer and register allocator)

## Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 410 KiB | 391 KiB |
| source lines | 13582 | not measured |

## Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc itself | 13.1 | 17.2 | 42.5 | 12.0 | 759.2 | 6068.5 | 208.0 | 3596.4 |

## Output speed (milliseconds to run)

| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |
|---|---|---|---|---|---|---|
| fannkuch | 13.3 | 8.6 | 14.5 | 13.6 | 9.4 | 9.6 |
| hash | 123.9 | 102.6 | 127.4 | 116.6 | 91.1 | 88.6 |
| matmul | 239.7 | 41.5 | 240.8 | 241.8 | 20.5 | 35.4 |
| nbody | 43.6 | 14.6 | 49.8 | 49.6 | 15.3 | 14.8 |
| vm | 63.6 | 55.2 | 65.3 | 87.4 | 85.5 | 37.7 |

What the optimizer cost, compared with phase 7: 1,650 more lines, 44 KiB more
binary (rcc is now 5% larger than TCC; it was 6% smaller), and `-O0` compile
time went from 1.05 to 1.09 times TCC's. `-O2` compiles take 3.2 times as long
as `-O0`. In return, `-O2` output is 1.2 to 5.8 times as fast as `-O0` output.

Removing one pass at a time (measured with a larger inlining limit): loop
hoisting is worth 26% on matmul, division by constants 17% on hash, inlining
9% on hash. The others changed these programs by no more than the noise, but
`vm` takes 34% *less* time without address folding: that program depends on how its
indirect jumps are predicted (gcc -O1 runs it in 36 ms, gcc -O2 in 86).

# After phase 7 (all platforms, no optimizer yet: `-O2` still equals `-O0`)

## Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 366 KiB | 391 KiB |
| source lines | 11934 | not measured |

## Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc itself | 12.0 | 22.6 | 12.3 | 11.4 | 649.4 | 5394.5 | 186.2 | 3073.9 |

## Output speed (milliseconds to run)

| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |
|---|---|---|---|---|---|---|
| fannkuch | 14.8 | 14.8 | 15.9 | 14.5 | 10.7 | 11.0 |
| hash | 150.9 | 146.9 | 147.3 | 125.0 | 94.2 | 97.1 |
| matmul | 255.0 | 248.6 | 253.4 | 252.2 | 22.1 | 39.9 |
| nbody | 50.8 | 48.5 | 50.4 | 55.8 | 16.8 | 16.0 |
| vm | 71.2 | 68.4 | 69.0 | 98.5 | 91.9 | 40.5 |

# After phase 6 (Linux x86-64 only, no optimizer)

rcc: 286 KiB stripped, 9,829 lines. Compiling itself took 10.0 ms (18.9 ms when
built by itself) against 9.4 ms for TCC, 519 ms for gcc -O0 and 153 ms for
clang -O0.
