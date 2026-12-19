#ifndef KEYBOARD_H
#define KEYBOARD_H
#include <stdint.h>
#define KEY_UP 0x80
#define KEY_DOWN 0x81
#define KEY_LEFT 0x82
#define KEY_RIGHT 0x83
#define KEY_ESC 0x1B
#define KEY_TAB 0x09
#define KEY_BACKSPACE 0x08
#define KEY_ENTER 0x0D
#define KEY_F1 0x90
#define KEY_F2 0x91
#define KEY_F3 0x93
#define KEY_F4 0x94
#define KEY_ALT_TAB 0x92
void keyboard_init(void);
void keyboard_on_scancode(uint8_t sc);
int keyboard_has_char(void);
int keyboard_getc(void);
#endif
