#include "pit.h"
#include "serial.h"
#include "pic.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static uint32_t hz_value = 100;

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }

void pit_init(uint32_t hz) {
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    outb(0x43, 0x34); /* channel 0, lo/hi, mode 2 */
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    pic_clear_mask(0);
}

uint64_t pit_ticks(void) { return ticks; }

void pit_on_tick(void) {
    ticks++;
    serial_puts("PIT_TICK\n");
    scheduler_tick();
    pic_eoi(0);
}
