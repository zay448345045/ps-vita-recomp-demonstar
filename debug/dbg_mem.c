/* dbg_mem.c - guarded allocator used by the mod loader and the tools.
 *
 * Every block carries a sentinel header (magic + size + tag). Overwriting the
 * magic, or freeing twice, is reported with file/line of the detection point and
 * the offending tag. dbg_mem_report() prints the blocks still outstanding so a
 * mod that forgets to free its assets shows up immediately. */
#include "dbg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DBG_MEM_MAGIC 0x4453424d4b313031ull  /* "DSBMK101" */
#define DBG_MEM_FREED 0x4453424d4b444544ull  /* "DSBMK DED" */

typedef struct dbg_block {
    uint64_t magic;
    size_t   size;
    const char *tag;
    int      line;
    struct dbg_block *prev, *next;
} dbg_block_t;

static dbg_block_t *g_head = NULL;
static size_t g_inuse = 0;
static size_t g_blocks = 0;

size_t dbg_mem_inuse(void) { return g_inuse; }
size_t dbg_mem_blocks(void) { return g_blocks; }

static void link_block(dbg_block_t *b) {
    b->prev = NULL;
    b->next = g_head;
    if (g_head) g_head->prev = b;
    g_head = b;
    g_inuse += b->size;
    g_blocks++;
}

static void unlink_block(dbg_block_t *b) {
    if (b->prev) b->prev->next = b->next;
    else g_head = b->next;
    if (b->next) b->next->prev = b->prev;
    g_inuse -= b->size;
    if (g_blocks) g_blocks--;
}

static dbg_block_t *block_of(void *p) {
    return p ? (dbg_block_t *)((char *)p - sizeof(dbg_block_t)) : NULL;
}

void *dbg_malloc(size_t n, const char *tag) {
    dbg_block_t *b = (dbg_block_t *)malloc(sizeof(dbg_block_t) + n);
    if (!b) {
        DBG_ERRORF("dbg_malloc(%zu, %s) failed", n, tag ? tag : "?");
        return NULL;
    }
    b->magic = DBG_MEM_MAGIC;
    b->size = n;
    b->tag = tag ? tag : "untagged";
    b->line = __LINE__;
    link_block(b);
    return (char *)b + sizeof(dbg_block_t);
}

void *dbg_calloc(size_t n, size_t sz, const char *tag) {
    size_t total = n * sz;
    void *p = dbg_malloc(total, tag);
    if (p) memset(p, 0, total);
    return p;
}

void *dbg_realloc(void *p, size_t n, const char *tag) {
    if (!p) return dbg_malloc(n, tag);
    dbg_block_t *b = block_of(p);
    if (!b || b->magic != DBG_MEM_MAGIC) {
        DBG_ERRORF("dbg_realloc of an unknown pointer %p (tag %s)", p, tag ? tag : "?");
        return NULL;
    }
    dbg_block_t *nb = (dbg_block_t *)realloc(b, sizeof(dbg_block_t) + n);
    if (!nb) {
        DBG_ERRORF("dbg_realloc(%zu, %s) failed", n, tag ? tag : "?");
        return NULL;
    }
    if (nb != b) {
        unlink_block(b);
        nb->prev = nb->next = NULL;
        link_block(nb);
    } else {
        g_inuse += n - nb->size;
    }
    nb->size = n;
    if (tag) nb->tag = tag;
    return (char *)nb + sizeof(dbg_block_t);
}

void dbg_free(void *p) {
    if (!p) return;
    dbg_block_t *b = block_of(p);
    if (!b || (b->magic != DBG_MEM_MAGIC && b->magic != DBG_MEM_FREED)) {
        DBG_ERRORF("dbg_free of an unknown pointer %p (double free or heap corruption)", p);
        return;
    }
    if (b->magic == DBG_MEM_FREED) {
        DBG_ERRORF("dbg_free: double free of %p (tag %s)", p, b->tag ? b->tag : "?");
        return;
    }
    b->magic = DBG_MEM_FREED;
    unlink_block(b);
    free(b);
}

void dbg_mem_report(void) {
    DBG_INFOF("dbg_mem: %zu block(s) in use, %zu byte(s)", g_blocks, g_inuse);
    int shown = 0;
    for (dbg_block_t *b = g_head; b && shown < 32; b = b->next, shown++)
        DBG_INFOF("  live block %p size=%zu tag=%s", (void *)((char *)b + sizeof(dbg_block_t)),
                  b->size, b->tag ? b->tag : "?");
    if (shown == 32 && g_blocks > 32)
        DBG_INFOF("  ... %zu more", g_blocks - 32);
}
