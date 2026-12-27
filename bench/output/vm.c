/* a bytecode interpreter: one big switch in a loop */
#include <stdio.h>
enum { PUSH, LOAD, STORE, ADD, SUB, MUL, AND, LT, JNZ, JMP, HALT };
static const int prog[] = {PUSH, 0, STORE, 0, PUSH, 0, STORE, 1,
    /* 8 */ LOAD, 1, LOAD, 0, PUSH, 3, MUL, PUSH, 7, ADD, PUSH, 1023, AND, ADD, STORE, 1, LOAD, 0, PUSH, 1, ADD, STORE, 0, LOAD, 0, PUSH, 4000000, LT, JNZ, 8, HALT};
static long run(const int *pc) {
    long st[16], *sp = st, var[4] = {0};
    for (;;) switch (*pc++) {
    case PUSH: *sp++ = *pc++; break;
    case LOAD: *sp++ = var[*pc++]; break;
    case STORE: var[*pc++] = *--sp; break;
    case ADD: sp--; sp[-1] += sp[0]; break;
    case SUB: sp--; sp[-1] -= sp[0]; break;
    case MUL: sp--; sp[-1] *= sp[0]; break;
    case AND: sp--; sp[-1] &= sp[0]; break;
    case LT: sp--; sp[-1] = sp[-1] < sp[0]; break;
    case JNZ: if (*--sp) pc = prog + *pc; else pc++; break;
    case JMP: pc = prog + *pc; break;
    case HALT: return var[1];
    }
}
int main(void) { printf("%ld\n", run(prog)); return 0; }
