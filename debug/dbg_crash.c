/* dbg_crash.c - turn a crash into a readable report file.
 *
 * A report contains: signal / exception code, fault address, pid, a symbolised
 * backtrace and the log ring-buffer tail. Reports land in
 * <dump_dir>/crash-<pid>-<epoch>.log so the CI pipeline can pick them up.
 *
 * POSIX: sigaction with SA_SIGINFO + SA_ONSTACK, chaining to the handler we
 *        replaced so core dumps and debuggers keep working.
 * Win32: SetUnhandledExceptionFilter for access violations plus signal() for
 *        abort/fpe/ill; the filter returns EXCEPTION_CONTINUE_SEARCH so Windows
 *        Error Reporting still gets its dump.
 *
 * Only async-signal-safe calls are used for the file writes (open/write/close/
 * fsync). Formatting still goes through snprintf, a deliberate trade-off: pure
 * write() formatting would hide the very information the report exists for. */
#define _GNU_SOURCE
#include "dbg.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)

#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <sys/types.h>
#define ds_open(path) _open((path), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE)
#define ds_write      _write
#define ds_close      _close
#define ds_sync       _commit
#define ds_getpid     _getpid
#define ds_mkdir(p)   _mkdir(p)

#else

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define ds_open(path) open((path), O_WRONLY | O_CREAT | O_TRUNC, 0644)
#define ds_write      write
#define ds_close      close
#define ds_sync       fsync
#define ds_getpid     getpid
#define ds_mkdir(p)   mkdir((p), 0755)

#endif

/* VitaSDK's newlib <signal.h> has no siginfo_t payload, no sa_sigaction and no
 * SA_SIGINFO/SA_ONSTACK, so that port installs a plain sa_handler instead. */
#if defined(__vita__) || defined(__PSP2__)
#define DS_HAVE_SIGINFO 0
#else
#define DS_HAVE_SIGINFO 1
#endif

static char         g_dump_dir[512] = ".";
static char         g_last_report[640];
static dbg_crash_fn g_hook = NULL;
static int          g_installed = 0;

#if !defined(_WIN32) && DS_HAVE_SIGINFO
static struct sigaction g_old_segv, g_old_abrt, g_old_bus, g_old_ill, g_old_fpe;
#endif

static const char *signame(int sig) {
    switch (sig) {
    case SIGSEGV: return "SIGSEGV";
    case SIGABRT: return "SIGABRT";
    case SIGILL:  return "SIGILL";
    case SIGFPE:  return "SIGFPE";
#if defined(SIGBUS)
    case SIGBUS:  return "SIGBUS";
#endif
    default:      return "signal";
    }
}

static void append_fd(int fd, const char *s) {
    if (!s) return;
    size_t n = strlen(s);
    while (n > 0) {
        int w = (int)ds_write(fd, s, (unsigned)n);
        if (w <= 0) break;
        s += w;
        n -= (size_t)w;
    }
}

#if defined(_WIN32)
static const char *win_exception_name(DWORD code) {
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:      return "ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:    return "FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_FLT_STACK_CHECK:       return "FLT_STACK_CHECK";
    case EXCEPTION_ILLEGAL_INSTRUCTION:   return "ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:         return "IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "INT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION:      return "PRIV_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW:        return "STACK_OVERFLOW";
    default:                               return "EXCEPTION";
    }
}
#endif

