/* dbg_log.c - levelled logging with a ring-buffer tail and an optional JSONL
 * event stream. Everything is async-signal-friendly enough for the crash
 * handler, which reads the tail through dbg_log_tail(). */
#define _GNU_SOURCE
#include "dbg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#if defined(_WIN32)
#include <windows.h>
#endif

#define DBG_TAIL_CAP 8192

static dbg_level_t g_level = DBG_INFO;
static dbg_sink_fn g_sink = NULL;
static void       *g_sink_user = NULL;
static FILE       *g_log = NULL;
static FILE       *g_jsonl = NULL;
static char        g_app[64] = "app";
static char        g_tail[DBG_TAIL_CAP];
static size_t      g_tail_len = 0;

static const char *level_name(dbg_level_t lv) {
    switch (lv) {
    case DBG_TRACE: return "TRACE";
    case DBG_DEBUG: return "DEBUG";
    case DBG_INFO:  return "INFO";
    case DBG_WARN:  return "WARN";
    case DBG_ERROR: return "ERROR";
    case DBG_FATAL: return "FATAL";
    default:        return "OFF";
    }
}

uint64_t dbg_now_us(void) {
#if defined(_WIN32)
    /* mingw-w64 does not ship clock_gettime() in every configuration, so the
     * documented QueryPerformanceCounter path is used on Windows. */
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    if (freq.QuadPart == 0) return (uint64_t)GetTickCount64() * 1000ull;
    QueryPerformanceCounter(&now);
    return (uint64_t)((double)now.QuadPart * 1000000.0 / (double)freq.QuadPart);
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)(ts.tv_nsec / 1000);
#endif
    return (uint64_t)time(NULL) * 1000000ull;
}

static void wallclock(char *out, size_t cap) {
    time_t t = time(NULL);
    struct tm tmv;
    long ms = 0;
#if defined(_WIN32)
    SYSTEMTIME st;
    GetLocalTime(&st);
    ms = (long)st.wMilliseconds;
    localtime_s(&tmv, &t);
#else
#if defined(CLOCK_REALTIME)
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0) ms = ts.tv_nsec / 1000000L;
#endif
    localtime_r(&t, &tmv);
#endif
    snprintf(out, cap, "%02d:%02d:%02d.%03ld",
             tmv.tm_hour, tmv.tm_min, tmv.tm_sec, ms);
}

static void tail_push(const char *line) {
    size_t n = strlen(line);
    if (n + 1 >= DBG_TAIL_CAP) {
        /* keep the newest DBG_TAIL_CAP-2 bytes of an oversized line */
        line += n - (DBG_TAIL_CAP - 2);
        n = DBG_TAIL_CAP - 2;
    }
    if (g_tail_len + n + 1 > DBG_TAIL_CAP) {
        /* drop the oldest half to make room */
        size_t drop = g_tail_len / 2;
        memmove(g_tail, g_tail + drop, g_tail_len - drop);
        g_tail_len -= drop;
    }
    memcpy(g_tail + g_tail_len, line, n);
    g_tail_len += n;
    g_tail[g_tail_len++] = '\n';
    g_tail[g_tail_len] = '\0';
}

size_t dbg_log_tail(char *out, size_t cap) {
    if (!out || cap == 0) return 0;
    size_t n = g_tail_len < cap - 1 ? g_tail_len : cap - 1;
    memcpy(out, g_tail + (g_tail_len - n), n);
    out[n] = '\0';
    return n;
}

void dbg_init(const char *app_name, const char *log_path) {
    if (app_name) {
        snprintf(g_app, sizeof g_app, "%s", app_name);
    }
    const char *env = getenv("DEMONSTAR_LOG_LEVEL");
    if (env) {
        if (!strcmp(env, "trace")) g_level = DBG_TRACE;
        else if (!strcmp(env, "debug")) g_level = DBG_DEBUG;
        else if (!strcmp(env, "info")) g_level = DBG_INFO;
        else if (!strcmp(env, "warn")) g_level = DBG_WARN;
        else if (!strcmp(env, "error")) g_level = DBG_ERROR;
        else if (!strcmp(env, "off")) g_level = DBG_OFF;
    }
    if (log_path && *log_path && !g_log) {
        g_log = fopen(log_path, "a");
        if (g_log) {
            char ts[32];
            wallclock(ts, sizeof ts);
            fprintf(g_log, "\n===== %s start %s =====\n", g_app, ts);
            fflush(g_log);
        }
    }
    DBG_INFOF("dbg init: app=%s level=%s log=%s", g_app, level_name(g_level),
              g_log ? log_path : "(stderr only)");
}

