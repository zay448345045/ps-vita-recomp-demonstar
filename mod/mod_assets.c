/* mod_assets.c - asset overlay used by the guest file layer.
 *
 * The Win32 shim resolves every guest path through map_path() in core/kernel32.c,
 * which calls mod_resolve_path() (a strong definition here, weak in the core) so a
 * mod can replace any game file simply by shipping it under
 * mods/<id>/assets/<same file name>. Overlays are searched newest-first, so the
 * last mod loaded wins, and the original game data folder is the final fallback.
 */
#define _GNU_SOURCE
#include "mod_internal.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static char g_overlay[MOD_MAX_OVERLAYS][512];
static int  g_overlay_n = 0;

static int is_dir(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFDIR) != 0;
}

static int is_file(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFREG) != 0;
}

int mod_overlay_add(const char *dir) {
    if (!dir || !*dir) return -1;
    if (g_overlay_n >= MOD_MAX_OVERLAYS) return -2;
    if (!is_dir(dir)) return -3;
    snprintf(g_overlay[g_overlay_n], sizeof g_overlay[0], "%s", dir);
    g_overlay_n++;
    return 0;
}

int mod_overlay_count(void) { return g_overlay_n; }

/* Called from map_path(): return out when an overlay owns `name`. */
const char *mod_resolve_path(const char *name, char *out, int cap) {
    if (!name || !out || cap <= 0) return NULL;
    for (int i = g_overlay_n - 1; i >= 0; i--) {
        char cand[768];
        snprintf(cand, sizeof cand, "%s/%s", g_overlay[i], name);
        if (is_file(cand)) {
            snprintf(out, (size_t)cap, "%s", cand);
            return out;
        }
        /* nested "newstuff" style folders inside the overlay */
        snprintf(cand, sizeof cand, "%s/newstuff/%s", g_overlay[i], name);
        if (is_file(cand)) {
            snprintf(out, (size_t)cap, "%s", cand);
            return out;
        }
    }
    return NULL;
}
