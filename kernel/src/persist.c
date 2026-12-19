#include "persist.h"
#include "ata.h"
#include "vfs.h"
#include "heap.h"
#include <stdint.h>
#include <stddef.h>

#define PERSIST_START_LBA 1
#define PERSIST_MAX_SECTORS 64
#define PERSIST_BUF_SIZE (PERSIST_MAX_SECTORS * 512)
#define PERSIST_MAGIC "CRUXPSV1"

static uint8_t *persist_buf = 0;
static size_t wpos = 0;
static int entry_count = 0;

static void pmemset(void *d, int v, size_t n) {
    uint8_t *p = d; for (size_t i = 0; i < n; i++) p[i] = (uint8_t)v;
}
static void pmemcpy(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s; for (size_t i = 0; i < n; i++) dd[i] = ss[i];
}
static int pmemcmp(const void *a, const void *b, size_t n) {
    const uint8_t *aa = a; const uint8_t *bb = b;
    for (size_t i = 0; i < n; i++) if (aa[i] != bb[i]) return (int)aa[i] - (int)bb[i];
    return 0;
}

static int write_u8(uint8_t v) {
    if (wpos + 1 > PERSIST_BUF_SIZE) return -1;
    persist_buf[wpos++] = v; return 0;
}
static int write_u16(uint16_t v) {
    if (wpos + 2 > PERSIST_BUF_SIZE) return -1;
    persist_buf[wpos++] = (uint8_t)(v & 0xFF);
    persist_buf[wpos++] = (uint8_t)((v >> 8) & 0xFF);
    return 0;
}
static int write_u32(uint32_t v) {
    if (wpos + 4 > PERSIST_BUF_SIZE) return -1;
    for (int i = 0; i < 4; i++) persist_buf[wpos++] = (uint8_t)((v >> (i * 8)) & 0xFF);
    return 0;
}
static int write_bytes(const void *p, size_t n) {
    if (wpos + n > PERSIST_BUF_SIZE) return -1;
    pmemcpy(persist_buf + wpos, p, n);
    wpos += n; return 0;
}

static int serialize_tree(struct vfs_node *n, const char *path) {
    if (!n) return 0;
    if (n != vfs_root()) {
        /* write entry */
        if (write_u8(n->type) != 0) return -1;
        size_t plen = 0; while (path[plen]) plen++;
        if (plen + 1 > 65535) return -1;
        if (write_u16((uint16_t)(plen + 1)) != 0) return -1;
        if (write_bytes(path, plen + 1) != 0) return -1;
        if (n->type == 0) {
            if (write_u32((uint32_t)n->size) != 0) return -1;
            if (n->size > 0 && n->data) {
                if (write_bytes(n->data, n->size) != 0) return -1;
            }
        } else {
            if (write_u32(0) != 0) return -1;
        }
        entry_count++;
    }
    /* recurse children */
    for (struct vfs_node *c = n->child; c; c = c->next) {
        char cpath[256];
        size_t i = 0;
        while (path[i] && i < 250) { cpath[i] = path[i]; i++; }
        if (i > 0 && cpath[i - 1] != '/') { cpath[i++] = '/'; }
        size_t j = 0;
        while (c->name[j] && i < 254) { cpath[i++] = c->name[j++]; }
        cpath[i] = 0;
        if (serialize_tree(c, cpath) != 0) return -1;
    }
    return 0;
}

int persist_save(void) {
    if (!ata_present()) return -1;
    if (!persist_buf) persist_buf = (uint8_t *)kmalloc(PERSIST_BUF_SIZE);
    if (!persist_buf) return -1;
    wpos = 0;
    entry_count = 0;
    pmemset(persist_buf, 0, PERSIST_BUF_SIZE);
    if (write_bytes(PERSIST_MAGIC, 8) != 0) return -1;
    size_t count_pos = wpos;
    if (write_u32(0) != 0) return -1;
    if (serialize_tree(vfs_root(), "/") != 0) return -1;
    /* patch count */
    uint32_t c = (uint32_t)entry_count;
    for (int i = 0; i < 4; i++) persist_buf[count_pos + i] = (uint8_t)((c >> (i * 8)) & 0xFF);
    /* pad */
    while (wpos < PERSIST_BUF_SIZE) persist_buf[wpos++] = 0;
    for (int s = 0; s < PERSIST_MAX_SECTORS; s++) {
        if (ata_write_sector(PERSIST_START_LBA + (uint32_t)s, persist_buf + (size_t)s * 512) != 0) return -1;
    }
    return 0;
}

/* ---- load ---- */
static size_t rpos = 0;
static uint8_t read_u8l(void) { uint8_t v = persist_buf[rpos]; rpos++; return v; }
static uint16_t read_u16l(void) { uint16_t v = (uint16_t)persist_buf[rpos] | ((uint16_t)persist_buf[rpos + 1] << 8); rpos += 2; return v; }
static uint32_t read_u32l(void) { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)persist_buf[rpos + i] << (i * 8); rpos += 4; return v; }

static void ensure_parents(const char *path) {
    int lastslash = -1;
    for (int i = 0; path[i]; i++) if (path[i] == '/') lastslash = i;
    if (lastslash <= 0) return;
    char cur[256]; cur[0] = '/'; cur[1] = 0;
    size_t idx = 1;
    while (idx < (size_t)lastslash) {
        size_t start = idx;
        while (idx < (size_t)lastslash && path[idx] != '/') idx++;
        if (idx == start) { idx++; continue; }
        size_t clen = idx - start;
        if (clen >= 32) break;
        char comp[32]; for (size_t k = 0; k < clen; k++) comp[k] = path[start + k]; comp[clen] = 0;
        size_t l = 0; while (cur[l]) l++;
        if (l > 1) cur[l++] = '/';
        for (size_t k = 0; k < clen && l < 254; k++) cur[l++] = comp[k];
        cur[l] = 0;
        if (vfs_resolve(cur) == 0) vfs_mkdir(cur);
        if (path[idx] == '/') idx++;
    }
}

int persist_load(void) {
    if (!ata_present()) return -1;
    if (!persist_buf) persist_buf = (uint8_t *)kmalloc(PERSIST_BUF_SIZE);
    if (!persist_buf) return -1;
    for (int s = 0; s < PERSIST_MAX_SECTORS; s++) {
        if (ata_read_sector(PERSIST_START_LBA + (uint32_t)s, persist_buf + (size_t)s * 512) != 0) return -1;
    }
    if (pmemcmp(persist_buf, PERSIST_MAGIC, 8) != 0) return -1;
    rpos = 8;
    uint32_t count = read_u32l();
    for (uint32_t i = 0; i < count; i++) {
        uint8_t type = read_u8l();
        uint16_t plen = read_u16l();
        if (plen == 0 || plen > 256) return -1;
        char path[256];
        pmemcpy(path, persist_buf + rpos, plen);
        path[255] = 0;
        rpos += plen;
        uint32_t size = read_u32l();
        if (type == 1) {
            ensure_parents(path);
            if (vfs_resolve(path) == 0) vfs_mkdir(path);
        } else {
            ensure_parents(path);
            if (vfs_resolve(path)) vfs_remove(path);
            if (vfs_create(path) != 0) return -1;
            struct vfs_node *f = vfs_resolve(path);
            if (!f) return -1;
            size_t pos = 0;
            if (size > 0) {
                if (size > PERSIST_BUF_SIZE - rpos) return -1;
                int wr = vfs_file_write(f, persist_buf + rpos, size, &pos);
                if (wr != (int)size) return -1;
            }
            rpos += size;
        }
    }
    return 0;
}
