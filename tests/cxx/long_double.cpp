extern "C" int printf(const char*,...);
struct M { long double v; }; 
static inline M get(M a){ M r; r.v = a.v + 1; return r; }
static inline M mk(long double v){ M r; r.v=v; return r; }
static inline long double two(M a, M b){ return a.v-b.v; }
__attribute__((noinline)) M ni(){ M r; r.v = 7; return r; }
int main(){ M m; m.v=3; printf("%g\n", (double)get(m).v); printf("%g\n", (double)mk(5).v); M n; n.v=1; printf("%g\n", (double)two(m,n)); printf("%g\n", (double)ni().v); }
