# Benchmark results

Produced by `make bench` (see `run.sh`). Every compiler that can be built from
source here, rcc included, was built with `gcc -O2`; "rcc built by itself" is
rcc compiled by rcc. Each phase adds a section, newest first, so regressions
show up as a change between sections. Same machine throughout: x86-64 Linux.

Since phase 8, times are the fastest of many interleaved runs instead of the
mean, because other programs were running on the machine; do not compare them
too closely with older sections.

# After vector instructions

Against the commit before plus the section below, both built with `gcc -O2`.

| | before | after |
|---|---|---|
| rcc, code | 482 KiB | 485 KiB |
| r++, stripped binary | 1342 KiB | 1362 KiB |
| `src/`, source lines | 15835 | 16126 |
| `rxx/`, source lines | 25513 | 25778 |

Compile speed changed by less than 1% (median of 120 runs). The programs in `bench/output`
and `bench/cxx`, which use no vectors, come out byte for byte the same.

Vector code (nanoseconds per element, -O2; faster than in the section below because
the machine was less busy):

| loop | r++ plain | r++ `<simd>` before | r++ `<simd>` | g++ plain | g++ `<simd>` |
|---|---|---|---|---|---|
| dot product of floats | 0.37 | 0.40 | 0.18 | 0.09 | 0.09 |
| count ints above a limit | 0.31 | 1.98 | 0.15 | 0.09 | 0.09 |
| xor and mask bytes | 0.37 | 0.90 | 0.05 | 0.02 | 0.01 |

# After vector types, `<simd>` and more reflection

Against the commit before, built and measured in the same way; rcc did not grow.

| | before | after |
|---|---|---|
| r++, stripped binary | 1326 KiB | 1342 KiB |
| `rxx/`, source lines | 24977 | 25513 |

Compile speed changed by -3% to +2% and the output speed of `bench/cxx` by -5% to +3%, which is noise.

Vector code is computed one element at a time (nanoseconds per element, -O2):

| loop | r++ plain | r++ `<simd>` | g++ plain | g++ `<simd>` |
|---|---|---|---|---|
| dot product of floats | 0.53 | 0.61 | 0.14 | 0.13 |
| count ints above a limit | 0.54 | 4.33 | 0.14 | 0.22 |
| xor and mask bytes | 0.70 | 1.74 | 0.04 | 0.04 |

# After C++26

Measured with g++ 16.2 and clang 22.1. The projects that `test-projects` and
`test-rxx-projects` download were not there, so their rows are missing.

## rcc: Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 494 KiB | 391 KiB |
| source lines | 15835 | not measured |

## rcc: Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc | 14.7 | 18.6 | 50.6 | 13.0 | 869.8 | 6611.2 | 243.4 | 3885.6 |

## rcc: Output speed (milliseconds to run)

| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |
|---|---|---|---|---|---|---|
| fannkuch | 14.0 | 8.7 | 14.3 | 13.6 | 9.2 | 9.2 |
| hash | 111.3 | 90.7 | 115.8 | 105.5 | 81.7 | 80.3 |
| matmul | 237.0 | 41.4 | 237.1 | 236.2 | 20.1 | 33.5 |
| nbody | 43.3 | 14.3 | 45.5 | 47.6 | 14.4 | 13.9 |
| vm | 67.4 | 35.6 | 61.1 | 86.6 | 82.7 | 35.8 |

## r++: Size

| | r++ | of which rcc |
|---|---|---|
| stripped binary | 1326 KiB | 494 KiB |
| source lines | 40813 | 15835 |

## r++: Compile speed (milliseconds, source to object file)

| input | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| hello | 16.5 | 18.9 | 132.8 | 137.1 | 151.0 | 151.5 |
| json | 42.7 | 48.8 | 496.1 | 760.2 | 348.4 | 527.7 |
| headers | 66.4 | 67.0 | 468.8 | 463.6 | 506.8 | 504.0 |

