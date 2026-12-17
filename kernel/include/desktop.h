#pragma once
#include <stdint.h>
#include "vga.h"

struct desktop_state;

void desktop_init(void);
void desktop_boot_splash(int step, int total);
void desktop_draw(void);
void desktop_handle_mouse(void);
void desktop_set_theme(int light);
int desktop_get_theme(void);
