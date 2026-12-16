#include "keyboard.h"
#include <stdint.h>

static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }

#define BUF 256
static volatile unsigned char buf[BUF];
static volatile int head = 0, tail = 0;

static void push(int c) {
    int n = (head + 1) % BUF;
    if (n != tail) { buf[head] = (unsigned char)c; head = n; }
}

int keyboard_has_char(void) {
    /* poll PS/2 controller */
    if (inb(0x64) & 1) {
        uint8_t sc = inb(0x60);
        static int extended = 0;
        static int left_shift = 0, right_shift = 0;

        if (sc == 0xE0) { extended = 1; return head != tail; }
        int release = sc & 0x80;
        sc &= 0x7F;

        if (extended) {
            extended = 0;
            if (!release) {
                char c = 0;
                switch (sc) {
                    case 0x48: c = (char)KEY_UP; break;
                    case 0x50: c = (char)KEY_DOWN; break;
                    case 0x4B: c = (char)KEY_LEFT; break;
                    case 0x4D: c = (char)KEY_RIGHT; break;
                    case 0x1C: c = (char)KEY_ENTER; break;
                    default: c = 0; break;
                }
                if (c) push((unsigned char)c);
            }
            return head != tail;
        }

        if (sc == 0x2A) { left_shift = !release; return head != tail; }
        if (sc == 0x36) { right_shift = !release; return head != tail; }

        if (!release) {
            static const char unshifted[128] = {
                0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
                'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
                'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\',
                'z','x','c','v','b','n','m',',','.','/',0,'*',0,' ',0,
            };
            static const char shifted_tbl[128] = {
                0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
                'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
                'A','S','D','F','G','H','J','K','L',':','\"','~',0,'|',
                'Z','X','C','V','B','N','M','<','>','?',0,'*',0,' ',0,
            };
            int sh = left_shift || right_shift;
            char c = sh ? shifted_tbl[sc] : unshifted[sc];
            if (c) push((unsigned char)c);
        }
    }
    return head != tail;
}

char keyboard_getc(void) {
    if (head == tail) return 0;
    char c = (char)buf[tail];
    tail = (tail + 1) % BUF;
    return c;
}

void keyboard_init(void) {
    /* polling mode: nothing to set up */
}
