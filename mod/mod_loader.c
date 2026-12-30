/* mod_loader.c - discovers and loads plugins from the mods/ directory.
 *
 * Layout produced by the release pipeline:
 *     mods/<mod-id>/mod.json          (optional id, name, version, ...)
 *     mods/<mod-id>/<anything>.so     (the plugin, exports ds_mod_query)
 *     mods/<mod-id>/assets/...        (optional asset overrides)
 *
 * Mods are loaded in id order, all mod_load() calls happen first and only then
 * mod_start(), so cross-mod hooks can be installed before anything runs. Every
 * failure is logged and skipped: a broken mod must never take the game down.
 */
#define _GNU_SOURCE
#include "mod_internal.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <windows.h>
#define ds_dlopen(path)      ((void *)LoadLibraryA(path))
#define ds_dlsym(handle, sym) ((void *)GetProcAddress((HMODULE)(handle), (sym)))
#define ds_dlclose(handle)   FreeLibrary((HMODULE)(handle))
static const char *ds_dlerror(void) {
    static char buf[256];
    snprintf(buf, sizeof buf, "win32 error %lu", (unsigned long)GetLastError());
    return buf;
}
#elif !defined(__vita__)
#include <dlfcn.h>
#define ds_dlopen(path)       dlopen((path), RTLD_NOW | RTLD_LOCAL)
#define ds_dlsym(handle, sym) dlsym((handle), (sym))
#define ds_dlclose(handle)    dlclose(handle)
#define ds_dlerror()          dlerror()
#endif

typedef struct {
    char id[96];
    char lib[512];
    void *handle;
    const ds_mod_desc_t *desc;
} mod_slot_t;

static mod_slot_t   g_mods[MOD_MAX_MODS];
static int          g_mod_n = 0;
static ds_mod_host_t g_host;
static char         g_mods_dir[512];

int mod_loader_count(void) { return g_mod_n; }

const char *mod_loader_path(int index) {
    if (index < 0 || index >= g_mod_n) return NULL;
    return g_mods[index].lib;
}

/* ------------------------------------------------------------ tiny json --- */
static const char *skip_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static int json_get_str(const char *json, const char *key, char *out, size_t cap) {
    if (!json || !key || !out || cap == 0) return 0;
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p = skip_ws(p + strlen(pat));
    if (!p || *p != ':') return 0;
    p = skip_ws(p + 1);
    if (!p || *p != '"') return 0;
    p++;
    const char *end = strchr(p, '"');
    if (!end) return 0;
    size_t n = (size_t)(end - p);
    if (n >= cap) n = cap - 1;
    memcpy(out, p, n);
    out[n] = '\0';
    return 1;
}

static char *read_file(const char *path, long *size_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > 1 << 20) { fclose(f); return NULL; }
    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t got = fread(buf, 1, (size_t)n, f);
    buf[got] = '\0';
    fclose(f);
    if (size_out) *size_out = (long)got;
    return buf;
}

static int is_dir(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFDIR) != 0;
}

/* ------------------------------------------------------------- loading  --- */
static int find_plugin(const char *dir, char *out, size_t cap) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d)) != NULL) {
        const char *n = e->d_name;
        size_t len = strlen(n);
#if defined(__APPLE__)
        const char *ext = ".dylib";
#elif defined(_WIN32)
        const char *ext = ".dll";
#else
        const char *ext = ".so";
#endif
        size_t elen = strlen(ext);
        if (found || len <= elen) continue;
        if (strcmp(n + len - elen, ext) != 0) continue;
        snprintf(out, cap, "%s/%s", dir, n);
        found = 1;
    }
    closedir(d);
    return found;
}