/* single place that writes the report; returns 1 when a file was written */
static int emit_report(const char *kind, const char *detail, const void *fault_addr) {
    char path[sizeof g_last_report];
    time_t now = time(NULL);
    snprintf(path, sizeof path, "%s/crash-%d-%ld.log", g_dump_dir, (int)ds_getpid(), (long)now);

    int fd = ds_open(path);
    if (fd < 0) return 0;

    char buf[512];
    append_fd(fd, "=== demonstar crash report ===\n");
    snprintf(buf, sizeof buf, "kind: %s\n", kind ? kind : "crash");
    append_fd(fd, buf);
    if (detail) { snprintf(buf, sizeof buf, "detail: %s\n", detail); append_fd(fd, buf); }
    if (fault_addr) { snprintf(buf, sizeof buf, "fault addr: %p\n", fault_addr); append_fd(fd, buf); }
    snprintf(buf, sizeof buf, "pid: %d\n", (int)ds_getpid());
    append_fd(fd, buf);
    snprintf(buf, sizeof buf, "uptime us: %llu\n", (unsigned long long)dbg_now_us());
    append_fd(fd, buf);

    append_fd(fd, "\n--- backtrace ---\n");
    void *frames[64];
    int n = dbg_backtrace(frames, 64);
    if (n == 0) append_fd(fd, "  (backtrace unavailable)\n");
    for (int i = 0; i < n; i++) {
        char sym[512];
        dbg_symbolize(frames[i], sym, sizeof sym);
        snprintf(buf, sizeof buf, "  #%02d %s\n", i, sym);
        append_fd(fd, buf);
    }

    append_fd(fd, "\n--- log tail ---\n");
    char tail[8192];
    size_t tl = dbg_log_tail(tail, sizeof tail);
    append_fd(fd, tl ? tail : "(empty)\n");
    append_fd(fd, "\n=== end ===\n");
    ds_sync(fd);
    ds_close(fd);

    snprintf(g_last_report, sizeof g_last_report, "%s", path);
    append_fd(2, "crash report: ");
    append_fd(2, path);
    append_fd(2, "\n");
    return 1;
}

#if defined(_WIN32)

static LONG WINAPI win_exception_filter(EXCEPTION_POINTERS *ep) {
    DWORD code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
    const void *addr = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionAddress : NULL;
    char detail[256];
    snprintf(detail, sizeof detail, "%s (0x%08lx)", win_exception_name(code), (unsigned long)code);
    if (emit_report("structured-exception", detail, addr) && g_hook && g_last_report[0])
        g_hook(g_last_report);
    return EXCEPTION_CONTINUE_SEARCH;   /* let WER/AttachDebugger still work */
}

static void win_signal_handler(int sig) {
    if (emit_report(signame(sig), "raised signal", NULL) && g_hook && g_last_report[0])
        g_hook(g_last_report);
    signal(sig, SIG_DFL);
    raise(sig);
}

void dbg_install_crash_handler(const char *dump_dir) {
    if (dump_dir && *dump_dir) snprintf(g_dump_dir, sizeof g_dump_dir, "%s", dump_dir);
    ds_mkdir(g_dump_dir);
    if (g_installed) return;
    SetUnhandledExceptionFilter(win_exception_filter);
    signal(SIGSEGV, win_signal_handler);
    signal(SIGABRT, win_signal_handler);
    signal(SIGFPE,  win_signal_handler);
    signal(SIGILL,  win_signal_handler);
    g_installed = 1;
    DBG_INFOF("crash handler installed (Win32), dumps in %s", g_dump_dir);
}

#else /* POSIX */

#if DS_HAVE_SIGINFO
static void crash_handler(int sig, siginfo_t *si, void *uc) {
    (void)uc;
    char detail[128];
    snprintf(detail, sizeof detail, "%s (%d), code %d", signame(sig), sig, si ? si->si_code : 0);
    if (emit_report("signal", detail, si ? (const void *)si->si_addr : NULL) &&
        g_hook && g_last_report[0])
        g_hook(g_last_report);

#if defined(SA_SIGINFO)
    /* chain to whatever handler we replaced, so debuggers/core dumps still run */
    struct sigaction *old = NULL;
    if (sig == SIGSEGV) old = &g_old_segv;
    else if (sig == SIGABRT) old = &g_old_abrt;
    else if (sig == SIGILL) old = &g_old_ill;
    else if (sig == SIGFPE) old = &g_old_fpe;
#if defined(SIGBUS)
    else if (sig == SIGBUS) old = &g_old_bus;
#endif
    if (old && (old->sa_flags & SA_SIGINFO) && old->sa_sigaction &&
        old->sa_sigaction != (void (*)(int, siginfo_t *, void *))crash_handler) {
        old->sa_sigaction(sig, si, uc);
        return;
    }
#endif
    signal(sig, SIG_DFL);
    raise(sig);
}
#else /* !DS_HAVE_SIGINFO */
static void crash_handler(int sig) {
    char detail[128];
    snprintf(detail, sizeof detail, "%s (%d)", signame(sig), sig);
    if (emit_report("signal", detail, NULL) && g_hook && g_last_report[0])
        g_hook(g_last_report);
    signal(sig, SIG_DFL);
    raise(sig);
}
#endif /* DS_HAVE_SIGINFO */