## r++: Output speed (milliseconds to run)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 57.5 | 46.7 | 43.2 | 30.8 | 50.4 | 37.9 |
| json | 210.6 | 18.1 | 143.5 | 13.1 | 146.3 | 12.8 |
| map | 106.8 | 37.1 | 94.0 | 35.8 | 91.5 | 25.2 |
| sort | 109.6 | 28.4 | 48.3 | 26.5 | 56.1 | 25.3 |
| string | 52.1 | 7.8 | 37.8 | 6.4 | 38.9 | 7.2 |
| vec3 | 27.0 | 4.0 | 21.5 | 3.4 | 28.3 | 4.2 |
| virtual | 70.9 | 10.6 | 70.7 | 10.7 | 72.4 | 10.2 |

## r++: Size of the programs (KiB, stripped)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 5.8 | 5.6 | 14.3 | 14.3 | 14.2 | 14.2 |
| json | 101.5 | 26.0 | 94.5 | 38.5 | 90.4 | 30.4 |
| map | 30.4 | 9.8 | 34.3 | 14.3 | 34.3 | 14.2 |
| sort | 44.8 | 19.8 | 46.3 | 22.2 | 54.2 | 22.2 |
| string | 46.2 | 14.0 | 46.3 | 18.3 | 46.3 | 18.3 |
| vec3 | 13.1 | 6.6 | 18.3 | 14.2 | 18.2 | 14.2 |
| virtual | 20.8 | 6.8 | 30.3 | 14.3 | 30.3 | 14.2 |

In short:

- **Size is the cost again.** r++ grew by 13% (1,174 to 1,326 KiB); `rxx/` has 3,254 more
  lines and is now at 24,977, just below its ceiling of 25,000, which was then raised to 30,000. rcc grew by 24 lines.
- Compile speed, against the version before in interleaved runs: rcc the same, r++ 0 to 4%
  slower on library headers.
- Output speed did not change by more than the noise.

# After the language versions (C89 to C23, C++98 to C++23)

Measured with g++ 16.2 and clang 22.1. The machine was busier than for the last
section: gcc itself took up to 10% longer on the same input, so compare the columns of
one table with each other.

## rcc: Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 490 KiB | 391 KiB |
| source lines | 15738 | not measured |

## rcc: Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc itself | 15.9 | 20.3 | 53.4 | 13.6 | 936.7 | 6992.4 | 278.3 | 4369.6 |
| lua | 16.6 | 22.4 | 38.7 | 17.1 | 772.5 | 4429.0 | 252.7 | 2647.7 |
| sqlite | 57.9 | 75.5 | 153.9 | 47.9 | 2406.4 | 18661.7 | 672.2 | 11040.2 |

## rcc: Output speed (milliseconds to run)

| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |
|---|---|---|---|---|---|---|
| fannkuch | 14.0 | 8.8 | 14.8 | 13.6 | 9.3 | 9.4 |
| hash | 123.2 | 105.2 | 130.7 | 116.8 | 86.1 | 92.2 |
| matmul | 241.2 | 43.0 | 241.0 | 239.6 | 20.3 | 35.3 |
| nbody | 41.7 | 16.1 | 47.5 | 47.0 | 15.0 | 15.2 |
| vm | 72.4 | 35.2 | 62.9 | 91.3 | 86.5 | 36.6 |


## r++: Size

| | r++ | of which rcc |
|---|---|---|
| stripped binary | 1174 KiB | 490 KiB |
| source lines | 37426 | 15738 |

## r++: Compile speed (milliseconds, source to object file)

| input | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| hello | 18.8 | 19.0 | 146.0 | 147.0 | 164.5 | 166.5 |
| json | 45.8 | 51.8 | 453.4 | 681.9 | 318.6 | 522.0 |
| headers | 61.5 | 62.1 | 527.9 | 523.8 | 562.0 | 573.7 |
| pugixml | 45.4 | 64.5 | 799.8 | 3183.4 | 422.3 | 1930.6 |
| format | 58.3 | 72.3 | 867.7 | 2103.0 | 527.2 | 1377.2 |
| nlohmann | 120.0 | 147.6 | 1199.5 | 2005.5 | 907.6 | 1500.9 |

