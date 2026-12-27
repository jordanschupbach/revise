/* System headers with all extensions, and the layouts they give. */
#define _GNU_SOURCE
#include "../check.h"
#include <signal.h>
#include <stddef.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>
#if defined __linux__
#include <fcntl.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <ucontext.h>
#include <unistd.h>
#endif

static volatile int got;
static void handler(int s) { got = s; }

int main(void) {
    signal(SIGTERM, handler);
    raise(SIGTERM);
    CHECK(got == SIGTERM);
#if defined __linux__ && defined __aarch64__
    /* vector registers are 128-bit integers in the kernel's headers */
    CHECK(sizeof(struct fpsimd_context) == 528 && offsetof(struct fpsimd_context, vregs) == 16);
    CHECK(sizeof(ucontext_t) == 4560);
#elif defined __linux__
    CHECK(sizeof(ucontext_t) == 968 && sizeof(pthread_mutex_t) == 40);
#endif
    DONE();
}
