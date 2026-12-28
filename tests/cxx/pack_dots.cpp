// a pack followed by an ellipsis, as gcc 12 has in <new>
#include <stdio.h>
#include <stdarg.h>
template <class R, class... A> void la(R (*)(A...)) { puts("plain"); }
template <class R, class... A> void la(R (*)(A......)) { puts("dots"); }
template <class T> struct F { enum { v = 0 }; }; template <class R, class... A> struct F<R(A...)> { enum { v = 1 }; }; template <class R, class... A> struct F<R(A......)> { enum { v = 2 }; }; template <class R, class... A> struct F<R(A..., ...) const> { enum { v = 3 }; };
template <class... A> int two(A...) { return 1; } int two(...) { return 2; }
int p(const char *, ...) { return 0; } int q(int, int) { return 0; } int dd(int...) { return 5; }
int main() { la(p); la(q); printf("%d %d %d %d %d\n", F<int(int)>::v, F<int(int, ...)>::v, F<int(...) const>::v, F<int(...)>::v, dd(1, 2)); }