## r++: Output speed (milliseconds to run)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 60.7 | 47.2 | 45.7 | 31.7 | 55.7 | 47.9 |
| json | 216.0 | 19.2 | 147.8 | 15.3 | 149.4 | 15.1 |
| map | 111.2 | 42.2 | 105.3 | 38.9 | 95.0 | 28.3 |
| sort | 112.6 | 29.8 | 49.8 | 28.1 | 62.5 | 26.6 |
| string | 58.0 | 9.2 | 39.5 | 7.5 | 41.5 | 8.3 |
| vec3 | 29.7 | 4.2 | 23.7 | 4.0 | 30.0 | 4.7 |
| virtual | 75.1 | 12.0 | 76.2 | 11.8 | 77.0 | 12.4 |

## r++: Size of the programs (KiB, stripped)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 5.8 | 5.6 | 14.3 | 14.3 | 14.2 | 14.2 |
| json | 101.5 | 26.0 | 94.5 | 38.5 | 94.4 | 30.4 |
| map | 30.4 | 9.8 | 34.3 | 14.3 | 34.3 | 14.2 |
| sort | 44.8 | 19.8 | 46.3 | 22.2 | 62.2 | 22.2 |
| string | 46.2 | 14.0 | 46.3 | 18.3 | 46.3 | 18.3 |
| vec3 | 13.1 | 6.5 | 18.3 | 14.2 | 18.2 | 14.2 |
| virtual | 20.8 | 6.8 | 30.3 | 14.3 | 30.3 | 14.2 |


In short:

