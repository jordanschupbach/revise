#include <stdio.h>
#include <windows.h>
static int order;
static void NTAPI second(void *h, DWORD why, void *p) { (void)h; (void)p; if (why == DLL_PROCESS_ATTACH) order = order * 10 + 2; }
static void NTAPI first(void *h, DWORD why, void *p) { (void)h; (void)p; if (why == DLL_PROCESS_ATTACH) order = order * 10 + 1; }
__attribute__((section(".CRT$XLY"), used)) PIMAGE_TLS_CALLBACK later = second;
__attribute__((section(".CRT$XLB"), used)) PIMAGE_TLS_CALLBACK sooner = first;
int main(void) { printf("%d\n", order); return 0; }
