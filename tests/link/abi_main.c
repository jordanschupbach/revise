#include "../check.h"
#include "../abi.h"
int main(void) { abi_calls(); if (!failures) puts("abi ok"); DONE(); }
