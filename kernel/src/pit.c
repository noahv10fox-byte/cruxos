#include "pit.h"
#include "serial.h"
#include "pic.h"
#include "task.h"

static volatile uint64_t ticks = 0;
static uint32_t hz_value = 100;
static int dbg_count = 0;
static int dbg_ready = 0;

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }

void pit_init(uint32_t hz) {
    hz_value = hz ? hz : 100;
    uint32_t divisor = 1193182 / hz_value;
    if (divisor == 0) divisor = 1;
    outb(0x43, 0x34);
    outb(0x40, (uint8_t)(divisor & 0xFF));
    outb(0x40, (uint8_t)((divisor >> 8) & 0xFF));
    serial_puts("pit_init: divisor=");
    char tmp[12]; int ti=0; uint32_t v=divisor; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0';
    for(int a=0,b=ti-1;a<b;a++,b--){char c=tmp[a];tmp[a]=tmp[b];tmp[b]=c;}
    serial_puts(tmp); serial_puts(" IMR1=");
    uint8_t m=inb(0x21); char h[3]; h[0]=(m>>4)<10?'0'+(m>>4):'a'+(m>>4)-10; h[1]=(m&0xF)<10?'0'+(m&0xF):'a'+(m&0xF)-10; h[2]='\0'; serial_puts(h);
    serial_puts(" IMR2=");
    m=inb(0xA1); h[0]=(m>>4)<10?'0'+(m>>4):'a'+(m>>4)-10; h[1]=(m&0xF)<10?'0'+(m&0xF):'a'+(m&0xF)-10; serial_puts(h);
    serial_puts("\n");
    dbg_ready = 1;
}

uint64_t pit_ticks(void) {
    if (dbg_ready && dbg_count < 4) {
        dbg_count++;
        uint8_t m1=inb(0x21), m2=inb(0xA1);
        serial_puts("pit_ticks: IMR1=");
        char h[3]; h[0]=(m1>>4)<10?'0'+(m1>>4):'a'+(m1>>4)-10; h[1]=(m1&0xF)<10?'0'+(m1&0xF):'a'+(m1&0xF)-10; h[2]='\0'; serial_puts(h);
        serial_puts(" IMR2="); h[0]=(m2>>4)<10?'0'+(m2>>4):'a'+(m2>>4)-10; h[1]=(m2&0xF)<10?'0'+(m2&0xF):'a'+(m2&0xF)-10; serial_puts(h);
        uint64_t flags=0; __asm__ volatile("pushfq; popq %0":"=r"(flags));
        serial_puts(" IF="); serial_puts((flags&0x200)?"1":"0");
        serial_puts(" ticks="); 
        char t[20]; int i=0; uint64_t x=ticks; if(x==0)t[i++]='0'; while(x>0){t[i++]='0'+(x%10);x/=10;} t[i]='\0'; for(int a=0,b=i-1;a<b;a++,b--){char c=t[a];t[a]=t[b];t[b]=c;} serial_puts(t);
        serial_puts("\n");
    }
    return ticks;
}

void pit_on_tick(void) {
    ticks++;
    scheduler_tick();
    pic_eoi(0);
}
