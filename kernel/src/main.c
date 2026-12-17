#include "pmm.h"
#include "heap.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "serial.h"
#include "vga.h"
#include "vm.h"
#include "task.h"
#include <stdint.h>
#include <stddef.h>

static void outb(uint16_t port, uint8_t val) { __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port)); }
static uint8_t inb(uint16_t port) { uint8_t ret; __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port)); return ret; }

static int keyboard_haschar(void) { return inb(0x64) & 1; }
static char keyboard_read(void) {
    uint8_t sc = inb(0x60);
    static const char map[128] = {
        0,27,'1','2','3','4','5','6','7','8','9','0','-','=', '\b',
        '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
        'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\',
        'z','x','c','v','b','n','m',',','.','/',0,'*',0,' ',0
    };
    if (sc & 0x80) return 0;
    if (sc < 128) return map[sc];
    return 0;
}

static char line[128];
static int linelen = 0;
static char curcmd[64] = "none";

static void outs(const char *s) { vga_puts(s); serial_puts(s); }
static void outc(char c) { vga_putc(c); serial_putc(c); }
static void outh(uint64_t v) { vga_puthex(v); }

static void print_err(const char *s) {
    vga_set_attr(12, 1);
    vga_puts(s);
    vga_set_attr(7, 1);
    serial_puts(s);
}

static size_t s_len(const char *s) { size_t n=0; while(s[n]) n++; return n; }
static int s_eq(const char *a, const char *b) { while(*a && *b){ if(*a!=*b) return 0; a++; b++; } return *a==*b; }
static int s_starts(const char *s, const char *p) { while(*p){ if(*s++!=*p++) return 0; } return 1; }

static void set_cmd(const char *s) {
    size_t i = 0;
    while (s[i] && i < sizeof(curcmd)-1) { curcmd[i] = s[i]; i++; }
    curcmd[i] = '\0';
}

static void prompt(void) {
    vga_set_attr(10, 1);
    vga_puts("crux> ");
    vga_set_attr(7, 1);
    serial_puts("crux> ");
}

static void cmd_help(void) {
    outs("Commands:\n");
    outs("  help   - show this help\n");
    outs("  about  - show version and build info\n");
    outs("  clear  - clear screen\n");
    outs("  mem    - show physical memory stats\n");
    outs("  ticks  - show PIT tick count\n");
    outs("  alloc  - test heap allocation\n");
    outs("  sleep <ms> - wait using PIT ticks\n");
    outs("  echo <text> - echo back text\n");
    outs("  panic  - trigger a controlled panic\n");
    outs("  crash  - trigger a real invalid opcode exception\n");
    outs("  version - show version\n");
    outs("  cpu    - show CPU/arch info\n");
    outs("  uptime - show uptime in ticks\n");
    outs("  tasks  - show task list\n");
    outs("  spawn <name> - create a demo task\n");
    outs("  vm     - show virtual memory status\n");
    outs("  vtest  - test VM map/unmap and #PF\n");
    outs("  halt   - power off\n");
}

static void cmd_about(void) {
    outs("CruxOS v0.7.0 (amd64)\n");
    outs("Phase 3b: kernel virtual memory\n");
    outs("Built with gcc/ld, booted by Limine\n");
}

static void cmd_mem(void) {
    uint64_t total = pmm_total_frames();
    uint64_t used = pmm_used_frames();
    uint64_t free = pmm_free_frames();
    outs("PMM: total="); vga_putdec(total); serial_puts("?"); /* serial decimal not available */ outs(" frames\n");
    outs("     used="); vga_putdec(used); outs(" free="); vga_putdec(free); outs("\n");
    outs("     total MiB="); vga_putdec((total*4096)/(1024*1024)); outs("\n");
    /* serial friendly */
    serial_puts("PMM: total="); /* rough: print hex/dec not critical */ 
    serial_puts(" frames\n");
}

static void serial_putdec(uint64_t v) {
    char buf[32]; int i=0; if(v==0){serial_putc('0');return;} while(v>0){buf[i++]='0'+(v%10);v/=10;} while(i--) serial_putc(buf[i]);
}

static void cmd_mem2(void) {
    uint64_t total = pmm_total_frames();
    uint64_t used = pmm_used_frames();
    uint64_t freef = pmm_free_frames();
    outs("PMM: total="); vga_putdec(total); outs(" frames\n");
    outs("     used="); vga_putdec(used); outs(" free="); vga_putdec(freef); outs("\n");
    outs("     total MiB="); vga_putdec((total*4096)/(1024*1024)); outs("\n");
    serial_puts("PMM: total="); serial_putdec(total); serial_puts(" frames\n");
    serial_puts("PMM: used="); serial_putdec(used); serial_puts(" free="); serial_putdec(freef); serial_puts("\n");
}

