#ifndef TASK_H
#define TASK_H
#include <stdint.h>
#include <stddef.h>

typedef enum {
    TASK_READY = 0,
    TASK_RUNNING,
    TASK_BLOCKED,
    TASK_ZOMBIE
} task_state_t;

typedef void (*task_fn_t)(void *);

typedef struct task {
    /* context: offsets used by context_switch.S */
    uint64_t rsp;      /* 0x00 */
    uint64_t rip;      /* 0x08 */
    uint64_t rbx;      /* 0x10 */
    uint64_t rbp;      /* 0x18 */
    uint64_t r12;      /* 0x20 */
    uint64_t r13;      /* 0x28 */
    uint64_t r14;      /* 0x30 */
    uint64_t r15;      /* 0x38 */
    uint64_t rflags;   /* 0x40 */

    uint64_t id;
    char name[32];
    task_state_t state;
    uint32_t pad0;
    uint64_t ticks_used;
    uint64_t quantum;
    uint64_t wake_tick;
    task_fn_t fn;
    void *arg;
    void *stack_base;
    uint64_t stack_size;
    uint8_t priority;
    uint64_t cr3;
    struct task *next;
} task_t;

void task_init(void);
task_t *task_create(const char *name, task_fn_t fn, void *arg, uint64_t quantum, uint8_t priority);
void task_exit(void);
void yield(void);
void scheduler_tick(void);
task_t *task_current(void);
task_t *task_list_head(void);
const char *task_state_name(task_state_t s);
int task_count(void);
void task_spawn_demo(const char *name);

#endif
