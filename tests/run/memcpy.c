/* memcpy of a constant size becomes loads and stores: every size, at every alignment, and between types. */
#include <string.h>
#include <stdint.h>
#include "../check.h"
#define EACH(F) F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F(8) F(9) F(12) F(13) F(15) F(16) F(17) F(24) F(31) F(32) F(33) F(48) F(63) F(64) F(65) F(100) F(128) F(129)
static unsigned char src[160], dst[160];
static int right(int n, int at) { int i; for (i = 0; i < 160; i++) if (dst[i] != (i >= at && i < at + n ? src[i - at + 3] : 0xee)) return 0; return 1; }
#define COPY(n) for (at = 0; at < 9; at++) { memset(dst, 0xee, sizeof dst); CHECK(memcpy(dst + at, src + 3, n) == dst + at && right(n, at)); }
static uint64_t load(const void *p) { uint64_t v; memcpy(&v, p, sizeof v); return v; }
static uint32_t bits(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
static double real(uint64_t v) { double d; memcpy(&d, &v, 8); return d; }
static int calls;
static void *next(void *p) { calls++; return p; }
struct S { short a; char b[5]; float c; };
int main(void) {
    int at, i;
    for (i = 0; i < 160; i++) src[i] = (unsigned char)(i * 7 + 1);
    EACH(COPY)
    for (at = 0; at < 8; at++) { uint64_t want = 0; for (i = 7; i >= 0; i--) want = want << 8 | src[at + i]; CHECK(load(src + at) == want); }
    CHECK(bits((float)RTD(1.0)) == 0x3f800000 && real(0x4000000000000000 + (uint64_t)RT(0)) == 2.0);
    { struct S s = {1, "abcd", 2.5f}, t; memcpy(&t, &s, sizeof t); s.a = 9; CHECK(t.a == 1 && !strcmp(t.b, "abcd") && t.c == 2.5f); }
    { union { uint32_t w[2]; uint64_t d; } u; uint32_t w[2] = {5, 6}; memcpy(&u, w, 8); w[0] = 7; memcpy(w + 1, &u.w[0], 4); CHECK(w[0] == 7 && w[1] == 5); }
    { char b[16] = ""; (void)memcpy(next(b), next("xyz"), 4); CHECK(calls == 2 && !strcmp(b, "xyz")); }
    { void *(*volatile f)(void *, const void *, size_t) = memcpy; char b[4]; f(b, "hey", 4); CHECK(!strcmp(b, "hey")); }
    DONE();
}
