/* mod_glue.c - wires the mod framework and the debug library into the runtime.
 *
 * Called once from game_main() after the guest image is loaded and the import
 * table is live, which is the earliest point where a mod can patch memory or
 * hook an import safely. All entry points are optional: when the mod layer is not
 * linked (or no mods are installed) the game runs exactly as vanilla.
 */
#define _GNU_SOURCE
#include "win32.h"
#include "games.h"
#include "dbg.h"
#include "mod_internal.h"

#include <stdarg.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

static int g_mods_ready = 0;
static char g_log_path[512];
static char g_crash_dir[512];

/* ---------------------------------------------------------------- helpers */
static int is_dir(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFDIR) != 0;
}

static const char *pick_dir(char (*cand)[512], int n) {
    for (int i = 0; i < n; i++)
        if (cand[i][0] && is_dir(cand[i])) return cand[i];
    return NULL;
}

/* ------------------------------------------------------- host table entries */
static void glue_log(int level, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    dbg_vlog((dbg_level_t)level, "mod", 0, fmt, ap);
    va_end(ap);
}

static const char *glue_game_id(void) { return g_game_id ? g_game_id : "?"; }
static const char *glue_save_dir(void) { return rt_save_dir(); }

static int glue_mem_read(uint32_t addr, void *buf, uint32_t len) {
    if (!MEM || !buf) return -1;
    if (addr >= GUEST_MEM_SIZE || len > GUEST_MEM_SIZE - addr) return -1;
    memcpy(buf, MEM + addr, len);
    return 0;
}

static int glue_mem_write(uint32_t addr, const void *buf, uint32_t len) {
    if (!MEM || !buf) return -1;
    if (addr >= GUEST_MEM_SIZE || len > GUEST_MEM_SIZE - addr) return -1;
    memcpy(MEM + addr, buf, len);
    return 0;
}

static uint32_t glue_guest_alloc(uint32_t size) { return guest_alloc(size); }

static int glue_on_frame(void (*fn)(uint64_t)) { return mod_frame_callback_add(fn); }

static uint64_t glue_ticks_us(void) { return dbg_now_us(); }

/* ------------------------------------------------------------------ hooks  */
/* Called from every import shim (see SHIM() in rt.h). */
void *ds_mod_hook_lookup(const char *name) {
    if (!g_mods_ready) return NULL;
    return mod_hook_lookup(name);
}

/* ---------------------------------------------------------- crash handling */
static void crash_hook(const char *report_path) {
    /* stderr may already be gone at this point; nothing else is safe here */
    if (report_path) rt_log("crash report: %s\n", report_path);
}

static void setup_debug(void) {
    const char *env;

    /* log file: <save dir>/demonstar.log unless overridden */
    env = getenv("DEMONSTAR_LOG_FILE");
    if (env && *env) snprintf(g_log_path, sizeof g_log_path, "%s", env);
    else snprintf(g_log_path, sizeof g_log_path, "%s/demonstar.log", rt_save_dir());

    dbg_init("demonstar", g_log_path);
    dbg_set_level(getenv("DEMONSTAR_VERBOSE") ? DBG_DEBUG : DBG_INFO);

    /* structured event stream, consumed by the CI log analyser */
    env = getenv("DEMONSTAR_JSONL");
    if (env && *env) dbg_set_jsonl(env);

    env = getenv("DEMONSTAR_CRASH_DIR");
    if (env && *env) snprintf(g_crash_dir, sizeof g_crash_dir, "%s", env);
    else snprintf(g_crash_dir, sizeof g_crash_dir, "%s/crash", rt_save_dir());

    dbg_set_crash_hook(crash_hook);
    dbg_install_crash_handler(g_crash_dir);
}

/* -------------------------------------------------------------- mod bring-up */
void mod_bootstrap(void) {
    if (g_mods_ready) return;

    setup_debug();

    ds_mod_host_t host;
    memset(&host, 0, sizeof host);
    host.api_version = DS_MOD_API_VERSION;
    host.log = glue_log;
    host.overlay_add = mod_overlay_add;
    host.path_resolve = mod_resolve_path;
    host.mem_read = glue_mem_read;
    host.mem_write = glue_mem_write;
    host.guest_alloc = glue_guest_alloc;
    host.hook_install = mod_hook_install;
    host.hook_lookup = mod_hook_lookup;
    host.on_frame = glue_on_frame;
    host.ticks_us = glue_ticks_us;
    host.game_id = glue_game_id;
    host.save_dir = glue_save_dir;

    char cand[4][512];
    memset(cand, 0, sizeof cand);
    const char *env = getenv("DEMONSTAR_MODS");
    if (env && *env) snprintf(cand[0], sizeof cand[0], "%s", env);
    snprintf(cand[1], sizeof cand[1], "%s/mods", host_game_dir());
    snprintf(cand[2], sizeof cand[2], "%s/../mods", host_game_dir());
    snprintf(cand[3], sizeof cand[3], "%s/mods", rt_save_dir());

    const char *dir = pick_dir(cand, 4);
    if (!dir) {
        DBG_INFOF("mods: no mods directory found (checked %s, %s/../mods, %s/mods)",
                  cand[1], cand[1], cand[3]);
        g_mods_ready = 1;
        return;
    }

    int n = mod_loader_init(dir, &host);
    if (n > 0) {
        mod_loader_start_all();
        DBG_INFOF("mods: %d plugin(s) active, %d overlay(s)", n, mod_overlay_count());
    } else {
        DBG_INFOF("mods: nothing to load in %s", dir);
    }
    g_mods_ready = 1;
}

/* optional teardown, called by hosts that own the main loop */
void mod_shutdown(void) {
    if (!g_mods_ready) return;
    mod_loader_shutdown();
    dbg_mem_report();
    dbg_shutdown();
    g_mods_ready = 0;
}
