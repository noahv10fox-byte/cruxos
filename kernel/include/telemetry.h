#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    EVT_BOOT = 1,
    EVT_CMD,
    EVT_TASK_CREATE,
    EVT_TASK_EXIT,
    EVT_TASK_DEAD,
    EVT_SYSCALL,
    EVT_FILE_OPEN,
    EVT_FILE_READ,
    EVT_FILE_WRITE,
    EVT_FILE_REMOVE,
    EVT_NET_RX,
    EVT_NET_TX,
    EVT_NET_ARP,
    EVT_NET_PING,
    EVT_NET_UDP
} evt_type_t;

#define EVT_DATA_LEN 48

struct telemetry_event {
    uint64_t seq;
    uint64_t tick;
    uint16_t type;
    uint16_t level;
    uint32_t pid;
    int64_t a0;
    int64_t a1;
    int64_t a2;
    char data[EVT_DATA_LEN];
};

void telemetry_init(void);
void telemetry_emit(uint16_t type, uint16_t level, uint32_t pid,
                    int64_t a0, int64_t a1, int64_t a2, const char *data);
void telemetry_set_level(uint16_t level);
uint16_t telemetry_get_level(void);
uint64_t telemetry_count(void);
const struct telemetry_event *telemetry_get(uint64_t index_from_oldest);
const char *telemetry_type_name(uint16_t type);
int telemetry_save(const char *path);

#endif
