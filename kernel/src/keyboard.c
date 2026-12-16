#include "keyboard.h"
#include <stdint.h>
#define PIC1 0x20
#define PIC2 0xA0
#define PIC1_DATA 0x21
#define PIC2_DATA 0xA1
static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }
struct idt_entry { uint16_t off_lo; uint16_t sel; uint8_t ist; uint8_t flags; uint16_t off_mid; uint32_t off_hi; uint32_t zero; } __attribute__((packed));
struct idt_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));
static struct idt_entry idt[256];
static struct idt_ptr idtp;
static void idt_set(int n, void (*h)(void), uint8_t flags) {
    uint64_t a = (uint64_t)h;
    idt[n].off_lo = a & 0xFFFF; idt[n].sel = 0x08; idt[n].ist = 0;
    idt[n].flags = flags; idt[n].off_mid = (a >> 16) & 0xFFFF;
    idt[n].off_hi = (a >> 32) & 0xFFFFFFFF; idt[n].zero = 0;
}
static void idt_load(void) { idtp.limit = sizeof(idt)-1; idtp.base = (uint64_t)idt; __asm__ volatile ("lidt %0" : : "m"(idtp)); }
#define BUF 256
static volatile unsigned char kbuf[BUF];
static volatile int khead = 0, ktail = 0;
static void push(int c) { int n = (khead+1)%BUF; if (n != ktail) { kbuf[khead]=(unsigned char)c; khead=n; } }
int keyboard_has_char(void) { return khead != ktail; }
int keyboard_getc(void) { if (khead==ktail) return 0; int c=kbuf[ktail]; ktail=(ktail+1)%BUF; return c; }
static const char unshifted[128] = {
 0, 0x1B,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
 'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
 'a','s','d','f','g','h','j','k','l',';','\'',96,0,'\\',
 'z','x','c','v','b','n','m',',','.','/',0,0,0,' ',0,
};
static const char shifted[128] = {
 0, 0x1B,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
 'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
 'A','S','D','F','G','H','J','K','L',':','"',126,0,'|',
 'Z','X','C','V','B','N','M','<','>','?',0,0,0,' ',0,
};
static int left_shift=0, right_shift=0, extended=0;
__attribute__((interrupt))
void keyboard_irq_handler(struct { uint64_t rip,cs,rflags,rsp,ss; } *frame) {
    (void)frame;
    uint8_t sc = inb(0x60);
    if (sc == 0xE0) { extended = 1; outb(PIC1,0x20); return; }
    int release = sc & 0x80; sc &= 0x7F;
    if (extended) {
        extended = 0;
        if (!release) {
            int c = 0;
            switch (sc) {
                case 0x48: c = KEY_UP; break;
                case 0x50: c = KEY_DOWN; break;
                case 0x4B: c = KEY_LEFT; break;
                case 0x4D: c = KEY_RIGHT; break;
                case 0x1C: c = KEY_ENTER; break;
                default: c = 0; break;
            }
            if (c) push(c);
        }
        outb(PIC1,0x20); return;
    }
    if (sc == 0x2A) { left_shift = !release; outb(PIC1,0x20); return; }
    if (sc == 0x36) { right_shift = !release; outb(PIC1,0x20); return; }
    if (!release) {
        int sh = left_shift || right_shift;
        int c = sh ? shifted[sc] : unshifted[sc];
        if (c) push(c);
    }
    outb(PIC1,0x20);
}
void keyboard_init(void) {
    outb(PIC1,0x11); outb(PIC2,0x11);
    outb(PIC1_DATA,0x20); outb(PIC2_DATA,0x28);
    outb(PIC1_DATA,0x04); outb(PIC2_DATA,0x02);
    outb(PIC1_DATA,0x01); outb(PIC2_DATA,0x01);
    outb(PIC1_DATA,0xFC); outb(PIC2_DATA,0xFF);
    for (int i=0;i<256;i++) idt[i].flags=0;
    idt_set(0x21, (void(*)(void))keyboard_irq_handler, 0x8E);
    idt_load();
    __asm__ volatile ("sti");
}