- **Size is the cost.** All versions together made rcc 15% larger (426 to 490 KiB, 1,540
  more lines; now 25% larger than TCC) and r++ 21% larger (970 to 1,174 KiB, 5,258
  more lines, of which rcc's are part).
- Compile speed: rcc takes 0.97 (Lua) to 1.21 (SQLite) times as long as TCC, as before.
  On its own source it went from 1.10 to 1.17 times. r++ `-O0` takes 8 to 18 times
  less time than g++ `-O0`, also as before.
- Output speed did not change by more than the noise.

# r++ (the C++ compiler, all phases of its plan)

Produced by `make bench-rxx` (see `cxx.sh`), with g++ 16.2 and clang++ 23.1, the same libstdc++
for all three, and r++ built with `gcc -O2`. `headers` includes 34 headers of the
standard library, `nlohmann` is a small program with nlohmann/json, `pugixml` and
`format` are the main sources of pugixml and fmt.

## Size

| | r++ | of which rcc |
|---|---|---|
| stripped binary | 970 KiB | 426 KiB |
| source lines | 32168 | 14198 |

## Compile speed (milliseconds, source to object file)

| input | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| hello | 15.7 | 16.4 | 133.0 | 135.4 | 145.6 | 150.2 |
| json | 41.9 | 47.0 | 419.7 | 630.1 | 293.6 | 433.0 |
| headers | 58.5 | 57.2 | 485.8 | 481.9 | 518.1 | 517.8 |
| pugixml | 40.4 | 58.2 | 747.0 | 3071.2 | 370.2 | 1626.1 |
| format | 51.6 | 67.1 | 830.7 | 2050.1 | 463.8 | 1287.8 |
| nlohmann | 114.4 | 135.8 | 1150.1 | 1966.2 | 853.2 | 1391.7 |

## Output speed (milliseconds to run)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 57.4 | 44.3 | 43.5 | 30.9 | 50.2 | 37.3 |
| json | 209.0 | 18.6 | 141.6 | 13.8 | 147.6 | 14.9 |
| map | 106.8 | 37.9 | 98.2 | 36.8 | 93.3 | 27.3 |
| sort | 111.4 | 28.4 | 47.4 | 28.4 | 55.0 | 25.8 |
| string | 54.4 | 8.7 | 40.0 | 7.1 | 38.4 | 7.9 |
| vec3 | 27.3 | 4.1 | 22.1 | 3.6 | 28.9 | 4.5 |
| virtual | 74.0 | 11.4 | 72.9 | 12.1 | 77.3 | 10.7 |

## Size of the programs (KiB, stripped)

| program | r++ -O0 | r++ -O2 | g++ -O0 | g++ -O2 | clang++ -O0 | clang++ -O2 |
|---|---|---|---|---|---|---|
| except | 5.8 | 5.6 | 14.3 | 14.3 | 14.2 | 14.2 |
| json | 101.5 | 26.0 | 94.5 | 38.5 | 90.4 | 30.4 |
| map | 30.4 | 9.8 | 34.3 | 14.3 | 34.3 | 14.2 |
| sort | 44.8 | 19.8 | 46.3 | 22.2 | 54.2 | 22.2 |
| string | 46.2 | 14.0 | 46.3 | 18.3 | 46.3 | 18.3 |
| vec3 | 13.1 | 6.5 | 18.3 | 14.2 | 18.2 | 14.2 |
| virtual | 20.8 | 6.8 | 30.3 | 14.3 | 30.3 | 14.2 |

In short:

- Compiling at `-O0`, r++ takes 8 to 18 times less time than g++ and 7 to 9 times
  less than clang++; at `-O2`, 8 to 53 times less than g++ and 9 to 28 times
  less than clang++. The target was 5 times less than g++ at `-O0`.
- What it compiles at `-O2` runs as fast as with g++ on `map`, `sort` and
  `virtual`, and takes 14 to 43% longer on `vec3`, `string`, `json` and `except`.
- At `-O0` its programs are slower than those of g++: up to 2.4 times on `sort`.
- Programs are smaller partly because r++'s linker pads less between sections.

# rcc after r++

## Size

| | rcc | TCC |
|---|---|---|
| stripped binary | 426 KiB | 391 KiB |
| source lines | 14198 | not measured |

## Compile speed (milliseconds, source to object file)

| input | rcc | rcc built by itself | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O0 | clang -O2 |
|---|---|---|---|---|---|---|---|---|
| rcc itself | 13.8 | 17.5 | 47.7 | 12.5 | 794.4 | 6419.8 | 216.1 | 3937.1 |
| lua | 17.1 | 21.5 | 37.8 | 17.4 | 739.0 | 4384.8 | 224.4 | 2636.2 |
| sqlite | 57.3 | 73.8 | 149.5 | 46.3 | 2430.1 | 18019.8 | 662.2 | 10382.2 |

## Output speed (milliseconds to run)

| program | rcc -O0 | rcc -O2 | tcc | gcc -O0 | gcc -O2 | clang -O2 |
|---|---|---|---|---|---|---|
| fannkuch | 13.9 | 8.7 | 14.2 | 13.3 | 9.2 | 9.3 |
| hash | 119.0 | 101.0 | 126.6 | 107.6 | 89.5 | 89.2 |
| matmul | 239.5 | 44.5 | 240.4 | 239.0 | 20.6 | 34.7 |
| nbody | 42.7 | 14.6 | 48.2 | 50.0 | 15.1 | 14.6 |
| vm | 68.9 | 33.2 | 62.1 | 87.7 | 84.7 | 36.5 |

What r++ needed from the shared code, together with the bugs of rcc found on the
way, made rcc 4% larger (16 KiB). Compile times rose too: by 4 to 5% at `-O0` on
its own source, which itself is 4% longer, and on SQLite; `-O2` takes 4 to 12%
longer. `vm` runs in 33 ms instead of 55. The other programs changed by less
than 8% either way.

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
