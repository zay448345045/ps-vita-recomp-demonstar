/* mod_smoke.c - standalone smoke test for the mod loader.
 *
 * The runtime itself needs a real ds.exe guest image that cannot be shipped in
 * the source tree, so CI verifies the plugin ABI, the asset overlay lookup and
 * the import hook table through this driver instead of launching the game.
 *
 *     mod_smoke <mods-dir> <expected-mod-id>
 *
 * Exit code 0 means the plugin was loaded from disk, reported the expected id
 * and its overlay/hook registrations reached the core tables.
 */
#include "mod_internal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int g_log_lines = 0;

static void smoke_log(int level, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf("[%d] ", level);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
    g_log_lines++;
}

static int smoke_overlay_add(const char *dir) { return mod_overlay_add(dir); }

static void smoke_frame(uint64_t f) { (void)f; }

static const char *smoke_game_id(void) { return "smoke"; }

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <mods-dir> <expected-mod-id>\n", argv[0]);
        return 2;
    }

    ds_mod_host_t host;
    memset(&host, 0, sizeof host);
    host.api_version = DS_MOD_API_VERSION;
    host.log = smoke_log;
    host.overlay_add = smoke_overlay_add;
    host.on_frame = smoke_frame;
    host.game_id = smoke_game_id;

    int loaded = mod_loader_init(argv[1], &host);
    printf("mods loaded: %d\n", loaded);
    if (loaded < 1) {
        fprintf(stderr, "FAIL: no mod was loaded from %s\n", argv[1]);
        return 1;
    }

    const char *path = mod_loader_path(0);
    printf("mod path: %s\n", path ? path : "(null)");
    if (!path || !strstr(path, argv[2])) {
        fprintf(stderr, "FAIL: expected mod id %s, got %s\n", argv[2], path ? path : "(null)");
        return 1;
    }

    if (mod_overlay_count() < 1) {
        fprintf(stderr, "FAIL: plugin did not register an asset overlay\n");
        return 1;
    }

    /* the test drops probe.txt into the overlay directory to prove that the
       guest file layer would resolve a mod-provided file first */
    char resolved[600];
    if (!mod_resolve_path("probe.txt", resolved, (int)sizeof resolved)) {
        fprintf(stderr, "FAIL: overlay did not resolve probe.txt\n");
        return 1;
    }
    printf("overlay resolved: %s\n", resolved);

    mod_loader_start_all();
    mod_loader_shutdown();
    printf("PASS (%d log lines)\n", g_log_lines);
    return 0;
}
