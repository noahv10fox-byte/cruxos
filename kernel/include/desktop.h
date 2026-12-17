#ifndef DESKTOP_H
#define DESKTOP_H
#include <stdint.h>

void desktop_boot_splash(int step, int total);
void desktop_init(void);
void desktop_render(void);
void desktop_tick(void);
void desktop_handle_key(int c);
void desktop_handle_mouse(void);
void desktop_term_putc(char c);
int  desktop_active(void);
void desktop_set_active(int v);

#endif
