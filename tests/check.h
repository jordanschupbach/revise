/* Shared by the tests: CHECK reports a failed condition and makes main fail. */
#include <stdio.h>
static int failures;
#define CHECK(x) ((x) ? (void)0 : (void)(failures++, printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #x)))
/* Hides a value from the optimizer, so that it is computed at run time. */
static volatile long long opaque_i;
static volatile double opaque_d;
#define RT(x) (opaque_i = (x), opaque_i)
#define RTD(x) (opaque_d = (x), opaque_d)
#define DONE() return failures != 0
