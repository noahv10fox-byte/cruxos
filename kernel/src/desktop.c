#include "desktop.h"
#include "../assets/wallpapers_pack.h"
#include "vga.h"
#include "mouse.h"
#include "keyboard.h"
#include "pit.h"
#include "telemetry.h"
#include "net.h"
#include "serial.h"
#include "vfs.h"
#include "pmm.h"
#include "heap.h"
#include "rtc.h"
#include <stdint.h>
#include <stddef.h>

/* Minimal stub - full desktop will be restored separately */
void desktop_init(void){}
void desktop_render(void){}
void desktop_handle_mouse(void){}
void desktop_handle_key(int c){(void)c;}
void desktop_boot_splash(int step, int total){(void)step;(void)total;}
void desktop_draw(void){}
void desktop_set_theme(int light){(void)light;}
int desktop_get_theme(void){return 0;}
int desktop_active(void){return 0;}
void desktop_set_active(int v){(void)v;}
void desktop_term_putc(char c){(void)c;}
void desktop_toast(const char *msg){(void)msg;}
int desktop_fps(void){return 0;}
void desktop_focus(int idx){(void)idx;}
void desktop_shutdown(void){}
void desktop_set_wallpaper(int n){(void)n;}
int desktop_wallpaper(void){return 1;}
