#include "pit.h"
#include "pic.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static uint32_t hz_value = 100;

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }

void pit_init(uint32_t hz) {
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    if (divisor > 65535) divisor = 65535;
    outb(0x43, 0x36); /* channel 0, lo/hi, mode 3 */
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    pic_clear_mask(0);
}

uint64_t pit_ticks(void) { return ticks; }

void pit_on_tick(void) {
    ticks++;
    scheduler_tick();
    pic_eoi(0);
}

/* Software fallback used when hardware IRQ delivery is unavailable. */
void pit_tick_soft(void) {
    ticks++;
    scheduler_tick();
}
