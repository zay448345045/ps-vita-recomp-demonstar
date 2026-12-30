/* dbg_backtrace.c - stack capture on glibc, bionic and Win32.
 *
 * glibc path:  <execinfo.h> backtrace() + dladdr() for symbol names.
 * Android:     _Unwind_Backtrace (bionic ships only a limited execinfo.h).
 * Win32:       CaptureStackBackTrace from kernel32; module names come from
 *              GetModuleHandleEx/GetModuleFileNameA (no dbghelp dependency, so
 *              the release zip needs no PDB to be useful).
 *
 * Symbolisation never spawns a process: addr2line inside a crash handler is not
 * async-signal-safe, and the release builds must not depend on a toolchain. */
#define _GNU_SOURCE
#include "dbg.h"

#include <stdio.h>
#include <string.h>

#define DBG_MAX_FRAMES 64

/* VitaSDK ships a bare newlib: neither <execinfo.h> nor dladdr() exists, and
 * there is no <unwind.h> worth relying on.  Capture degrades to "no frames",
 * which dbg_backtrace_dump/crash reports already render as unavailable. */
#if defined(__vita__) || defined(__PSP2__)
#define DBG_NO_EXECINFO 1
#endif

#if defined(_WIN32)

#include <windows.h>

int dbg_backtrace(void **frames, int max_frames) {
    if (!frames || max_frames <= 0) return 0;
    USHORT want = (USHORT)(max_frames > DBG_MAX_FRAMES ? DBG_MAX_FRAMES : max_frames);
    return (int)CaptureStackBackTrace(0, want, frames, NULL);
}

int dbg_symbolize(void *addr, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
    HMODULE mod = NULL;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)addr, &mod)) {
        snprintf(out, cap, "%p", addr);
        return 1;
    }
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(mod, path, sizeof path);
    if (n == 0 || n >= sizeof path) snprintf(path, sizeof path, "?");
    const char *base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    snprintf(out, cap, "%p  %s+0x%llx", addr, base,
             (unsigned long long)((uintptr_t)addr - (uintptr_t)mod));
    return 1;
}

#else /* POSIX */

#if defined(__ANDROID__)
#include <unwind.h>
#include <dlfcn.h>
#elif defined(DBG_NO_EXECINFO)
/* no unwinder, no dlfcn: see DBG_NO_EXECINFO above */
#else
#include <execinfo.h>
#include <dlfcn.h>
#endif

#if defined(__ANDROID__)
typedef struct {
    void **frames;
    int    max;
    int    count;
} unwind_state_t;

static _Unwind_Reason_Code unwind_cb(struct _Unwind_Context *ctx, void *arg) {
    unwind_state_t *st = (unwind_state_t *)arg;
    if (st->count >= st->max) return _URC_END_OF_STACK;
    uintptr_t ip = _Unwind_GetIP(ctx);
    if (ip) st->frames[st->count++] = (void *)ip;
    return _URC_NO_REASON;
}
#endif

int dbg_backtrace(void **frames, int max_frames) {
    if (!frames || max_frames <= 0) return 0;
#if defined(DBG_NO_EXECINFO)
    (void)max_frames;
    return 0;
#elif defined(__ANDROID__)
    unwind_state_t st = { frames, max_frames > DBG_MAX_FRAMES ? DBG_MAX_FRAMES : max_frames, 0 };
    _Unwind_Backtrace(unwind_cb, &st);
    return st.count;
#else
    int want = max_frames > DBG_MAX_FRAMES ? DBG_MAX_FRAMES : max_frames;
    return backtrace(frames, want);
#endif
}

int dbg_symbolize(void *addr, char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    out[0] = '\0';
#if (defined(__USE_GNU) || defined(_GNU_SOURCE) || defined(__ANDROID__)) && !defined(DBG_NO_EXECINFO)
    Dl_info info;
    if (dladdr(addr, &info) && info.dli_fname) {
        const char *mod = strrchr(info.dli_fname, '/');
        mod = mod ? mod + 1 : info.dli_fname;
        if (info.dli_sname)
            snprintf(out, cap, "%p  %s(%s+0x%lx)", addr, mod, info.dli_sname,
                     (unsigned long)((char *)addr - (char *)info.dli_saddr));
        else
            snprintf(out, cap, "%p  %s+0x%lx", addr, mod,
                     (unsigned long)((char *)addr - (char *)info.dli_fbase));
        return 1;
    }
#endif
    snprintf(out, cap, "%p", addr);
    return 1;
}

#endif /* _WIN32 */

/* dbg_backtrace_dump - print a symbolised trace to stderr.
 *
 * dbg.h has advertised this entry point since the first drop but only
 * dbg_backtrace()/dbg_symbolize() were ever implemented, so every caller
 * (rt.c abort paths, mod_smoke, crash smoke) failed to link. */
void dbg_backtrace_dump(int skip) {
    void *frames[DBG_MAX_FRAMES];
    int n = dbg_backtrace(frames, DBG_MAX_FRAMES);
    if (skip < 0) skip = 0;
    if (n <= skip) {
        fputs("  (no frames)\n", stderr);
        return;
    }
    for (int i = skip; i < n; i++) {
        char sym[512];
        dbg_symbolize(frames[i], sym, sizeof sym);
        fprintf(stderr, "  #%02d %s\n", i - skip, sym);
    }
    fflush(stderr);
}
