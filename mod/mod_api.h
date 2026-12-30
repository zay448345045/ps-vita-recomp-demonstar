/* mod_api.h - the plugin ABI of the unified DemonStar build.
 *
 * A mod is a shared object exporting exactly one symbol, ds_mod_query(), which
 * returns a descriptor table. The runtime hands the plugin a host table with
 * everything a mod may touch: logging, asset overlay, guest memory patching,
 * import hooking and a per-frame callback. Because the ABI is versioned and
 * table based, plugins keep working across rebuilds of the recompiled core.
 *
 * Minimal plugin:
 *
 *     #include "mod_api.h"
 *     static const ds_mod_host_t *g_host;
 *     static int on_load(const ds_mod_host_t *h) {
 *         g_host = h;
 *         h->log(2, "hello from mod");
 *         h->overlay_add("mods/hello/assets");
 *         return 0;
 *     }
 *     static const ds_mod_desc_t g_desc = {
 *         DS_MOD_API_VERSION, "hello", "Hello mod", "1.0", "you", "demo",
 *         on_load, 0, 0, 0
 *     };
 *     DS_MOD_EXPORT const ds_mod_desc_t *ds_mod_query(void) { return &g_desc; }
 *
 * Build: cc -shared -fPIC -Imod hello.c -o hello.so
 */
#ifndef DS_MOD_API_H
#define DS_MOD_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DS_MOD_API_VERSION 1u
#define DS_MOD_ENTRY_SYMBOL "ds_mod_query"

#if defined(_WIN32)
#  define DS_MOD_EXPORT __declspec(dllexport)
#else
#  define DS_MOD_EXPORT __attribute__((visibility("default")))
#endif

/* Log levels mirror dbg_level_t so plugins need no dependency on dbg.h. */
enum {
    DS_LOG_TRACE = 0,
    DS_LOG_DEBUG = 1,
    DS_LOG_INFO  = 2,
    DS_LOG_WARN  = 3,
    DS_LOG_ERROR = 4,
    DS_LOG_FATAL = 5
};

typedef struct ds_mod_host {
    uint32_t api_version;

    /* logging */
    void (*log)(int level, const char *fmt, ...);

    /* asset overlay: dir has priority over the game data folder */
    int         (*overlay_add)(const char *dir);
    const char *(*path_resolve)(const char *name, char *out, int cap);

    /* guest memory (offsets inside the 64 MB guest address space) */
    int      (*mem_read)(uint32_t addr, void *buf, uint32_t len);
    int      (*mem_write)(uint32_t addr, const void *buf, uint32_t len);
    uint32_t (*guest_alloc)(uint32_t size);

    /* import hook: fn replaces the shim of `name`, returns previous hook */
    void *(*hook_install)(const char *name, void *fn);
    void *(*hook_lookup)(const char *name);

    /* frame callback (called once per presented frame) */
    int (*on_frame)(void (*fn)(uint64_t frame_index));

    /* misc */
    uint64_t (*ticks_us)(void);
    const char *(*game_id)(void);
    const char *(*save_dir)(void);
} ds_mod_host_t;

typedef struct ds_mod_desc {
    uint32_t    api_version;
    const char *id;
    const char *name;
    const char *version;
    const char *author;
    const char *description;

    int  (*mod_load)(const ds_mod_host_t *host);  /* required */
    int  (*mod_start)(void);                      /* optional, after all mods loaded */
    void (*mod_stop)(void);                       /* optional */
    void (*mod_unload)(void);                     /* optional */
} ds_mod_desc_t;

typedef const ds_mod_desc_t *(*ds_mod_query_fn)(void);

#ifdef __cplusplus
}
#endif
#endif /* DS_MOD_API_H */
