/* Placeholder game tables, used only when gen/ has not been generated yet.
 *
 * tools/recomp.py needs the original ds.exe to emit gen/ds1_code.c, gen/sm1_code.c
 * and gen/stubs.c. Without them the link would fail with undefined
 * ds1_funcs/ds1_imports/ds1_entry. This stub keeps the debug build linkable so a
 * test APK can be produced; at runtime game_main() stops with
 * "ds.exe not found in the game data folder" because no game data is bundled.
 */
#include "rt.h"

const guest_func_entry ds1_funcs[] = { { 0u, 0 } };
const guest_import_entry ds1_imports[] = { { 0u, 0, 0, 0 } };
const uint32_t ds1_entry = 0u;

const guest_func_entry sm1_funcs[] = { { 0u, 0 } };
const guest_import_entry sm1_imports[] = { { 0u, 0, 0, 0 } };
const uint32_t sm1_entry = 0u;
