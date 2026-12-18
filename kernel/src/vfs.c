#include "vfs.h"
#include "telemetry.h"
#include "task.h"
#include "heap.h"
#include "serial.h"
#include "pmm.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define VFS_MAX_FILE (256 * 1024)
#define VFS_MAX_TOTAL (512 * 1024)

struct vfs_node {
    char name[64];
    int type; /* 0 file, 1 dir */
    size_t size;
    size_t cap;
    char *data;
    struct vfs_node *parent;
    struct vfs_node *children[32];
    int nchildren;
};

static struct vfs_node root;
static size_t vfs_used = 0;

static void vmemcpy(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s;
    for (size_t i = 0; i < n; i++) dd[i] = ss[i];
}
static void vmemset(void *d, int v, size_t n) {
    uint8_t *dd = d;
    for (size_t i = 0; i < n; i++) dd[i] = (uint8_t)v;
}

void vfs_init(void) {
    vmemset(&root, 0, sizeof(root));
    root.type = 1;
    strcpy(root.name, "/");
}

static struct vfs_node *vfs_find_child(struct vfs_node *dir, const char *name) {
    for (int i = 0; i < dir->nchildren; i++) {
        if (strcmp(dir->children[i]->name, name) == 0) return dir->children[i];
    }
    return NULL;
}

struct vfs_node *vfs_resolve(const char *path) {
    if (!path || !*path) return &root;
    struct vfs_node *cur = &root;
    char buf[256];
    size_t bi = 0;
    for (size_t i = 0; ; i++) {
        char c = path[i];
        if (c == '/' || c == '\0') {
            if (bi > 0) {
                buf[bi] = '\0';
                struct vfs_node *ch = vfs_find_child(cur, buf);
                if (!ch) return NULL;
                cur = ch;
                bi = 0;
            }
            if (c == '\0') break;
        } else {
            if (bi < 255) buf[bi++] = c;
        }
    }
    return cur;
}

int vfs_mkdir(const char *path) {
    if (!path || !*path) return -1;
    char parent_path[256];
    char name[64];
    size_t len = strlen(path);
    if (len >= 256) return -1;
    strcpy(parent_path, path);
    char *slash = strrchr(parent_path, '/');
    if (!slash) return -1;
    if (slash == parent_path) {
        name[0] = '\0';
        strcpy(name, path + 1);
        parent_path[1] = '\0';
    } else {
        *slash = '\0';
        strcpy(name, slash + 1);
    }
    struct vfs_node *parent = vfs_resolve(parent_path[0] ? parent_path : "/");
    if (!parent || parent->type != 1) return -1;
    if (vfs_find_child(parent, name)) return -1;
    if (parent->nchildren >= 32) return -1;
    struct vfs_node *n = (struct vfs_node *)kmalloc(sizeof(struct vfs_node));
    if (!n) return -1;
    vmemset(n, 0, sizeof(*n));
    n->type = 1;
    strncpy(n->name, name, 63);
    n->parent = parent;
    parent->children[parent->nchildren++] = n;
    return 0;
}

int vfs_create(const char *path) {
    if (!path || !*path) return -1;
    char parent_path[256];
    char name[64];
    size_t len = strlen(path);
    if (len >= 256) return -1;
    strcpy(parent_path, path);
    char *slash = strrchr(parent_path, '/');
    if (!slash) return -1;
    if (slash == parent_path) {
        strcpy(name, path + 1);
        parent_path[1] = '\0';
    } else {
        *slash = '\0';
        strcpy(name, slash + 1);
    }
    struct vfs_node *parent = vfs_resolve(parent_path[0] ? parent_path : "/");
    if (!parent || parent->type != 1) return -1;
    if (vfs_find_child(parent, name)) return -1;
    if (parent->nchildren >= 32) return -1;
    struct vfs_node *n = (struct vfs_node *)kmalloc(sizeof(struct vfs_node));
    if (!n) return -1;
    vmemset(n, 0, sizeof(*n));
    n->type = 0;
    strncpy(n->name, name, 63);
    n->parent = parent;
    parent->children[parent->nchildren++] = n;
    return 0;
}

int vfs_file_read(struct vfs_node *f, void *buf, size_t len, size_t *pos) {
    if (!f || f->type != 0 || !buf || !pos) return -1;
    if (*pos >= f->size) return 0;
    size_t avail = f->size - *pos;
    size_t n = len < avail ? len : avail;
    vmemcpy(buf, f->data + *pos, n);
    *pos += n;
    return (int)n;
}

int vfs_file_write(struct vfs_node *f, const void *buf, size_t len, size_t len2, size_t *pos) {
    (void)len2;
    if (!f || f->type != 0 || !buf || !pos) return -1;
    if (len == 0) return 0;
    size_t new_end = *pos + len;
    if (new_end > VFS_MAX_FILE) {
        if (*pos >= VFS_MAX_FILE) return -1;
        len = VFS_MAX_FILE - *pos;
        new_end = *pos + len;
        if (len == 0) return -1;
    }
    if (new_end > f->cap) {
        size_t newcap = f->cap ? f->cap * 2 : 512;
        while (newcap < new_end) newcap *= 2;
        if (newcap > VFS_MAX_FILE) newcap = VFS_MAX_FILE;
        if (newcap < new_end) return -1;
        size_t delta = newcap - f->cap;
        if (vfs_used + delta > VFS_MAX_TOTAL) return -1;
        char *nd = (char *)kmalloc(newcap);
        if (!nd) return -1;
        if (f->data) {
            vmemcpy(nd, f->data, f->size);
            /* kfree old? leak ok for now */
        }
        f->data = nd;
        f->cap = newcap;
        vfs_used += delta;
    }
    vmemcpy(f->data + *pos, buf, len);
    *pos += len;
    if (*pos > f->size) f->size = *pos;
    return (int)len;
}

static void print_str(const char *s) { (void)s; }

void vfs_ls(const char *path, void (*cb)(const char *)) {
    struct vfs_node *n = vfs_resolve(path);
    if (!n || n->type != 1) return;
    for (int i = 0; i < n->nchildren; i++) {
        cb(n->children[i]->name);
    }
}

/* ... rest of vfs.c ... */
