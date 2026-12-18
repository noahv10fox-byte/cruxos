#include "vfs.h"
#include "serial.h"
#include "heap.h"
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

#define VFS_MAX_NODES 128
#define VFS_MAX_FILE (256 * 1024)
#define VFS_MAX_TOTAL (512 * 1024)

struct vfs_node {
    char name[64];
    char path[128];
    int used;
    int is_dir;
    uint8_t *data;
    size_t size;
    size_t cap;
};

static struct vfs_node nodes[VFS_MAX_NODES];
static size_t vfs_used = 0;
static char vfs_cwd[128] = "/";
static uint8_t stdio_buf[4096];

static struct vfs_node *vfs_find(const char *path);
static const char *vfs_norm(const char *path, char *out, size_t outsz);
static void vfs_ensure_parent_dirs(const char *path);

static size_t kstrnlen(const char *s, size_t maxn) {
    size_t n = 0;
    while (n < maxn && s[n]) n++;
    return n;
}

static void kstrcpy(char *dst, const char *src, size_t maxn) {
    size_t i = 0;
    if (maxn == 0) return;
    while (i + 1 < maxn && src[i]) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static int kstreq(const char *a, const char *b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

static const char *vfs_norm(const char *path, char *out, size_t outsz) {
    char tmp[256];
    size_t ti = 0;
    if (!path || !*path) path = vfs_cwd;
    if (path[0] != '/') {
        const char *c = vfs_cwd;
        while (*c && ti + 1 < sizeof(tmp)) tmp[ti++] = *c++;
        if (ti == 0 || tmp[ti - 1] != '/') tmp[ti++] = '/';
        while (*path && ti + 1 < sizeof(tmp)) tmp[ti++] = *path++;
    } else {
        while (*path && ti + 1 < sizeof(tmp)) tmp[ti++] = *path++;
    }
    tmp[ti] = 0;

    /* collapse . and .. */
    char *parts[64];
    int np = 0;
    char *p = tmp;
    if (*p == '/') p++;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        char *start = p;
        while (*p && *p != '/') p++;
        size_t len = (size_t)(p - start);
        if (len == 1 && start[0] == '.') continue;
        if (len == 2 && start[0] == '.' && start[1] == '.') {
            if (np > 0) np--;
            continue;
        }
        if (np < 64) { parts[np++] = start; start[len] = 0; }
    }
    size_t oi = 0;
    out[oi++] = '/';
    for (int i = 0; i < np; i++) {
        size_t len = kstrnlen(parts[i], 64);
        if (oi + len + 2 >= outsz) break;
        for (size_t j = 0; j < len; j++) out[oi++] = parts[i][j];
        if (i + 1 < np) out[oi++] = '/';
    }
    if (oi == 0) out[oi++] = '/';
    out[oi] = 0;
    return out;
}

static struct vfs_node *vfs_find(const char *path) {
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (nodes[i].used && kstreq(nodes[i].path, norm)) return &nodes[i];
    }
    return NULL;
}

static void vfs_mkdir_p(const char *path) {
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    char partial[128];
    size_t n = kstrnlen(norm, sizeof(norm));
    for (size_t i = 1; i <= n; i++) {
        if (norm[i] == '/' || norm[i] == 0) {
            size_t len = i;
            if (len >= sizeof(partial)) len = sizeof(partial) - 1;
            for (size_t j = 0; j < len; j++) partial[j] = norm[j];
            partial[len] = 0;
            if (partial[0] == 0) continue;
            if (!vfs_find(partial)) {
                for (int k = 0; k < VFS_MAX_NODES; k++) {
                    if (!nodes[k].used) {
                        nodes[k].used = 1;
                        nodes[k].is_dir = 1;
                        nodes[k].data = NULL;
                        nodes[k].size = 0;
                        nodes[k].cap = 0;
                        kstrcpy(nodes[k].path, partial, sizeof(nodes[k].path));
                        const char *slash = partial;
                        const char *p2 = partial;
                        while (*p2) { if (*p2 == '/') slash = p2 + 1; p2++; }
                        kstrcpy(nodes[k].name, slash, sizeof(nodes[k].name));
                        break;
                    }
                }
            }
        }
    }
}

static void vfs_ensure_parent_dirs(const char *path) {
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    char parent[128];
    kstrcpy(parent, norm, sizeof(parent));
    int last = -1;
    for (int i = 0; parent[i]; i++) if (parent[i] == '/') last = i;
    if (last <= 0) return;
    parent[last] = 0;
    vfs_mkdir_p(parent);
}

void vfs_init(void) {
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        nodes[i].used = 0;
        nodes[i].is_dir = 0;
        nodes[i].data = NULL;
        nodes[i].size = 0;
        nodes[i].cap = 0;
        nodes[i].name[0] = 0;
        nodes[i].path[0] = 0;
    }
    vfs_used = 0;
    kstrcpy(vfs_cwd, "/", sizeof(vfs_cwd));
    vfs_mkdir_p("/");
    vfs_mkdir_p("/dev");
    vfs_mkdir_p("/proc");
    vfs_mkdir_p("/home");
    vfs_mkdir_p("/tmp");
    vfs_mkdir_p("/bin");
    vfs_mkdir_p("/linux");
}