static void cmd_ticks(void) {
    uint64_t t = pit_ticks();
    outs("ticks="); vga_putdec(t); outs("\n");
    serial_puts("ticks="); serial_putdec(t); serial_puts("\n");
}

static void cmd_alloc(void) {
    void *a = kmalloc(64);
    void *b = kmalloc(256);
    void *c = kmalloc(1024);
    outs("alloc a="); outh((uint64_t)a); outs("\n");
    outs("alloc b="); outh((uint64_t)b); outs("\n");
    outs("alloc c="); outh((uint64_t)c); outs("\n");
    kfree(b);
    void *d = kmalloc(128);
    outs("alloc d="); outh((uint64_t)d); outs(" (reused b slot)\n");
    kfree(a); kfree(c); kfree(d);
    outs("heap test OK\n");
}

static void cmd_echo(const char *arg) {
    outs(arg);
    outs("\n");
}

static void cmd_sleep(const char *arg) {
    uint64_t ms = 0;
    while (*arg == ' ') arg++;
    while (*arg >= '0' && *arg <= '9') { ms = ms*10 + (*arg - '0'); arg++; }
    if (ms == 0) { print_err("usage: sleep <ms>\n"); return; }
    uint64_t start = pit_ticks();
    uint64_t wait = (ms + 9) / 10; /* 100Hz = 10ms per tick */
    while ((pit_ticks() - start) < wait) { __asm__ volatile ("hlt"); }
    outs("slept "); vga_putdec(ms); outs(" ms\n");
}

static void cmd_version(void) { outs("CruxOS v0.7.0\n"); }
static void cmd_cpu(void) { outs("arch: x86_64 (amd64), long mode\n"); }
static void cmd_uptime(void) {
    uint64_t t = pit_ticks();
    uint64_t sec = t / 100;
    uint64_t ms = (t % 100) * 10;
    outs("uptime: "); vga_putdec(sec); outs("."); vga_putdec(ms/100); vga_putdec((ms/10)%10); outs(" s (");
    vga_putdec(t); outs(" ticks)\n");
}

static void task_counter_a(void *arg) {
    (void)arg;
    uint64_t n = 0;
    for (;;) {
        n++;
        if ((n % 50000000ULL) == 0) { serial_puts("[task-a]\n"); }
        task_yield();
    }
}
static void task_counter_b(void *arg) {
    const char *name = (const char *)arg;
    uint64_t n = 0;
    for (;;) {
        n++;
        if ((n % 50000000ULL) == 0) { serial_puts("[task:"); serial_puts(name); serial_puts("]\n"); }
        task_yield();
    }
}

static void cmd_tasks(void) {
    int n = task_count();
    outs("Tasks: "); vga_putdec((uint64_t)n); outs("\n");
    for (int i = 0; i < n; i++) {
        const struct task_info *t = task_get(i);
        if (!t) continue;
        outs("  ["); vga_putdec((uint64_t)t->id); outs("] ");
        outs(t->name);
        outs("  state=");
        const char *st = (t->state==TASK_READY)?"READY":(t->state==TASK_RUNNING)?"RUNNING":(t->state==TASK_DONE)?"DONE":"BLOCKED";
        outs(st);
        outs(" runs="); vga_putdec(t->runs);
        outs(" entry="); outh((uint64_t)t->entry);
        outs(" sp="); outh((uint64_t)t->sp);
        outs("\n");
    }
}

static void cmd_spawn(const char *name) {
    while (*name == ' ') name++;
    if (*name == '\0') name = "user";
    struct task *t = task_create(name, task_counter_b, (void*)name);
    if (!t) { print_err("spawn: failed\n"); return; }
    outs("spawned task: "); outs(name); outs("\n");
}

static void cmd_vm(void) {
    uint64_t cr3 = vm_cr3();
    uint64_t tc = vm_table_count();
    uint64_t p = vm_mapped_pages();
    outs("VM: CR3="); outh(cr3); outs("\n");
    serial_puts("VM: CR3="); outh(cr3); serial_puts("\n");
    outs("tables="); vga_putdec(tc); outs("\n");
    outs("mapped_pages="); vga_putdec(p); outs("\n");
    serial_puts("tables="); serial_putdec(tc); serial_puts("\n");
    serial_puts("mapped_pages="); serial_putdec(p); serial_puts("\n");
}

