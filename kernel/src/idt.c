#include "idt.h"
#include "vga.h"
#include "serial.h"
#include "pit.h"
#include "pic.h"
#include "e1000.h"
#include "net.h"
#include "vm.h"
#include "syscall.h"
#include "keyboard.h"
#include "mouse.h"
#include <stdint.h>
#include <stddef.h>

struct idt_entry { uint16_t off_lo; uint16_t sel; uint8_t ist; uint8_t type_attr; uint16_t off_mid; uint32_t off_hi; uint32_t zero; } __attribute__((packed));
struct idtr { uint16_t limit; uint64_t base; } __attribute__((packed));

static struct idt_entry idt[256];
static struct idtr idtr;
static uint16_t code_sel = 0x08;

void idt_set_gate(int vec, void *handler, uint8_t type) {
    uint64_t addr = (uint64_t)handler;
    idt[vec].off_lo = addr & 0xFFFF;
    idt[vec].sel = code_sel;
    idt[vec].ist = 0;
    idt[vec].type_attr = type;
    idt[vec].off_mid = (addr >> 16) & 0xFFFF;
    idt[vec].off_hi = (addr >> 32) & 0xFFFFFFFF;
    idt[vec].zero = 0;
}

struct interrupt_frame {
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

static void serial_hex64(uint64_t v) {
    char buf[19]; int i=0; buf[i++]='0'; buf[i++]='x';
    for (int b=60;b>=0;b-=4){ int d=(v>>b)&0xF; buf[i++] = (d<10)?'0'+d:'a'+d-10; }
    buf[i]='\0';
    serial_puts(buf);
}

static void halt_forever(void) { for (;;) __asm__ volatile ("cli; hlt"); }

static void common_handler(int vec, uint64_t err, struct interrupt_frame *frame) {
    (void)frame;
    if (vec < 32) {
        if (vec == 14) {
            uint64_t cr2; __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            if (pf_test_mode) {
                pf_test_recovered = 1;
                vm_protect(cr2 & ~0xFFFULL, VM_WRITE);
                return;
            }
            if ((frame->cs & 3) == 3) {
                serial_puts("USER PAGE FAULT: cr2="); serial_hex64(cr2);
                serial_puts(" err="); serial_hex64(err); serial_puts("\n");
                vga_set_attr(12, 1); vga_puts("USER PAGE FAULT\n");
                user_mode_active = 0; user_exit_code = -14;
                frame->rip = (uint64_t)user_return_point;
                frame->cs = 0x08;
                frame->rflags = 0x202;
                frame->rsp = kernel_rsp_saved;
                frame->ss = 0x10;
                return;
            }
            serial_puts("PAGE FAULT: cr2="); serial_hex64(cr2);
            serial_puts(" err="); serial_hex64(err); serial_puts("\n");
            vga_set_attr(12, 1); vga_puts("PAGE FAULT\n");
            halt_forever();
        }
        if (vec == 8) {
            serial_puts("DOUBLE FAULT\n");
            vga_set_attr(12, 1); vga_puts("DOUBLE FAULT\n");
            halt_forever();
        }
        if (vec == 13 && (frame->cs & 3) == 3) {
            serial_puts("USER #GP: err="); serial_hex64(err); serial_puts("\n");
            vga_set_attr(12, 1); vga_puts("USER #GP\n");
            user_mode_active = 0; user_exit_code = -13;
            frame->rip = (uint64_t)user_return_point;
            frame->cs = 0x08;
            frame->rflags = 0x202;
            frame->rsp = kernel_rsp_saved;
            frame->ss = 0x10;
            return;
        }
        serial_puts("EXCEPTION vec="); serial_hex64((uint64_t)vec);
        serial_puts(" err="); serial_hex64(err); serial_puts("\n");
        vga_set_attr(12, 1); vga_puts("EXCEPTION\n");
        halt_forever();
    }
    uint8_t irq = (uint8_t)(vec - 32);
    if (irq == 0) {
        pit_on_tick();
        return;
    }
    int nic_irq = e1000_irq_line();
    if (nic_irq >= 0 && nic_irq != 0 && irq == (uint8_t)nic_irq) {
        e1000_ack_irq();
        net_on_irq();
        pic_eoi(irq);
        return;
    }
    if (irq == 1) {
        uint8_t st = 0;
        __asm__ volatile("inb $0x64, %0" : "=a"(st));
        if (st & 0x01) {
            uint8_t sc = 0;
            __asm__ volatile("inb $0x60, %0" : "=a"(sc));
            if (!(st & 0x20)) keyboard_on_scancode(sc);
            else mouse_on_byte(sc);
        }
        pic_eoi(irq);
        return;
    }
    if (irq == 12) {
        uint8_t st = 0;
        __asm__ volatile("inb $0x64, %0" : "=a"(st));
        while (st & 0x01) {
            uint8_t b = 0;
            __asm__ volatile("inb $0x60, %0" : "=a"(b));
            if (st & 0x20) mouse_on_byte(b);
            else keyboard_on_scancode(b);
            __asm__ volatile("inb $0x64, %0" : "=a"(st));
        }
        pic_eoi(irq);
        return;
    }
    pic_eoi(irq);
}

#define ISR_NOERR(n) \
__attribute__((interrupt)) void isr_##n(struct interrupt_frame *frame) { common_handler(n, 0, frame); }
#define ISR_ERR(n) \
__attribute__((interrupt)) void isr_##n(struct interrupt_frame *frame, uint64_t error_code) { common_handler(n, error_code, frame); }

ISR_NOERR(0) ISR_NOERR(1) ISR_NOERR(2) ISR_NOERR(3) ISR_NOERR(4) ISR_NOERR(5) ISR_NOERR(6) ISR_NOERR(7)
ISR_ERR(8) ISR_NOERR(9) ISR_ERR(10) ISR_ERR(11) ISR_ERR(12) ISR_ERR(13) ISR_ERR(14)
ISR_NOERR(15) ISR_NOERR(16) ISR_ERR(17) ISR_NOERR(18) ISR_NOERR(19) ISR_NOERR(20) ISR_ERR(21)
ISR_NOERR(22) ISR_NOERR(23) ISR_NOERR(24) ISR_NOERR(25) ISR_NOERR(26) ISR_NOERR(27) ISR_NOERR(28)
ISR_ERR(29) ISR_ERR(30) ISR_NOERR(31)

ISR_NOERR(32) ISR_NOERR(33) ISR_NOERR(34) ISR_NOERR(35) ISR_NOERR(36) ISR_NOERR(37) ISR_NOERR(38) ISR_NOERR(39)
ISR_NOERR(40) ISR_NOERR(41) ISR_NOERR(42) ISR_NOERR(43) ISR_NOERR(44) ISR_NOERR(45) ISR_NOERR(46) ISR_NOERR(47)

void idt_init(void) {
    __asm__ volatile ("mov %%cs, %0" : "=r"(code_sel));
    void *hs[48] = {
        isr_0,isr_1,isr_2,isr_3,isr_4,isr_5,isr_6,isr_7,
        isr_8,isr_9,isr_10,isr_11,isr_12,isr_13,isr_14,isr_15,
        isr_16,isr_17,isr_18,isr_19,isr_20,isr_21,isr_22,isr_23,
        isr_24,isr_25,isr_26,isr_27,isr_28,isr_29,isr_30,isr_31,
        isr_32,isr_33,isr_34,isr_35,isr_36,isr_37,isr_38,isr_39,
        isr_40,isr_41,isr_42,isr_43,isr_44,isr_45,isr_46,isr_47,
    };
    for (int i = 0; i < 48; i++) idt_set_gate(i, hs[i], 0x8E);
    for (int i = 48; i < 256; i++) idt_set_gate(i, isr_0, 0x8E);

    extern void syscall_entry(void);
    idt_set_gate(0x80, syscall_entry, 0xEE);

    idtr.limit = sizeof(idt) - 1;
    idtr.base = (uint64_t)&idt;
    __asm__ volatile ("lidt %0" : : "m"(idtr));
}
