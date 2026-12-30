/* dbg.h - levelled logging, backtraces, crash reports and a guarded allocator.
 *
 * One header for every debug facility used by the runtime, the hosts, the mod
 * loader and the bundled tools. Nothing here depends on a third-party package,
 * so the build stays reproducible offline; the optional extra instrumentation
 * (ASan/UBSan/gcov) is switched on with the DS_SANITIZE / DS_COVERAGE options.
 *
 * Typical use:
 *     dbg_init("demonstar", "/tmp/demonstar.log");
 *     dbg_install_crash_handler("/tmp/demonstar-crash");
 *     DBG_INFO("game dir %s", host_game_dir());
 */
#ifndef DS_DBG_H
#define DS_DBG_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DBG_TRACE = 0,
    DBG_DEBUG = 1,
    DBG_INFO  = 2,
    DBG_WARN  = 3,
    DBG_ERROR = 4,
    DBG_FATAL = 5,
    DBG_OFF   = 6
} dbg_level_t;

/* Custom sink: receives fully formatted lines (without trailing newline). */
typedef void (*dbg_sink_fn)(dbg_level_t lv, const char *line, void *user);

/* ------------------------------------------------------------------ logging */
void        dbg_init(const char *app_name, const char *log_path);
void        dbg_shutdown(void);
void        dbg_set_level(dbg_level_t lv);
dbg_level_t dbg_get_level(void);
void        dbg_set_sink(dbg_sink_fn fn, void *user);
int         dbg_set_jsonl(const char *path);   /* structured event stream, 0 = ok */

void dbg_log(dbg_level_t lv, const char *file, int line, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 4, 5)))
#endif
    ;
void dbg_vlog(dbg_level_t lv, const char *file, int line, const char *fmt, va_list ap)
#if defined(__GNUC__)
    __attribute__((format(printf, 4, 0)))
#endif
    ;
void dbg_hexdump(dbg_level_t lv, const void *data, size_t len, const char *tag);

/* Copy the most recent log lines (the ring buffer tail) into out. */
size_t dbg_log_tail(char *out, size_t cap);

/* ---------------------------------------------------------------- backtrace */
int  dbg_backtrace(void **frames, int max_frames);
void dbg_backtrace_dump(int skip);
int  dbg_symbolize(void *addr, char *out, size_t cap);

/* ------------------------------------------------------------------- crash  */
typedef void (*dbg_crash_fn)(const char *report_path);

void        dbg_install_crash_handler(const char *dump_dir);
void        dbg_set_crash_hook(dbg_crash_fn fn);
const char *dbg_last_crash_report(void);
/* Write a report now (used by DBG_FATAL / mod load failures). */
const char *dbg_write_report(const char *reason);

/* ---------------------------------------------------------------- asserts  */
void dbg_assert_fail(const char *expr, const char *file, int line, const char *func);

/* ------------------------------------------------------------- allocator   */
void  *dbg_malloc(size_t n, const char *tag);
void  *dbg_calloc(size_t n, size_t sz, const char *tag);
void  *dbg_realloc(void *p, size_t n, const char *tag);
void   dbg_free(void *p);
size_t dbg_mem_inuse(void);
size_t dbg_mem_blocks(void);
void   dbg_mem_report(void);

/* ----------------------------------------------------------------- helpers */
uint64_t dbg_now_us(void);
void     dbg_frame_mark(const char *what, uint64_t frame_index);

#ifdef __cplusplus
}
#endif

/* ------------------------------------------------------------------- macros */
#define DBG_TRACEF(...) dbg_log(DBG_TRACE, __FILE__, __LINE__, __VA_ARGS__)
#define DBG_DEBUGF(...) dbg_log(DBG_DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define DBG_INFOF(...)  dbg_log(DBG_INFO,  __FILE__, __LINE__, __VA_ARGS__)
#define DBG_WARNF(...)  dbg_log(DBG_WARN,  __FILE__, __LINE__, __VA_ARGS__)
#define DBG_ERRORF(...) dbg_log(DBG_ERROR, __FILE__, __LINE__, __VA_ARGS__)
#define DBG_FATALF(...) do { dbg_log(DBG_FATAL, __FILE__, __LINE__, __VA_ARGS__); \
                             dbg_write_report("fatal"); } while (0)

#define DBG_ASSERT(expr) \
    do { if (!(expr)) dbg_assert_fail(#expr, __FILE__, __LINE__, __func__); } while (0)
#define DBG_ASSERT_MSG(expr, ...) \
    do { if (!(expr)) { dbg_log(DBG_ERROR, __FILE__, __LINE__, __VA_ARGS__); \
                        dbg_assert_fail(#expr, __FILE__, __LINE__, __func__); } } while (0)

#define DBG_SCOPE(name) \
    for (int dbg_scope_once = (DBG_TRACEF("enter %s", name), 0); !dbg_scope_once; dbg_scope_once++)

#endif /* DS_DBG_H */
