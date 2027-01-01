/* the limits that GCC predefines, and the pause of loops that wait */
#include <stdint.h>
#include <stddef.h>
#define SAME(m, v, t) _Static_assert((m) == (v) && sizeof(m) == sizeof(t), #m)
SAME(__INT8_MAX__, INT8_MAX, int); SAME(__INT16_MAX__, INT16_MAX, int); SAME(__INT32_MAX__, INT32_MAX, int); SAME(__INT64_MAX__, INT64_MAX, int64_t);
SAME(__UINT8_MAX__, UINT8_MAX, int); SAME(__UINT16_MAX__, UINT16_MAX, int); SAME(__UINT32_MAX__, UINT32_MAX, unsigned); SAME(__UINT64_MAX__, UINT64_MAX, uint64_t);
SAME(__SIZE_MAX__, (size_t)-1, size_t); SAME(__PTRDIFF_MAX__, PTRDIFF_MAX, ptrdiff_t); SAME(__INTPTR_MAX__, INTPTR_MAX, intptr_t); SAME(__UINTPTR_MAX__, UINTPTR_MAX, uintptr_t);
int main(void) {
    int i;
    for (i = 0; i < 3; i++) __builtin_ia32_pause();
    return i != 3;
}
