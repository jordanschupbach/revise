// Names of types in __PRETTY_FUNCTION__, as g++ writes them.
#include <stdio.h>
template <class T> void k(T &&) { puts(__PRETTY_FUNCTION__); } void fn(int) {} template <class T> void t() { puts(__PRETTY_FUNCTION__); }
int main() { int a[3]; k(a); k(&a); k(fn); k(&fn); t<int[4]>(); t<int(char, ...)>(); t<int *const *>(); t<const char *&>(); t<const char *const>(); t<int (**)(long)>(); t<const char (&)[2]>(); t<decltype(nullptr) *>(); t<int[]>(); t<const char *const [3]>(); }