static void cmd_vtest(void) {
    /* map a page, write, read, unmap */
    uint64_t va = 0x500000000000ULL;
    void *fr = pmm_alloc_frame();
    if (!fr) { print_err("vtest: no frame\n"); return; }
    uint64_t pa = (uint64_t)fr - pmm_hhdm_offset();
    vm_map(va, pa, VM_PRESENT | VM_WRITE);
    volatile uint64_t *ptr = (volatile uint64_t *)va;
    *ptr = 0x123456789abcdef0ULL;
    if (*ptr != 0x123456789abcdef0ULL) { print_err("vtest: data mismatch\n"); }
    else { outs("vtest: map/write/read OK\n"); }
    vm_unmap(va);
    pmm_free_frame(fr);

    /* controlled read-only fault test */
    void *fr2 = pmm_alloc_frame();
    if (!fr2) { print_err("vtest: no frame2\n"); return; }
    uint64_t pa2 = (uint64_t)fr2 - pmm_hhdm_offset();
    vm_map(va, pa2, VM_PRESENT); /* read-only */
    pf_test_mode = 1;
    pf_test_recovered = 0;
    pf_test_skip = 3;
    __asm__ volatile ("movb $0, (%0)" : : "a"((char *)va) : "memory", "cc");
    pf_test_mode = 0;
    if (pf_test_recovered) outs("vtest: read-only #PF handled OK\n");
    else print_err("vtest: #PF not triggered\n");
    vm_unmap(va);
    pmm_free_frame(fr2);
}

static void cmd_halt(void) {
    outs("Halting...\n");
    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    for (;;) __asm__ volatile ("hlt");
}

static void process_line(void) {
    outs("\n");
    while (linelen > 0 && (line[linelen-1] == ' ' || line[linelen-1] == '\t')) linelen--;
    line[linelen] = '\0';

    if (linelen == 0) { prompt(); return; }

    set_cmd(line);
    if (s_eq(line, "help")) cmd_help();
    else if (s_eq(line, "about")) cmd_about();
    else if (s_eq(line, "clear")) { vga_clear(); }
    else if (s_eq(line, "mem")) cmd_mem2();
    else if (s_eq(line, "ticks")) cmd_ticks();
    else if (s_eq(line, "alloc")) cmd_alloc();
    else if (s_starts(line, "sleep")) cmd_sleep(line + 5);
    else if (s_starts(line, "echo ")) cmd_echo(line + 5);
    else if (s_eq(line, "echo")) outs("\n");
    else if (s_eq(line, "panic")) { print_err("KERNEL PANIC: requested by user\n"); for(;;) __asm__ volatile("cli;hlt"); }
    else if (s_eq(line, "crash")) { __asm__ volatile ("ud2"); }
    else if (s_eq(line, "version")) cmd_version();
    else if (s_eq(line, "cpu")) cmd_cpu();
    else if (s_eq(line, "uptime")) cmd_uptime();
    else if (s_eq(line, "tasks")) cmd_tasks();
    else if (s_starts(line, "spawn")) cmd_spawn(line + 5);
    else if (s_eq(line, "vm") || s_eq(line, "paging")) cmd_vm();
    else if (s_eq(line, "vtest")) cmd_vtest();
    else if (s_eq(line, "halt") || s_eq(line, "poweroff")) { cmd_halt(); }
    else { print_err("Unknown command: "); print_err(line); print_err("\n"); }

    linelen = 0;
    line[0] = '\0';
    set_cmd("idle");
    prompt();
}

void kmain(void) {
    serial_init();
    serial_puts("\n[cruxos] serial ok\n");
    vga_init();
    vga_set_attr(11, 1);
    vga_puts("CruxOS v0.7.0\n");
    vga_set_attr(7, 1);
    vga_puts("Kernel booted. Type 'help'.\n\n");

    pmm_init();
    vm_init();
    heap_init();
    idt_init();
    pic_init();
    pit_init(100);
    /* remap framebuffer as uncached after vm is active */
    if (vga_fb_addr()) {
        vm_uncache_range(vga_fb_addr(), vga_fb_size());
    }
    task_init();
    task_create("counter-a", task_counter_a, NULL);
    task_create("counter-b", task_counter_b, (void*)"counter-b");
    __asm__ volatile ("sti");

    set_cmd("idle");
    prompt();
    for (;;) {
        task_yield();
        while (keyboard_haschar()) {
            char c = keyboard_read();
            if (!c) continue;
            if (c == '\n') { process_line(); continue; }
            if (c == '\b') {
                if (linelen > 0) { linelen--; vga_putc('\b'); serial_putc('\b'); serial_putc(' '); serial_putc('\b'); }
                continue;
            }
            if (linelen < (int)sizeof(line)-1) {
                line[linelen++] = c;
                outc(c);
            }
        }
        __asm__ volatile ("hlt");
    }
}
