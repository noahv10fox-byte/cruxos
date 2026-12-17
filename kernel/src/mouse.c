#include "mouse.h"
#include "pic.h"
#include "serial.h"
#include <stdint.h>

static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }

volatile int mouse_x = 512;
volatile int mouse_y = 384;
volatile int mouse_left = 0;
volatile int mouse_right = 0;
volatile int mouse_middle = 0;
volatile int mouse_moved = 0;

static volatile int packet_state = 0;
static uint8_t packet[3];
static int screen_w = 1024;
static int screen_h = 768;

void mouse_set_bounds(int w, int h) {
    if (w > 0) screen_w = w;
    if (h > 0) screen_h = h;
    if (mouse_x >= screen_w) mouse_x = screen_w-1;
    if (mouse_y >= screen_h) mouse_y = screen_h-1;
}

static void wait_write(void) { int t=100000; while (t-- && (inb(0x64)&2)); }
static void wait_read(void) { int t=100000; while (t-- && !(inb(0x64)&1)); }

static void mouse_write(uint8_t v) {
    wait_write();
    outb(0x64, 0xD4);
    wait_write();
    outb(0x60, v);
}

static uint8_t mouse_read(void) {
    wait_read();
    return inb(0x60);
}

void mouse_init(void) {
    /* enable aux port */
    wait_write(); outb(0x64, 0xA8);
    /* enable aux interrupt in compaq status (bit 2) */
    wait_write(); outb(0x64, 0x20);
    wait_read();
    uint8_t st = inb(0x60);
    st |= 0x02;
    st &= ~0x20; /* clear? keep translation */
    wait_write(); outb(0x64, 0x60);
    wait_write(); outb(0x60, st);

    /* set defaults */
    mouse_write(0xF6);
    mouse_read(); /* ack */
    /* enable data reporting */
    mouse_write(0xF4);
    mouse_read(); /* ack */

    /* unmask IRQ12 */
    pic_clear_mask(12);
}

void mouse_on_byte(uint8_t b) {
    if (packet_state == 0) {
        if (!(b & 0x08)) return; /* sync bit */
        packet[0] = b;
        packet_state = 1;
        return;
    }
    if (packet_state == 1) {
        packet[1] = b;
        packet_state = 2;
        return;
    }
    packet[2] = b;
    packet_state = 0;

    int dx = (int)packet[1];
    int dy = (int)packet[2];
    if (packet[0] & 0x10) dx -= 256;
    if (packet[0] & 0x20) dy -= 256;
    mouse_left = (packet[0] & 0x01) ? 1 : 0;
    mouse_right = (packet[0] & 0x02) ? 1 : 0;
    mouse_middle = (packet[0] & 0x04) ? 1 : 0;

    mouse_x += dx;
    mouse_y -= dy; /* Y inverted */
    if (mouse_x < 0) mouse_x = 0;
    if (mouse_y < 0) mouse_y = 0;
    if (mouse_x >= screen_w) mouse_x = screen_w - 1;
    if (mouse_y >= screen_h) mouse_y = screen_h - 1;
    mouse_moved = 1;
}

int mouse_has_event(void) { return mouse_moved; }
void mouse_get(int *x, int *y, int *buttons) {
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
    if (buttons) *buttons = mouse_left | (mouse_right<<1) | (mouse_middle<<2);
}
void mouse_clear_event(void) { mouse_moved = 0; }
