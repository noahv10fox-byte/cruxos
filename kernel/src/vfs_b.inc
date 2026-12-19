#include "vfs.h"
#include "heap.h"
#include "pmm.h"
#include "serial.h"
#include "vga.h"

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
            kfree(target);
            return 0;
        }
        pp = &(*pp)->next;
    }
    return -1;
}

int vfs_file_read(struct vfs_node *f, void *buf, size_t len, size_t *pos) {
    if (!f || f->type != 0 || !f->data) return -1;
    if (*pos >= f->size) return 0;
    size_t avail = f->size - *pos;
    if (len > avail) len = avail;
    vmemcpy(buf, f->data + *pos, len);
    *pos += len;
    return (int)len;
}

int vfs_file_write(struct vfs_node *f, const void *buf, size_t len, size_t *pos) {
    if (!f || f->type != 0) return -1;
    size_t new_end = *pos + len;
    if (new_end > VFS_MAX_FILE) {
        if (*pos >= VFS_MAX_FILE) return -1;
        len = VFS_MAX_FILE - *pos;
        new_end = *pos + len;
    }
    if (!f->data) {
        size_t cap = len > 4096 ? len : 4096;
        if (cap > VFS_MAX_FILE) cap = VFS_MAX_FILE;
        if (vfs_used + cap > VFS_MAX_TOTAL) return -1;
        f->data = (char *)kmalloc(cap);
        if (!f->data) return -1;
        f->cap = cap;
        vfs_used += cap;
    }
    if (new_end > f->cap) {
        size_t newcap = f->cap ? f->cap * 2 : 4096;
        while (newcap < new_end) newcap *= 2;
        if (newcap > VFS_MAX_FILE) newcap = VFS_MAX_FILE;
        if (vfs_used + (newcap - f->cap) > VFS_MAX_TOTAL) return -1;
        char *nd = (char *)kmalloc(newcap);
        if (!nd) return -1;
        vmemcpy(nd, f->data, f->size);
        kfree(f->data);
        f->data = nd;
        vfs_used += (newcap - f->cap);
        f->cap = newcap;
    }
    vmemcpy(f->data + *pos, buf, len);
    if (*pos + len > f->size) f->size = *pos + len;
    *pos += len;
    return (int)len;
}

void vfs_init(void) {
    root_node = alloc_node();
    if (!root_node) return;
    root_node->type = 1;
    vstrcpy(root_node->name, "/");
    root_node->parent = 0;

    vfs_mkdir("/dev");
    vfs_mkdir("/proc");
    vfs_mkdir("/home");
    vfs_mkdir("/tmp");
    vfs_mkdir("/bin");
    vfs_mkdir("/linux");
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
        const char *v = "0.36.0\n";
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
