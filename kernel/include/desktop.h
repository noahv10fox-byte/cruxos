#ifndef DESKTOP_H
#define DESKTOP_H

#include <stdint.h>

void desktop_init(void);
void desktop_render(void);
void desktop_handle_mouse(int mx, int my, int left, int right);
void desktop_handle_key(int c);
void desktop_boot_splash(int step, int total);
int  desktop_active(void);
void desktop_set_active(int v);
void desktop_term_putc(char c);
void desktop_set_theme(int t); /* 0 dark, 1 light */
int  desktop_get_theme(void);

#endif