void dbg_shutdown(void) {
    DBG_INFOF("dbg shutdown");
    if (g_log) { fflush(g_log); fclose(g_log); g_log = NULL; }
    if (g_jsonl) { fflush(g_jsonl); fclose(g_jsonl); g_jsonl = NULL; }
}

void dbg_set_level(dbg_level_t lv) { g_level = lv; }
dbg_level_t dbg_get_level(void) { return g_level; }

void dbg_set_sink(dbg_sink_fn fn, void *user) {
    g_sink = fn;
    g_sink_user = user;
}

int dbg_set_jsonl(const char *path) {
    if (g_jsonl) { fclose(g_jsonl); g_jsonl = NULL; }
    if (!path || !*path) return 0;
    g_jsonl = fopen(path, "a");
    return g_jsonl ? 0 : -1;
}

void dbg_vlog(dbg_level_t lv, const char *file, int line, const char *fmt, va_list ap) {
    if (lv < g_level || g_level == DBG_OFF) return;

    char msg[2048];
    vsnprintf(msg, sizeof msg, fmt, ap);

    char ts[32];
    wallclock(ts, sizeof ts);

    const char *base = file ? strrchr(file, '/') : NULL;
    base = base ? base + 1 : file;

    char line_buf[2304];
    snprintf(line_buf, sizeof line_buf, "[%s] [%s] %s:%d %s",
             ts, level_name(lv), base ? base : "?", line, msg);

    tail_push(line_buf);

    if (g_sink) g_sink(lv, line_buf, g_sink_user);

    if (g_log) {
        fprintf(g_log, "%s\n", line_buf);
        if (lv >= DBG_ERROR) fflush(g_log);
    }
    fprintf(stderr, "%s\n", line_buf);
    if (lv >= DBG_ERROR) fflush(stderr);

#if defined(__ANDROID__)
    {
        int prio = ANDROID_LOG_INFO;
        if (lv == DBG_WARN) prio = ANDROID_LOG_WARN;
        else if (lv == DBG_ERROR) prio = ANDROID_LOG_ERROR;
        else if (lv == DBG_FATAL) prio = ANDROID_LOG_FATAL;
        else if (lv == DBG_DEBUG) prio = ANDROID_LOG_DEBUG;
        __android_log_write(prio, g_app, msg);
    }
#endif

    if (g_jsonl) {
        fprintf(g_jsonl,
                "{\"t\":\"%s\",\"app\":\"%s\",\"level\":\"%s\",\"file\":\"%s\",\"line\":%d,\"msg\":\"%s\"}\n",
                ts, g_app, level_name(lv), base ? base : "?", line, msg);
        if (lv >= DBG_ERROR) fflush(g_jsonl);
    }
}

void dbg_log(dbg_level_t lv, const char *file, int line, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    dbg_vlog(lv, file, line, fmt, ap);
    va_end(ap);
}

void dbg_hexdump(dbg_level_t lv, const void *data, size_t len, const char *tag) {
    const unsigned char *p = (const unsigned char *)data;
    char line[8 + 16 * 3 + 2];
    char ascii[17];
    for (size_t off = 0; off < len; off += 16) {
        size_t n = len - off < 16 ? len - off : 16;
        int pos = 0;
        for (size_t i = 0; i < 16; i++) {
            if (i < n) {
                pos += snprintf(line + pos, sizeof line - pos, "%02x ", p[off + i]);
                ascii[i] = (p[off + i] >= 32 && p[off + i] < 127) ? (char)p[off + i] : '.';
            } else {
                pos += snprintf(line + pos, sizeof line - pos, "   ");
                ascii[i] = ' ';
            }
        }
        ascii[n] = '\0';
        line[pos > 0 ? pos - 1 : 0] = '\0';
        dbg_log(lv, __FILE__, __LINE__, "%s +%04x | %s | %s", tag ? tag : "dump",
                (unsigned)off, line, ascii);
    }
}

void dbg_assert_fail(const char *expr, const char *file, int line, const char *func) {
    dbg_log(DBG_ERROR, file, line, "assertion failed: (%s) in %s", expr ? expr : "?",
            func ? func : "?");
    dbg_backtrace_dump(2);
    dbg_write_report("assert");
    abort();
}

void dbg_frame_mark(const char *what, uint64_t frame_index) {
    dbg_log(DBG_TRACE, __FILE__, __LINE__, "frame %llu: %s",
            (unsigned long long)frame_index, what ? what : "?");
}
