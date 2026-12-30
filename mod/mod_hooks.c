/* mod_hooks.c - import hook table and frame callbacks.
 *
 * Hooks are keyed by the Win32 import name the recompiled code calls (for
 * example "TimeGetTime" or "DirectDrawCreate"). hook_install() replaces the shim
 * entry and returns the previous handler so mods can chain. Frame callbacks run
 * on the host present thread, which is where per-frame patches belong.
 */
#define _GNU_SOURCE
#include "mod_internal.h"

#include <stdio.h>
#include <string.h>

#include <string.h>

typedef struct {
    char  name[64];
    void *fn;
} hook_slot_t;

static hook_slot_t g_hooks[MOD_MAX_HOOKS];
static int         g_hook_n = 0;

static void (*g_frame[MOD_MAX_HOOKS])(uint64_t);
static int    g_frame_n = 0;

/* mod_hook_lookup(NULL) is used by mod_assets.c to avoid an unused warning path. */
void *mod_hook_lookup(const char *name) {
    if (!name) return NULL;
    for (int i = 0; i < g_hook_n; i++)
        if (!strcmp(g_hooks[i].name, name)) return g_hooks[i].fn;
    return NULL;
}

void *mod_hook_install(const char *name, void *fn) {
    if (!name || !*name) return NULL;
    for (int i = 0; i < g_hook_n; i++) {
        if (!strcmp(g_hooks[i].name, name)) {
            void *old = g_hooks[i].fn;
            g_hooks[i].fn = fn;
            return old;
        }
    }
    if (g_hook_n >= MOD_MAX_HOOKS) return NULL;
    snprintf(g_hooks[g_hook_n].name, sizeof g_hooks[0].name, "%s", name);
    g_hooks[g_hook_n].fn = fn;
    g_hook_n++;
    return NULL;
}

int mod_frame_callback_add(void (*fn)(uint64_t)) {
    if (!fn || g_frame_n >= MOD_MAX_HOOKS) return -1;
    g_frame[g_frame_n++] = fn;
    return 0;
}

/* invoked by the runtime once per presented frame */
void mod_frame_tick(uint64_t frame_index) {
    for (int i = 0; i < g_frame_n; i++)
        if (g_frame[i]) g_frame[i](frame_index);
}
