#include "vfs.h"
#include "telemetry.h"
#include "task.h"
#include "heap.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define VFS_MAX_FILE (2 * 1024 * 1024)
#define VFS_MAX_TOTAL (4 * 1024 * 1024)

static struct vfs_node *root_node = 0;
static size_t vfs_used = 0;

static int vstrcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static size_t vstrlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static void vstrcpy(char *d, const char *s) { while ((*d++ = *s++)); }
static void *vmemset(void *d, int v, size_t n) { uint8_t *p = d; for (size_t i=0;i<n;i++) p[i]=(uint8_t)v; return d; }
static void *vmemcpy(void *d, const void *s, size_t n) { uint8_t *dd=d; const uint8_t *ss=s; for (size_t i=0;i<n;i++) dd[i]=ss[i]; return d; }

struct vfs_node *vfs_root(void) { return root_node; }

static struct vfs_node *alloc_node(void) {
    struct vfs_node *n = (struct vfs_node *)kmalloc(sizeof(*n));
    if (!n) return 0;
    vmemset(n, 0, sizeof(*n));
    return n;
}

static int split_path(const char *path, char *parent, char *name) {
    if (!path) return -1;
    size_t len = vstrlen(path);
    while (len > 1 && path[len-1] == '/') len--;
    if (len == 0) return -1;
    int last = -1;
    for (size_t i = 0; i < len; i++) if (path[i] == '/') last = (int)i;
    if (last < 0) {
        parent[0] = '/'; parent[1] = '\0';
        if (len >= 32) return -1;
        vmemcpy(name, path, len); name[len] = '\0';
    } else {
        if (last == 0) { parent[0] = '/'; parent[1] = '\0'; }
        else { vmemcpy(parent, path, last); parent[last] = '\0'; }
        size_t nlen = len - (size_t)last - 1;
        if (nlen == 0 || nlen >= 32) return -1;
        vmemcpy(name, path + last + 1, nlen); name[nlen] = '\0';
    }
    if (vstrcmp(name, ".") == 0 || vstrcmp(name, "..") == 0) return -1;
    for (size_t i = 0; name[i]; i++) {
        if (name[i] == '/' ) return -1;
    }
    return 0;
}

static struct vfs_node *find_child(struct vfs_node *dir, const char *name) {
    if (!dir || dir->type != 1) return 0;
    for (struct vfs_node *c = dir->child; c; c = c->next) {
        if (vstrcmp(c->name, name) == 0) return c;
    }
    return 0;
}

struct vfs_node *vfs_resolve(const char *path) {
    if (!path || path[0] != '/') return 0;
    struct vfs_node *cur = root_node;
    char tmp[256];
    vstrcpy(tmp, path);
    char *p = tmp;
    if (*p == '/') p++;
    while (*p) {
        char name[32];
        size_t ni = 0;
        while (*p && *p != '/' && ni < 31) name[ni++] = *p++;
        name[ni] = '\0';
        while (*p == '/') p++;
        if (ni == 0) continue;
        if (vstrcmp(name, ".") == 0) continue;
        if (vstrcmp(name, "..") == 0) return 0;
        struct vfs_node *child = find_child(cur, name);
        if (!child) return 0;
        cur = child;
    }
    return cur;
}

int vfs_mkdir(const char *path) {
    char parent_path[256], name[32];
    if (split_path(path, parent_path, name) != 0) return -1;
    struct vfs_node *p = vfs_resolve(parent_path);
    if (!p || p->type != 1) return -1;
    if (find_child(p, name)) return -1;
    struct vfs_node *n = alloc_node();
    if (!n) return -1;
    vstrcpy(n->name, name);
    n->type = 1;
    n->parent = p;
    n->next = p->child;
    p->child = n;
    return 0;
}

int vfs_create(const char *path) {
    char parent_path[256], name[32];
    if (split_path(path, parent_path, name) != 0) return -1;
    struct vfs_node *p = vfs_resolve(parent_path);
    if (!p || p->type != 1) return -1;
    if (find_child(p, name)) return -1;
    struct vfs_node *n = alloc_node();
    if (!n) return -1;
    vstrcpy(n->name, name);
    n->type = 0;
    n->parent = p;
    n->next = p->child;
    p->child = n;
    return 0;
}

struct vfs_node *vfs_ensure_file(const char *path) {
    struct vfs_node *n = vfs_resolve(path);
    if (n) {
        if (n->type != 0) return 0;
        return n;
    }
    if (vfs_create(path) != 0) return 0;
    return vfs_resolve(path);
}