static int load_one(const char *dir, const char *fallback_id) {
    char json_path[600];
    snprintf(json_path, sizeof json_path, "%s/mod.json", dir);

    char id[96] = "";
    char name[128] = "";
    char version[64] = "";
    char author[96] = "";
    long jsize = 0;
    char *json = read_file(json_path, &jsize);
    if (json) {
        if (!json_get_str(json, "id", id, sizeof id)) snprintf(id, sizeof id, "%s", fallback_id);
        json_get_str(json, "name", name, sizeof name);
        json_get_str(json, "version", version, sizeof version);
        json_get_str(json, "author", author, sizeof author);
        free(json);
    } else {
        snprintf(id, sizeof id, "%s", fallback_id);
    }

    char lib[512];
    if (!find_plugin(dir, lib, sizeof lib)) {
        g_host.log(DS_LOG_WARN, "mod %s: no plugin library in %s", id, dir);
        return -1;
    }

#if defined(__vita__)
    g_host.log(DS_LOG_WARN, "mod %s: dynamic loading is not supported on this platform", id);
    (void)lib;
    return -1;
#else
    void *h = ds_dlopen(lib);
    if (!h) {
        g_host.log(DS_LOG_ERROR, "mod %s: dlopen failed: %s", id, ds_dlerror());
        return -1;
    }
    ds_mod_query_fn query = (ds_mod_query_fn)ds_dlsym(h, DS_MOD_ENTRY_SYMBOL);
    if (!query) {
        g_host.log(DS_LOG_ERROR, "mod %s: missing entry point %s", id, DS_MOD_ENTRY_SYMBOL);
        ds_dlclose(h);
        return -1;
    }
    const ds_mod_desc_t *desc = query();
    if (!desc || desc->api_version != DS_MOD_API_VERSION) {
        g_host.log(DS_LOG_ERROR, "mod %s: ABI mismatch (plugin %u, runtime %u)", id,
                   desc ? desc->api_version : 0u, DS_MOD_API_VERSION);
        ds_dlclose(h);
        return -1;
    }

    if (g_mod_n >= MOD_MAX_MODS) {
        g_host.log(DS_LOG_ERROR, "mod %s: too many mods (limit %d)", id, MOD_MAX_MODS);
        ds_dlclose(h);
        return -1;
    }

    mod_slot_t *slot = &g_mods[g_mod_n];
    snprintf(slot->id, sizeof slot->id, "%s", desc->id ? desc->id : id);
    snprintf(slot->lib, sizeof slot->lib, "%s", lib);
    slot->handle = h;
    slot->desc = desc;

    if (desc->mod_load) {
        int rc = desc->mod_load(&g_host);
        if (rc != 0) {
            g_host.log(DS_LOG_ERROR, "mod %s: mod_load returned %d, disabling", slot->id, rc);
            ds_dlclose(h);
            return -1;
        }
    }
    g_host.log(DS_LOG_INFO, "mod loaded: %s %s (%s)%s%s", slot->id,
               version[0] ? version : (desc->version ? desc->version : "?"),
               name[0] ? name : (desc->name ? desc->name : "?"),
               author[0] ? " by " : "", author);
    g_mod_n++;
    return 0;
#endif
}

static int cmp_slot(const void *a, const void *b) {
    return strcmp(((const mod_slot_t *)a)->id, ((const mod_slot_t *)b)->id);
}

int mod_loader_init(const char *mods_dir, const ds_mod_host_t *host) {
    if (!host) return -1;
    memcpy(&g_host, host, sizeof g_host);
    if (!mods_dir || !*mods_dir) return -1;
    snprintf(g_mods_dir, sizeof g_mods_dir, "%s", mods_dir);

    if (!is_dir(g_mods_dir)) {
        g_host.log(DS_LOG_INFO, "mods: directory %s does not exist, running vanilla", g_mods_dir);
        return 0;
    }

    DIR *d = opendir(g_mods_dir);
    if (!d) {
        g_host.log(DS_LOG_WARN, "mods: cannot open %s", g_mods_dir);
        return -1;
    }

    /* two passes: collect ids first so alphabetical order is stable on every fs */
    char dirs[MOD_MAX_MODS][512];
    char ids[MOD_MAX_MODS][96];
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < MOD_MAX_MODS) {
        if (e->d_name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof full, "%s/%s", g_mods_dir, e->d_name);
        if (!is_dir(full)) continue;
        snprintf(dirs[n], sizeof dirs[0], "%s", full);
        snprintf(ids[n], sizeof ids[0], "%s", e->d_name);
        n++;
    }
    closedir(d);

    /* insertion sort on ids, keeping dirs aligned */
    for (int i = 1; i < n; i++) {
        char kd[512], ki[96];
        snprintf(kd, sizeof kd, "%s", dirs[i]);
        snprintf(ki, sizeof ki, "%s", ids[i]);
        int j = i - 1;
        while (j >= 0 && strcmp(ids[j], ki) > 0) {
            snprintf(dirs[j + 1], sizeof dirs[0], "%s", dirs[j]);
            snprintf(ids[j + 1], sizeof ids[0], "%s", ids[j]);
            j--;
        }
        snprintf(dirs[j + 1], sizeof dirs[0], "%s", kd);
        snprintf(ids[j + 1], sizeof ids[0], "%s", ki);
    }

    for (int i = 0; i < n; i++) load_one(dirs[i], ids[i]);

    /* keep the slot array sorted by final id for deterministic shutdown order */
    if (g_mod_n > 1) qsort(g_mods, (size_t)g_mod_n, sizeof g_mods[0], cmp_slot);

    g_host.log(DS_LOG_INFO, "mods: %d plugin(s) active from %s", g_mod_n, g_mods_dir);
    return g_mod_n;
}

void mod_loader_start_all(void) {
    for (int i = 0; i < g_mod_n; i++) {
        const ds_mod_desc_t *d = g_mods[i].desc;
        if (d && d->mod_start) {
            int rc = d->mod_start();
            if (rc != 0)
                g_host.log(DS_LOG_WARN, "mod %s: mod_start returned %d", g_mods[i].id, rc);
        }
    }
}

void mod_loader_shutdown(void) {
    for (int i = g_mod_n - 1; i >= 0; i--) {
        const ds_mod_desc_t *d = g_mods[i].desc;
        if (d && d->mod_stop) d->mod_stop();
        if (d && d->mod_unload) d->mod_unload();
#if !defined(__vita__)
        if (g_mods[i].handle) ds_dlclose(g_mods[i].handle);
#endif
        g_mods[i].handle = NULL;
        g_mods[i].desc = NULL;
    }
    if (g_mod_n) g_host.log(DS_LOG_INFO, "mods: %d plugin(s) unloaded", g_mod_n);
    g_mod_n = 0;
}
