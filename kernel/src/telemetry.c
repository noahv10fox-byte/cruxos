#include "telemetry.h"
#include "serial.h"
#include "pit.h"
#include "task.h"
#include "vfs.h"
#include <stdint.h>
#include <stddef.h>

#define TELEM_CAP 256

static struct telemetry_event ring[TELEM_CAP];
static uint64_t head = 0;
static uint64_t count = 0;
static uint64_t seq_counter = 0;
static uint16_t current_level = 2;

static void copy_str(char *dst, const char *src, size_t n) {
    size_t i = 0;
    if (src) {
        while (i < n - 1 && src[i]) { dst[i] = src[i]; i++; }
    }
    dst[i] = '\0';
}

void telemetry_init(void) {
    for (int i = 0; i < TELEM_CAP; i++) {
        ring[i].seq = 0;
        ring[i].tick = 0;
        ring[i].type = 0;
        ring[i].level = 0;
        ring[i].pid = 0;
        ring[i].a0 = 0; ring[i].a1 = 0; ring[i].a2 = 0;
        ring[i].data[0] = '\0';
    }
    head = 0;
    count = 0;
    seq_counter = 0;
    current_level = 2;
    telemetry_emit(EVT_BOOT, 1, 0, 0, 0, 0, "boot");
}

void telemetry_set_level(uint16_t level) {
    if (level > 3) level = 3;
    current_level = level;
}

uint16_t telemetry_get_level(void) { return current_level; }

void telemetry_emit(uint16_t type, uint16_t level, uint32_t pid,
                    int64_t a0, int64_t a1, int64_t a2, const char *data) {
    if (level > current_level) return;
    uint64_t flags = 0;
    __asm__ volatile ("pushfq; pop %0" : "=r"(flags));
    __asm__ volatile ("cli");
    struct telemetry_event *e = &ring[head % TELEM_CAP];
    e->seq = ++seq_counter;
    e->tick = pit_ticks();
    e->type = type;
    e->level = level;
    e->pid = pid;
    e->a0 = a0; e->a1 = a1; e->a2 = a2;
    copy_str(e->data, data, EVT_DATA_LEN);
    head++;
    if (count < TELEM_CAP) count++;
    if (flags & (1ULL << 9)) __asm__ volatile ("sti");
}

uint64_t telemetry_count(void) { return count; }

const struct telemetry_event *telemetry_get(uint64_t index_from_oldest) {
    if (index_from_oldest >= count) return 0;
    uint64_t start = (head >= count) ? (head - count) : 0;
    uint64_t idx = (start + index_from_oldest) % TELEM_CAP;
    return &ring[idx];
}

const char *telemetry_type_name(uint16_t type) {
    switch (type) {
        case EVT_BOOT: return "BOOT";
        case EVT_CMD: return "CMD";
        case EVT_TASK_CREATE: return "TASK_CREATE";
        case EVT_TASK_EXIT: return "TASK_EXIT";
        case EVT_TASK_DEAD: return "TASK_DEAD";
        case EVT_SYSCALL: return "SYSCALL";
        case EVT_FILE_OPEN: return "FILE_OPEN";
        case EVT_FILE_READ: return "FILE_READ";
        case EVT_FILE_WRITE: return "FILE_WRITE";
        case EVT_FILE_REMOVE: return "FILE_REMOVE";
        case EVT_NET_RX: return "NET_RX";
        case EVT_NET_TX: return "NET_TX";
        case EVT_NET_ARP: return "NET_ARP";
        case EVT_NET_PING: return "NET_PING";
        case EVT_NET_UDP: return "NET_UDP";
        default: return "UNKNOWN";
    }
}

/* --- save to ramfs --- */
static char dump_buf[65536];

static void append_char(char *buf, size_t *pos, size_t cap, char c) {
    if (*pos + 1 < cap) { buf[*pos] = c; (*pos)++; }
}

static void append_str(char *buf, size_t *pos, size_t cap, const char *s) {
    if (!s) return;
    while (*s) append_char(buf, pos, cap, *s++);
}

static void append_uint(char *buf, size_t *pos, size_t cap, uint64_t v) {
    char tmp[32]; int ti = 0;
    if (v == 0) tmp[ti++] = '0';
    else { while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; } }
    tmp[ti] = '\0';
    /* reverse */
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char c = tmp[a]; tmp[a] = tmp[b]; tmp[b] = c; }
    append_str(buf, pos, cap, tmp);
}

static void append_int(char *buf, size_t *pos, size_t cap, int64_t v) {
    if (v < 0) { append_char(buf, pos, cap, '-'); v = -v; }
    append_uint(buf, pos, cap, (uint64_t)v);
}

int telemetry_save(const char *path) {
    if (!path) return -1;
    size_t pos = 0;
    append_str(dump_buf, &pos, sizeof(dump_buf), "# CruxOS telemetry dump\n");
    uint64_t n = telemetry_count();
    for (uint64_t i = 0; i < n; i++) {
        const struct telemetry_event *e = telemetry_get(i);
        if (!e) break;
        append_str(dump_buf, &pos, sizeof(dump_buf), "seq=");
        append_uint(dump_buf, &pos, sizeof(dump_buf), e->seq);
        append_str(dump_buf, &pos, sizeof(dump_buf), " tick=");
        append_uint(dump_buf, &pos, sizeof(dump_buf), e->tick);
        append_str(dump_buf, &pos, sizeof(dump_buf), " type=");
        append_str(dump_buf, &pos, sizeof(dump_buf), telemetry_type_name(e->type));
        append_str(dump_buf, &pos, sizeof(dump_buf), " pid=");
        append_uint(dump_buf, &pos, sizeof(dump_buf), e->pid);
        append_str(dump_buf, &pos, sizeof(dump_buf), " lvl=");
        append_uint(dump_buf, &pos, sizeof(dump_buf), e->level);
        append_str(dump_buf, &pos, sizeof(dump_buf), " a0=");
        append_int(dump_buf, &pos, sizeof(dump_buf), e->a0);
        append_str(dump_buf, &pos, sizeof(dump_buf), " a1=");
        append_int(dump_buf, &pos, sizeof(dump_buf), e->a1);
        append_str(dump_buf, &pos, sizeof(dump_buf), " a2=");
        append_int(dump_buf, &pos, sizeof(dump_buf), e->a2);
        append_str(dump_buf, &pos, sizeof(dump_buf), " data=");
        append_str(dump_buf, &pos, sizeof(dump_buf), e->data);
        append_char(dump_buf, &pos, sizeof(dump_buf), '\n');
    }
    dump_buf[pos] = '\0';

    /* ensure parent directory exists */
    size_t plen = 0; while (path[plen]) plen++;
    int last_slash = -1;
    for (size_t i = 0; i < plen; i++) if (path[i] == '/') last_slash = (int)i;
    if (last_slash > 0) {
        char parent[256];
        if (last_slash < 255) {
            for (int i = 0; i < last_slash; i++) parent[i] = path[i];
            parent[last_slash] = '\0';
            vfs_mkdir(parent);
        }
    }

    struct vfs_node *node = vfs_ensure_file(path);
    if (!node) return -1;
    /* truncate */
    node->size = 0;
    size_t wpos = 0;
    int r = vfs_file_write(node, dump_buf, pos, &wpos);
    if (r < 0) return -1;
    return 0;
}
