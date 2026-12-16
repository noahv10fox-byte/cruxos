#include "idt.h"
#include "vga.h"
#include "serial.h"
#include "pit.h"
#include "pic.h"
#include <stdint.h>
#include <stddef.h>

struct idt_entry { uint16_t off_lo; uint16_t sel; uint8_t ist; uint8_t type_attr; uint16_t off_mid; uint32_t off_hi; uint32_t zero; } __attribute__((packed));
struct idtr { uint16_t limit; uint64_t base; } __attribute__((packed));

static struct idt_entry idt[256];
static struct idtr idtr;

static void set_gate(int vec, void *handler, uint8_t type) {
    uint64_t addr = (uint64_t)handler;
    idt[vec].off_lo = addr & 0xFFFF;
    idt[vec].sel = 0x08;
    idt[vec].ist = 0;
    idt[vec].type_attr = type;
    idt[vec].off_mid = (addr >> 16) & 0xFFFF;
    idt[vec].off_hi = (addr >> 32) & 0xFFFFFFFF;
    idt[vec].zero = 0;
}

struct regs {
    uint64_t r15,r14,r13,r12,r11,r10,r9,r8;
    uint64_t rbp,rdi,rsi,rdx,rcx,rbx,rax;
    uint64_t vec, err;
    uint64_t rip,cs,rflags,rsp,ss;
};

static void serial_hex64(uint64_t v) {
    char buf[19]; int i=0; buf[i++]='0'; buf[i++]='x';
    for (int b=60;b>=0;b-=4){ int d=(v>>b)&0xF; buf[i++] = (d<10)?'0'+d:'a'+d-10; }
    buf[i]='\0';
    serial_puts(buf);
}

static void halt_forever(void) { for (;;) __asm__ volatile ("cli; hlt"); }

/* common entry: expects stack has err, vec pushed by stub */
void isr_common(void);
__attribute__((naked)) void isr_common(void) {
    __asm__ volatile (
        "pushq %rax\n pushq %rbx\n pushq %rcx\n pushq %rdx\n"
        "pushq %rsi\n pushq %rdi\n pushq %rbp\n"
        "pushq %r8\n pushq %r9\n pushq %r10\n pushq %r11\n"
        "pushq %r12\n pushq %r13\n pushq %r14\n pushq %r15\n"
        "movq %rsp, %rdi\n"
        "call isr_dispatch\n"
        "popq %r15\n popq %r14\n popq %r13\n popq %r12\n"
        "popq %r11\n popq %r10\n popq %r9\n popq %r8\n"
        "popq %rbp\n popq %rdi\n popq %rsi\n popq %rdx\n"
        "popq %rcx\n popq %rbx\n popq %rax\n"
        "addq $16, %rsp\n"   /* pop vec, err */
        "iretq\n"
    );
}

void isr_dispatch(struct regs *r);

void isr_dispatch(struct regs *r) {
    if (r->vec < 32) {
        if (r->vec == 14) {
            uint64_t cr2; __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            serial_puts("PAGE FAULT: cr2="); serial_hex64(cr2);
            serial_puts(" err="); serial_hex64(r->err); serial_puts("\n");
            vga_set_attr(12, 1); vga_puts("PAGE FAULT\n");
            halt_forever();
        }
        if (r->vec == 8) {
            serial_puts("DOUBLE FAULT\n");
            vga_set_attr(12, 1); vga_puts("DOUBLE FAULT\n");
            halt_forever();
        }
        serial_puts("EXCEPTION vec="); serial_hex64(r->vec);
        serial_puts(" err="); serial_hex64(r->err); serial_puts("\n");
        vga_set_attr(12, 1); vga_puts("EXCEPTION\n");
        halt_forever();
    }
    /* IRQs */
    uint8_t irq = (uint8_t)(r->vec - 32);
    if (irq == 0) {
        pit_on_tick(); /* increments ticks and sends EOI */
        return;
    }
    /* Spurious or unhandled IRQ: ack and ignore. */
    pic_eoi(irq);
}

/* stubs */
#define ISR_NOERR(n) \
__attribute__((naked)) void isr_##n(void) { __asm__ volatile ("pushq $0\n pushq $" #n "\n jmp isr_common\n"); }
#define ISR_ERR(n) \
__attribute__((naked)) void isr_##n(void) { __asm__ volatile ("pushq $" #n "\n jmp isr_common\n"); }

/* exceptions: 8,10,11,12,13,14,17,21,29,30 have error codes */
ISR_NOERR(0) ISR_NOERR(1) ISR_NOERR(2) ISR_NOERR(3) ISR_NOERR(4) ISR_NOERR(5) ISR_NOERR(6) ISR_NOERR(7)
ISR_ERR(8) ISR_NOERR(9) ISR_ERR(10) ISR_ERR(11) ISR_ERR(12) ISR_ERR(13) ISR_ERR(14)
ISR_NOERR(15) ISR_NOERR(16) ISR_ERR(17) ISR_NOERR(18) ISR_NOERR(19) ISR_NOERR(20) ISR_ERR(21)
ISR_NOERR(22) ISR_NOERR(23) ISR_NOERR(24) ISR_NOERR(25) ISR_NOERR(26) ISR_NOERR(27) ISR_NOERR(28)
ISR_ERR(29) ISR_ERR(30) ISR_NOERR(31)

/* IRQs 0-15 -> vectors 32-47 */
ISR_NOERR(32) ISR_NOERR(33) ISR_NOERR(34) ISR_NOERR(35) ISR_NOERR(36) ISR_NOERR(37) ISR_NOERR(38) ISR_NOERR(39)
ISR_NOERR(40) ISR_NOERR(41) ISR_NOERR(42) ISR_NOERR(43) ISR_NOERR(44) ISR_NOERR(45) ISR_NOERR(46) ISR_NOERR(47)

void idt_init(void) {
    /* define handlers array */
    void (*hs[48])(void) = {
        isr_0,isr_1,isr_2,isr_3,isr_4,isr_5,isr_6,isr_7,
        isr_8,isr_9,isr_10,isr_11,isr_12,isr_13,isr_14,isr_15,
        isr_16,isr_17,isr_18,isr_19,isr_20,isr_21,isr_22,isr_23,
        isr_24,isr_25,isr_26,isr_27,isr_28,isr_29,isr_30,isr_31,
        isr_32,isr_33,isr_34,isr_35,isr_36,isr_37,isr_38,isr_39,
        isr_40,isr_41,isr_42,isr_43,isr_44,isr_45,isr_46,isr_47,
    };
    for (int i = 0; i < 48; i++) set_gate(i, hs[i], 0x8E);
    /* remaining vectors: point to a default handler (isr_0 reused) */
    for (int i = 48; i < 256; i++) set_gate(i, isr_0, 0x8E);

    idtr.limit = sizeof(idt) - 1;
    idtr.base = (uint64_t)&idt;
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}
