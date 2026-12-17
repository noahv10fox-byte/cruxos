#include "vfs.h"
#include "telemetry.h"
#include "task.h"
#include "heap.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define VFS_MAX_FILE 4096
#define VFS_MAX_TOTAL (64 * 1024)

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
    if (!path || !root_node) return 0;
    char buf[512];
    size_t i = 0;
    while (path[i] && i < 511) { buf[i] = path[i]; i++; }
    buf[i] = '\0';
    struct vfs_node *cur = root_node;
    char *p = buf;
    while (*p == '/') p++;
    if (*p == '\0') return root_node;
    char comp[32];
    size_t ci = 0;
    for (;;) {
        if (*p == '/' || *p == '\0') {
            if (ci > 0) {
                comp[ci] = '\0';
                if (vstrcmp(comp, ".") == 0) {
                } else if (vstrcmp(comp, "..") == 0) {
                    if (cur->parent) cur = cur->parent;
                } else {
                    struct vfs_node *n = find_child(cur, comp);
                    if (!n) return 0;
                    cur = n;
                }
                ci = 0;
            }
            if (*p == '\0') break;
            p++;
        } else {
            if (ci < 31) comp[ci++] = *p;
            p++;
        }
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

int vfs_remove(const char *path) {
    if (!path || vstrcmp(path, "/") == 0) return -1;
    char parent_path[256], name[32];
    if (split_path(path, parent_path, name) != 0) return -1;
    struct vfs_node *p = vfs_resolve(parent_path);
    if (!p || p->type != 1) return -1;
    struct vfs_node **pp = &p->child;
    while (*pp) {
        if (vstrcmp((*pp)->name, name) == 0) {
            struct vfs_node *target = *pp;
            if (target->type == 1 && target->child) return -1;
            *pp = target->next;
            if (target->data) {
                kfree(target->data);
                if (target->cap <= vfs_used) vfs_used -= target->cap;
                else vfs_used = 0;
            }
            {
                uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
                telemetry_emit(EVT_FILE_REMOVE, 2, pid, 0, 0, 0, (const char*)name);
            }
            kfree(target);
            return 0;
        }
        pp = &(*pp)->next;
    }
    return -1;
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

int vfs_file_write(struct vfs_node *f, const void *buf, size_t len, size_t *pos) {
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
            kfree(f->data);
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

void vfs_init(void) {
    root_node = alloc_node();
    if (!root_node) return;
    vstrcpy(root_node->name, "/");
    root_node->type = 1;
    root_node->parent = 0;

    vfs_mkdir("/etc");

    vfs_create("/etc/motd");
    struct vfs_node *motd = vfs_resolve("/etc/motd");
    if (motd) {
        const char *m = "Welcome to CruxOS\n";
        size_t pos = 0;
        vfs_file_write(motd, m, vstrlen(m), &pos);
    }

    vfs_create("/etc/version");
    struct vfs_node *ver = vfs_resolve("/etc/version");
    if (ver) {
        const char *v = "0.11.0\n";
        size_t pos = 0;
        vfs_file_write(ver, v, vstrlen(v), &pos);
    }

    vfs_create("/hello.txt");
    struct vfs_node *hello = vfs_resolve("/hello.txt");
    if (hello) {
        const char *h = "Hello from ring 3\n";
        size_t pos = 0;
        vfs_file_write(hello, h, vstrlen(h), &pos);
    }
}
