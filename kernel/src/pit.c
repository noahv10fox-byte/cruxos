#include "pit.h"
#include "serial.h"
#include "pic.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static uint32_t hz_value = 100;

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }

static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }

void pit_init(uint32_t hz) {
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    /* Channel 0, lobyte/hibyte, mode 2 (rate generator), binary. */
    outb(0x43, 0x34);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));

    /* Ensure PIT channel 0 gate is enabled (bit 0). */
    uint8_t cmd61 = inb(0x61);
    if (!(cmd61 & 0x01)) {
        outb(0x61, (uint8_t)(cmd61 | 0x01));
    }
}

uint64_t pit_ticks(void) { return ticks; }

void pit_on_tick(void) {
    ticks++;
    scheduler_tick();
    pic_eoi(0);
}