int vfs_create(const char *path, const uint8_t *data, size_t size) {
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    vfs_ensure_parent_dirs(path);
    struct vfs_node *n = vfs_find(norm);
    if (n) {
        if (n->data) { vfs_used -= n->size; }
        n->size = 0;
        n->cap = 0;
        if (n->data) { /* leak */ }
        n->data = NULL;
    } else {
        for (int i = 0; i < VFS_MAX_NODES; i++) {
            if (!nodes[i].used) { n = &nodes[i]; n->used = 1; n->is_dir = 0; kstrcpy(n->path, norm, sizeof(n->path)); const char *slash = norm; const char *p2 = norm; while (*p2) { if (*p2 == '/') slash = p2 + 1; p2++; } kstrcpy(n->name, slash, sizeof(n->name)); break; }
        }
    }
    if (!n) return -1;
    if (size > 0) {
        if (vfs_used + size > VFS_MAX_TOTAL) return -1;
        n->data = (uint8_t *)kmalloc(size);
        if (!n->data) return -1;
        for (size_t i = 0; i < size; i++) n->data[i] = data[i];
        n->size = size;
        n->cap = size;
        vfs_used += size;
    }
    return 0;
}

int vfs_read(const char *path, uint8_t *buf, size_t *size) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return -1;
    if (*size < n->size) return -1;
    for (size_t i = 0; i < n->size; i++) buf[i] = n->data[i];
    *size = n->size;
    return 0;
}

int vfs_write(const char *path, const uint8_t *data, size_t size, size_t *pos) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return -1;
    if (!n->data) {
        if (vfs_used + size > VFS_MAX_TOTAL) return -1;
        n->data = (uint8_t *)kmalloc(size > 4096 ? size : 4096);
        if (!n->data) return -1;
        n->cap = size > 4096 ? size : 4096;
        vfs_used += n->cap;
    }
    size_t new_end = *pos + size;
    if (new_end > VFS_MAX_FILE) {
        if (*pos >= VFS_MAX_FILE) return -1;
        size = VFS_MAX_FILE - *pos;
        new_end = *pos + size;
    }
    if (new_end > n->cap) {
        size_t newcap = n->cap ? n->cap * 2 : 4096;
        while (newcap < new_end) newcap *= 2;
        if (newcap > VFS_MAX_FILE) newcap = VFS_MAX_FILE;
        if (vfs_used + (newcap - n->cap) > VFS_MAX_TOTAL) return -1;
        uint8_t *nd = (uint8_t *)kmalloc(newcap);
        if (!nd) return -1;
        for (size_t i = 0; i < n->size; i++) nd[i] = n->data[i];
        n->data = nd;
        vfs_used += (newcap - n->cap);
        n->cap = newcap;
    }
    for (size_t i = 0; i < size; i++) n->data[*pos + i] = data[i];
    if (*pos + size > n->size) n->size = *pos + size;
    *pos += size;
    return (int)size;
}

int vfs_append(const char *path, const uint8_t *data, size_t size) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return -1;
    size_t pos = n->size;
    return vfs_write(path, data, size, &pos);
}

int vfs_ls(const char *path, char *buf, size_t bufsz) {
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    size_t off = 0;
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used) continue;
        if (kstrnlen(nodes[i].path, sizeof(nodes[i].path)) < kstrnlen(norm, sizeof(norm))) continue;
        if (strncmp(nodes[i].path, norm, kstrnlen(norm, sizeof(norm))) != 0) continue;
        const char *rest = nodes[i].path + kstrnlen(norm, sizeof(norm));
        if (*rest == '/') rest++;
        if (!*rest) continue;
        if (strchr(rest, '/')) continue;
        if (off + kstrnlen(nodes[i].name, sizeof(nodes[i].name)) + 2 >= bufsz) break;
        for (size_t j = 0; nodes[i].name[j]; j++) buf[off++] = nodes[i].name[j];
        buf[off++] = '\n';
    }
    buf[off] = 0;
    return 0;
}

int vfs_cat(const char *path, char *buf, size_t bufsz) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return -1;
    size_t sz = n->size < bufsz - 1 ? n->size : bufsz - 1;
    for (size_t i = 0; i < sz; i++) buf[i] = (char)n->data[i];
    buf[sz] = 0;
    return (int)sz;
}

int vfs_cd(const char *path) {
    struct vfs_node *n = vfs_find(path);
    if (!n || !n->is_dir) return -1;
    char norm[128];
    vfs_norm(path, norm, sizeof(norm));
    kstrcpy(vfs_cwd, norm, sizeof(vfs_cwd));
    return 0;
}

const char *vfs_getcwd(void) { return vfs_cwd; }

int vfs_mkdir(const char *path) {
    struct vfs_node *n = vfs_find(path);
    if (n) return -1;
    vfs_ensure_parent_dirs(path);
    for (int i = 0; i < VFS_MAX_NODES; i++) {
        if (!nodes[i].used) {
            nodes[i].used = 1;
            nodes[i].is_dir = 1;
            nodes[i].data = NULL;
            nodes[i].size = 0;
            nodes[i].cap = 0;
            char norm[128];
            vfs_norm(path, norm, sizeof(norm));
            kstrcpy(nodes[i].path, norm, sizeof(nodes[i].path));
            const char *slash = norm;
            const char *p2 = norm;
            while (*p2) { if (*p2 == '/') slash = p2 + 1; p2++; }
            kstrcpy(nodes[i].name, slash, sizeof(nodes[i].name));
            return 0;
        }
    }
    return -1;
}

int vfs_rm(const char *path) {
    struct vfs_node *n = vfs_find(path);
    if (!n) return -1;
    n->used = 0;
    if (n->data) { vfs_used -= n->cap; n->data = NULL; }
    n->size = 0; n->cap = 0;
    n->name[0] = 0; n->path[0] = 0;
    return 0;
}

int vfs_exists(const char *path) { return vfs_find(path) != NULL; }

size_t vfs_size(const char *path) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return 0;
    return n->size;
}

uint8_t *vfs_data(const char *path) {
    struct vfs_node *n = vfs_find(path);
    if (!n || n->is_dir) return NULL;
    return n->data;
}
