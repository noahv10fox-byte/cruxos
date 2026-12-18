#include "pit.h"
#include "serial.h"
#include "pic.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static uint32_t hz_value = 100;

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }

static void put_hex8(uint8_t m){ char h[4]; h[0]=(m>>4)<10?'0'+(m>>4):'a'+(m>>4)-10; h[1]=(m&0xF)<10?'0'+(m&0xF):'a'+(m&0xF)-10; h[2]='\0'; serial_puts(h); }

void pit_init(uint32_t hz) {
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    if (divisor > 65535) divisor = 65535;
    outb(0x43, 0x34);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    pic_clear_mask(0);
    outb(0x20, 0x0A);
    serial_puts("pit_init: IRR="); put_hex8(inb(0x20));
    outb(0x20, 0x0B);
    serial_puts(" ISR="); put_hex8(inb(0x20));
    serial_puts(" IMR="); put_hex8(inb(0x21));
    serial_puts("\n");
}

uint64_t pit_ticks(void) { return ticks; }

void pit_on_tick(void) {
    ticks++;
    if (ticks == 1) serial_puts("PIT TICK #1\n");
    scheduler_tick();
    pic_eoi(0);
}
