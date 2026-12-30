/* mod_internal.h - loader/overlay/hook entry points used by the runtime glue. */
#ifndef DS_MOD_INTERNAL_H
#define DS_MOD_INTERNAL_H

#include "mod_api.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOD_MAX_OVERLAYS 16
#define MOD_MAX_HOOKS    64
#define MOD_MAX_MODS     32

/* loader */
int  mod_loader_init(const char *mods_dir, const ds_mod_host_t *host);
void mod_loader_start_all(void);
void mod_loader_shutdown(void);
int  mod_loader_count(void);
const char *mod_loader_path(int index);

/* asset overlay */
int         mod_overlay_add(const char *dir);
int         mod_overlay_count(void);
const char *mod_resolve_path(const char *name, char *out, int cap);

/* hook table */
void *mod_hook_install(const char *name, void *fn);
void *mod_hook_lookup(const char *name);

/* frame callbacks */
int mod_frame_callback_add(void (*fn)(uint64_t));

#ifdef __cplusplus
}
#endif
#endif
