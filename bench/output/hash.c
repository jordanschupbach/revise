/* pointers, strings, calls and allocation: a chained hash table and a sort */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct Entry { struct Entry *next; unsigned hash; int count; char key[16]; } Entry;
static Entry *table[65536];
static unsigned hash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619; return h; }
static Entry *find(const char *key) {
    unsigned h = hash(key); Entry *e;
    for (e = table[h & 65535]; e; e = e->next) if (e->hash == h && !strcmp(e->key, key)) return e;
    e = calloc(1, sizeof *e); e->hash = h; strcpy(e->key, key); e->next = table[h & 65535]; return table[h & 65535] = e;
}
static int before(const Entry *a, const Entry *b) { return a->count != b->count ? a->count > b->count : strcmp(a->key, b->key) < 0; }
static void sort(Entry **v, int n) {
    int i = 0, j = n - 1; Entry *p, *t;
    if (n < 2) return;
    p = v[n / 2];
    while (i <= j) { while (before(v[i], p)) i++; while (before(p, v[j])) j--; if (i <= j) { t = v[i]; v[i++] = v[j]; v[j--] = t; } }
    sort(v, j + 1); sort(v + i, n - i);
}
int main(void) {
    unsigned x = 1; int i, n = 0; char key[16]; Entry **v = malloc(200000 * sizeof *v), *e;
    for (i = 0; i < 1500000; i++) { unsigned k; char *p = key + 8; x ^= x << 13; x ^= x >> 17; x ^= x << 5; k = x % 200000; *p = 0; do *--p = (char)('a' + k % 26); while (k /= 26); find(p)->count++; }
    for (i = 0; i < 65536; i++) for (e = table[i]; e; e = e->next) v[n++] = e;
    sort(v, n);
    printf("%d %s %d\n", n, v[0]->key, v[0]->count);
    return 0;
}
