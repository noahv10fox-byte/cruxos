#ifndef VFS_H
#define VFS_H
#include <stdint.h>
#include <stddef.h>

struct vfs_node {
    char name[32];
    uint8_t type; /* 0 = file, 1 = dir */
    struct vfs_node *parent;
    struct vfs_node *child;  /* first child (dir) */
    struct vfs_node *next;   /* sibling */
    char *data;
    size_t size;
    size_t cap;
};

void vfs_init(void);
struct vfs_node *vfs_root(void);
struct vfs_node *vfs_resolve(const char *path);

int vfs_mkdir(const char *path);
int vfs_create(const char *path);   /* regular file */
int vfs_remove(const char *path);

int vfs_file_read(struct vfs_node *f, void *buf, size_t len, size_t *pos);
int vfs_file_write(struct vfs_node *f, const void *buf, size_t len, size_t *pos);

struct vfs_node *vfs_ensure_file(const char *path);

#endif
