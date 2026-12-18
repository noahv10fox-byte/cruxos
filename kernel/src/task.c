#include "task.h"
#include "telemetry.h"
#include "pmm.h"
#include "serial.h"
#include "pit.h"
#include <stdint.h>
#include <stddef.h>

extern void context_switch(task_t *old, task_t *new);
extern void task_trampoline(void);

#define MAX_TASKS 16
#define DEFAULT_QUANTUM 10
#define STACK_FRAMES 4 /* 16 KiB */

static task_t tasks[MAX_TASKS];
static int task_used[MAX_TASKS];
static task_t *current = 0;
static task_t *ready_head = 0;
static uint64_t next_id = 1;
static int scheduler_ready = 0;
static int need_resched = 0;
static int in_scheduler = 0;

static void *alloc_stack(uint64_t *out_size) {
    uint64_t frames = STACK_FRAMES;
    void *p = pmm_alloc_contiguous(frames);
    if (!p) return 0;
    *out_size = frames * 4096ULL;
    return p;
}

static task_t *alloc_task_slot(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        if (!task_used[i]) {
            task_used[i] = 1;
            uint8_t *b = (uint8_t *)&tasks[i];
            for (size_t j = 0; j < sizeof(task_t); j++) b[j] = 0;
            return &tasks[i];
        }
    }
    return 0;
}

static void task_list_append(task_t *t) {
    t->next = 0;
    if (!ready_head) { ready_head = t; return; }
    task_t *p = ready_head;
    while (p->next) p = p->next;
    p->next = t;
}

__attribute__((unused)) static void task_list_remove(task_t *t) {
    if (!ready_head) return;
    if (ready_head == t) { ready_head = t->next; t->next = 0; return; }
    task_t *p = ready_head;
    while (p && p->next != t) p = p->next;
    if (p && p->next == t) { p->next = t->next; t->next = 0; }
}

task_t *task_current(void) { return current; }
task_t *task_list_head(void) { return ready_head; }
int task_count(void) {
    int n = 0;
    for (int i = 0; i < MAX_TASKS; i++) if (task_used[i]) n++;
    return n;
}

const char *task_state_name(task_state_t s) {
    switch (s) {
        case TASK_READY: return "READY";
        case TASK_RUNNING: return "RUNNING";
        case TASK_BLOCKED: return "BLOCKED";
        case TASK_ZOMBIE: return "ZOMBIE";
        default: return "?";
    }
}

static void idle_task(void *arg) {
    (void)arg;
    for (;;) {
        yield();
        __asm__ volatile ("pause");
    }
}

static volatile uint64_t counter_a = 0;
static volatile uint64_t counter_b = 0;

static void task_counter_a(void *arg) {
    (void)arg;
    for (;;) {
        counter_a++;
        for (volatile int i = 0; i < 200000; i++) { __asm__ volatile("pause"); }
        yield();
    }
}

static void task_counter_b(void *arg) {
    (void)arg;
    uint64_t last = 0;
    for (;;) {
        counter_b++;
        uint64_t t = pit_ticks();
        if (t - last >= 200) {
            last = t;
            serial_puts("[task:b] ticks=");
            char tmp[32]; int ti=0; uint64_t v=t; if(v==0) tmp[ti++]='0';
            while(v>0){ tmp[ti++]='0'+(v%10); v/=10; } tmp[ti]='\0';
            for(int a=0,b=ti-1;a<b;a++,b--){ char c=tmp[a]; tmp[a]=tmp[b]; tmp[b]=c; }
            serial_puts(tmp);
            serial_puts(" count=");
            ti=0; v=counter_b; if(v==0) tmp[ti++]='0';
            while(v>0){ tmp[ti++]='0'+(v%10); v/=10; } tmp[ti]='\0';
            for(int a=0,b=ti-1;a<b;a++,b--){ char c=tmp[a]; tmp[a]=tmp[b]; tmp[b]=c; }
            serial_puts(tmp);
            serial_puts("\n");
        }
        for (volatile int i = 0; i < 100000; i++) { __asm__ volatile("pause"); }
        yield();
    }
}

void task_init(void) {
    for (int i = 0; i < MAX_TASKS; i++) task_used[i] = 0;
    ready_head = 0;
    next_id = 1;
    scheduler_ready = 0;
    need_resched = 0;
    in_scheduler = 0;

    task_t *boot = alloc_task_slot();
    boot->id = next_id++;
    const char *bn = "shell";
    int i=0; for(; bn[i] && i<31; i++) boot->name[i]=bn[i]; boot->name[i]='\0';
    boot->state = TASK_RUNNING;
    boot->quantum = DEFAULT_QUANTUM;
    boot->priority = 3;
    boot->cr3 = 0;
    boot->rflags = 0x202;
    boot->fn = 0;
    boot->stack_base = 0;
    boot->stack_size = 0;
    boot->next = 0;
    current = boot;
    ready_head = boot;
    boot->next = 0;

    task_create("idle", idle_task, 0, 5, 1);
    task_create("counter-a", task_counter_a, 0, 5, 5);
    task_create("counter-b", task_counter_b, 0, 10, 5);

    scheduler_ready = 1;
}

