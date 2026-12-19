#pragma once
#include <stdint.h>
#include "vga.h"

struct desktop_state;

void desktop_init(void);
void desktop_render(void);
void desktop_handle_mouse(void);
void desktop_handle_key(int c);
void desktop_boot_splash(int step, int total);
void desktop_draw(void);
void desktop_set_theme(int light);
int desktop_get_theme(void);
int desktop_active(void);
void desktop_set_active(int v);
void desktop_term_putc(char c);
void desktop_toast(const char *msg);
int desktop_fps(void);
int desktop_frame_ticks(void);
int desktop_input_latency_ticks(void);
void desktop_mark_dirty(void);
int desktop_needs_render(void);
void desktop_focus(int idx);
void desktop_shutdown(void);
void desktop_set_wallpaper(int n);
int desktop_wallpaper(void);
