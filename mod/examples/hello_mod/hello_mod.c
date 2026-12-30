/* hello_mod - minimal reference plugin for the unified build.
 *
 * Demonstrates the three things most mods need: logging, an asset overlay and a
 * guest memory patch. Ship it next to the game as
 *     mods/hello_mod/hello_mod.so
 *     mods/hello_mod/mod.json
 *     mods/hello_mod/assets/<overridden file>
 */
#include "mod_api.h"

#include <stdio.h>
#include <string.h>

static const ds_mod_host_t *g_host;
static uint64_t g_frames;

static void on_frame(uint64_t frame_index) {
    g_frames = frame_index;
    if (frame_index % 600 == 0 && g_host)
        g_host->log(DS_LOG_DEBUG, "hello_mod: frame %llu game=%s",
                    (unsigned long long)frame_index,
                    g_host->game_id ? g_host->game_id() : "?");
}

static int mod_load(const ds_mod_host_t *host) {
    g_host = host;
    host->log(DS_LOG_INFO, "hello_mod: loaded (api %u)", host->api_version);

    /* 1) asset override: files in mods/hello_mod/assets shadow the game data */
    int rc = host->overlay_add("mods/hello_mod/assets");
    if (rc != 0)
        host->log(DS_LOG_DEBUG, "hello_mod: no asset overlay (%d), vanilla assets", rc);

    /* 2) per-frame callback for timing-sensitive patches */
    if (host->on_frame) host->on_frame(on_frame);

    /* 3) example guest memory patch: nop the first two bytes of guest address
     *    0x00401000 when the mod author knows what lives there. Kept commented
     *    out so the sample is safe to load on any build.
     *
     *    const unsigned char nop2[2] = { 0x90, 0x90 };
     *    host->mem_write(0x00401000u, nop2, 2);
     */
    return 0;
}

static int mod_start(void) {
    if (g_host) g_host->log(DS_LOG_INFO, "hello_mod: start");
    return 0;
}

static void mod_stop(void) {
    if (g_host) g_host->log(DS_LOG_INFO, "hello_mod: stop after %llu frames",
                            (unsigned long long)g_frames);
}

static const ds_mod_desc_t g_desc = {
    DS_MOD_API_VERSION,
    "hello_mod",
    "Hello Mod",
    "1.0.0",
    "demonstar-unified",
    "Reference mod: asset overlay + frame callback + guest memory patch",
    mod_load,
    mod_start,
    mod_stop,
    NULL
};

DS_MOD_EXPORT const ds_mod_desc_t *ds_mod_query(void) { return &g_desc; }