static void schedule_internal(int preempt) {
    if (!scheduler_ready || in_scheduler) return;
    in_scheduler = 1;

    task_t *picked = 0;
    uint8_t best_prio = 0;
    for (task_t *cand = ready_head; cand; cand = cand->next) {
        if (cand == current) continue;
        if (!(cand->state == TASK_READY || cand->state == TASK_RUNNING)) continue;
        if (!picked || cand->priority > best_prio) {
            picked = cand;
            best_prio = cand->priority;
        }
    }
    if (!picked) { in_scheduler = 0; return; }
    if (picked == current) { in_scheduler = 0; return; }
    if (preempt && picked->priority < current->priority) { in_scheduler = 0; return; }

    task_t *prev = current;
    if (prev && prev->state == TASK_RUNNING) prev->state = TASK_READY;
    picked->state = TASK_RUNNING;
    current = picked;
    in_scheduler = 0;

    if (picked->cr3 && picked->cr3 != 0) {
        extern void vm_set_cr3(uint64_t);
        uint64_t cur = 0;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(cur));
        if (cur != picked->cr3) vm_set_cr3(picked->cr3);
    } else {
        extern uint64_t vm_kernel_cr3(void);
        uint64_t kcr3 = vm_kernel_cr3();
        uint64_t cur = 0;
        __asm__ volatile ("mov %%cr3, %0" : "=r"(cur));
        if (kcr3 && cur != kcr3) vm_set_cr3(kcr3);
    }
    context_switch(prev, picked);
}

void yield(void) {
    if (!scheduler_ready) return;
    __asm__ volatile ("cli");
    need_resched = 0;
    schedule_internal(0);
    __asm__ volatile ("sti");
}

void scheduler_tick(void) {
    if (!scheduler_ready) return;
    if (!current) return;
    current->ticks_used++;
    if (current->quantum > 0) current->quantum--;
    need_resched = 1;
    if (current->quantum == 0) {
        current->quantum = 10;
        schedule_internal(1);
    }
}

task_t *task_create(const char *name, task_fn_t fn, void *arg, uint64_t quantum, uint8_t priority) {
    task_t *t = alloc_task_slot();
    if (!t) return 0;
    t->id = next_id++;
    int i=0; for(; name && name[i] && i<31; i++) t->name[i]=name[i]; t->name[i]='\0';
    t->state = TASK_READY;
    t->ticks_used = 0;
    t->quantum = quantum ? quantum : DEFAULT_QUANTUM;
    t->wake_tick = 0;
    t->fn = fn;
    t->arg = arg;
    t->stack_size = 0;
    t->priority = priority ? priority : 5;
    t->cr3 = 0;
    t->rflags = 0x202;
    t->stack_base = alloc_stack(&t->stack_size);
    if (!t->stack_base) { task_used[(int)(t - tasks)] = 0; return 0; }
    extern uint64_t vm_create_address_space(void);
    t->cr3 = vm_create_address_space();

    uint64_t top = (uint64_t)t->stack_base + t->stack_size;
    top &= ~0xFULL;

    t->rsp = top;
    t->rip = (uint64_t)task_trampoline;
    t->rbx = 0;
    t->rbp = 0;
    t->r12 = (uint64_t)t;
    t->r13 = (uint64_t)fn;
    t->r14 = 0;
    t->r15 = 0;

    task_list_append(t);
    telemetry_emit(EVT_TASK_CREATE, 1, (uint32_t)t->id, 0, 0, 0, t->name);
    return t;
}

void task_exit(void) {
    __asm__ volatile ("cli");
    if (current) {
        current->state = TASK_ZOMBIE;
        serial_puts("[task] exit: ");
        serial_puts(current->name);
        serial_puts("\n");
        telemetry_emit(EVT_TASK_EXIT, 1, (uint32_t)current->id, 0, 0, 0, current->name);
    }
    task_t *prev = current;
    task_t *picked = 0;
    for (task_t *cand = ready_head; cand; cand = cand->next) {
        if (cand != prev && (cand->state == TASK_READY || cand->state == TASK_RUNNING)) { picked = cand; break; }
    }
    if (!picked) {
        for(;;) __asm__ volatile("hlt");
    }
    picked->state = TASK_RUNNING;
    current = picked;
    in_scheduler = 0;
    __asm__ volatile ("sti");
    context_switch(prev, picked);
    for(;;) __asm__ volatile("hlt");
}

void task_spawn_demo(const char *name) {
    if (!name || !name[0]) name = "user";
    task_create(name, task_counter_a, 0, 5, 5);
}
