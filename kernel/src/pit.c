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
    pic_clear_mask(0);
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    outb(0x43, 0x36); /* channel 0, lo/hi, mode 3 */
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    serial_puts("pit_init: divisor="); 
    { char b[16]; int i=0; uint32_t v=divisor; if(v==0)b[i++]='0'; while(v>0){b[i++]='0'+v%10;v/=10;} b[i]='\0'; for(int a=0,cc=i-1;a<cc;a++,cc--){char t=b[a];b[a]=b[cc];b[cc]=t;} serial_puts(b); }
    serial_puts(" IMR1="); put_hex8(inb(0x21)); serial_puts("\n");
    /* read PIC IRR/ISR */
    outb(0x20, 0x0A); serial_puts("pit_init: IRR="); put_hex8(inb(0x20)); serial_puts(" ISR="); outb(0x20, 0x0B); put_hex8(inb(0x20)); serial_puts("\n");
    /* read PIT count */
    outb(0x43, 0x00); /* latch count channel 0 */
    uint8_t lo = inb(0x40); uint8_t hi = inb(0x40);
    uint16_t cnt = lo | (hi<<8);
    serial_puts("pit_init: count="); 
    { char b[8]; int i=0; uint32_t v=cnt; if(v==0)b[i++]='0'; while(v>0){b[i++]='0'+v%10;v/=10;} b[i]='\0'; for(int a=0,cc=i-1;a<cc;a++,cc--){char t=b[a];b[a]=b[cc];b[cc]=t;} serial_puts(b); }
    serial_puts("\n");
}

uint64_t pit_ticks(void) { return ticks; }

static int _dbg=0;
void pit_on_tick(void) {
    ticks++;
    if (_dbg==0) { _dbg=1; serial_puts("PIT TICK #1\n"); }
    scheduler_tick();
    pic_eoi(0);
}
