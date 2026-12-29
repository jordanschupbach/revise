/* The few operating system services that ISO C lacks. */

#if defined(_WIN32)
#include <windows.h>
static void RCC_chmodx(const char *path) { (void)path; }
static void *RCC_mapmem(size_t n) { return VirtualAlloc(NULL, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); }
static void RCC_unmapmem(void *p, size_t n) { (void)n; VirtualFree(p, 0, MEM_RELEASE); }
static int RCC_makeexec(void *p, size_t n) {
    DWORD old;
    return n && !VirtualProtect(p, n, PAGE_EXECUTE_READ, &old);
}
static int RCC_fileid(const char *path, BY_HANDLE_FILE_INFORMATION *id) {
    HANDLE h = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    int ok = h != INVALID_HANDLE_VALUE && GetFileInformationByHandle(h, id);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return ok;
}
static int RCC_samefile(const char *a, const char *b) {
    BY_HANDLE_FILE_INFORMATION x, y;
    return RCC_fileid(a, &x) && RCC_fileid(b, &y) && x.dwVolumeSerialNumber == y.dwVolumeSerialNumber && x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow;
}
static void *RCC_dlopen(const char *name) { return (void *)LoadLibraryA(name); }
static void *RCC_dlsym(void *lib, const char *name) {
    static const char *const std[] = {"msvcrt.dll", "ucrtbase.dll", "kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll"};
    union { FARPROC f; void *p; } u;
    size_t i;
    if (lib) { u.f = GetProcAddress((HMODULE)lib, name); return u.p; }
    u.f = GetProcAddress(GetModuleHandleA(NULL), name);
    for (i = 0; !u.f && i < sizeof std / sizeof *std; i++) {
        HMODULE m = GetModuleHandleA(std[i]);
        if (m) u.f = GetProcAddress(m, name);
    }
    return u.p;
}
#else
#include <dlfcn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#define RCC_MAP_ANON (RCC_HOST_OS == RCC_MACOS ? 0x1000 : 0x20) /* hidden by strict C99 headers */
static void RCC_chmodx(const char *path) {
    mode_t m = umask(0);
    umask(m);
    chmod(path, 0777 & ~m);
}
static int RCC_samefile(const char *a, const char *b) {
    struct stat x, y;
    return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}
static void *RCC_mapmem(size_t n) {
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | RCC_MAP_ANON, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
static void RCC_unmapmem(void *p, size_t n) { munmap(p, n); }
#if RCC_HOST_ARCH == RCC_ARM64
#if defined(__APPLE__)
extern void sys_icache_invalidate(void *, size_t);
#define RCC_FLUSH(p, n) sys_icache_invalidate(p, n)
#else
extern void __clear_cache(void *, void *);
#define RCC_FLUSH(p, n) __clear_cache(p, (char *)(p) + (n))
#endif
#else
#define RCC_FLUSH(p, n) ((void)0)
#endif
static int RCC_makeexec(void *p, size_t n) {
    if (n && mprotect(p, n, PROT_READ | PROT_EXEC)) return -1;
    RCC_FLUSH(p, n);
    return 0;
}
static void *RCC_dlopen(const char *name) { return dlopen(name, RTLD_NOW | RTLD_GLOBAL); }
static void *RCC_dlsym(void *lib, const char *name) {
    void *self = lib ? lib : dlopen(NULL, RTLD_NOW);
    return self ? dlsym(self, name) : NULL;
}
#endif