#if DS_HAVE_SIGINFO
static void install_one(int sig, struct sigaction *old) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(sig, &sa, old);
}
#else
/* newlib on this target declares neither sigaction() nor struct sigaction in
 * any usable form, so the handler is installed through signal() and previous
 * handlers cannot be chained. */
static void install_one(int sig) { signal(sig, crash_handler); }
#endif

void dbg_install_crash_handler(const char *dump_dir) {
    if (dump_dir && *dump_dir) snprintf(g_dump_dir, sizeof g_dump_dir, "%s", dump_dir);
    ds_mkdir(g_dump_dir);
    if (g_installed) return;

#if DS_HAVE_SIGINFO
    /* a dedicated alternate stack keeps the handler alive on stack overflow.
       A fixed size is used on purpose: SIGSTKSZ is not a constant on modern
       glibc (it expands to a sysconf() call), so it cannot size an array. */
    static char altstack[64 * 1024];
    stack_t ss;
    ss.ss_sp = altstack;
    ss.ss_size = sizeof altstack;
    ss.ss_flags = 0;
    sigaltstack(&ss, NULL);
#endif

#if DS_HAVE_SIGINFO
    install_one(SIGSEGV, &g_old_segv);
    install_one(SIGABRT, &g_old_abrt);
    install_one(SIGILL,  &g_old_ill);
    install_one(SIGFPE,  &g_old_fpe);
#if defined(SIGBUS)
    install_one(SIGBUS,  &g_old_bus);
#endif
#else
    install_one(SIGSEGV);
    install_one(SIGABRT);
    install_one(SIGILL);
    install_one(SIGFPE);
#if defined(SIGBUS)
    install_one(SIGBUS);
#endif
#endif
    g_installed = 1;
    DBG_INFOF("crash handler installed, dumps in %s", g_dump_dir);
}

#endif /* _WIN32 */

void dbg_set_crash_hook(dbg_crash_fn fn) { g_hook = fn; }

const char *dbg_last_crash_report(void) {
    return g_last_report[0] ? g_last_report : NULL;
}

const char *dbg_write_report(const char *reason) {
    char path[sizeof g_last_report];
    snprintf(path, sizeof path, "%s/report-%d-%ld.log", g_dump_dir, (int)ds_getpid(), (long)time(NULL));
    FILE *f = fopen(path, "w");
    if (!f) return NULL;
    fprintf(f, "=== demonstar debug report (%s) ===\n", reason ? reason : "manual");
    fprintf(f, "uptime us: %llu\n", (unsigned long long)dbg_now_us());
    void *frames[64];
    int n = dbg_backtrace(frames, 64);
    for (int i = 0; i < n; i++) {
        char sym[512];
        dbg_symbolize(frames[i], sym, sizeof sym);
        fprintf(f, "  #%02d %s\n", i, sym);
    }
    fputs("\n--- log tail ---\n", f);
    char tail[8192];
    size_t tl = dbg_log_tail(tail, sizeof tail);
    if (tl) fwrite(tail, 1, tl, f);
    fclose(f);
    snprintf(g_last_report, sizeof g_last_report, "%s", path);
    DBG_INFOF("debug report written: %s", path);
    return g_last_report;
}
