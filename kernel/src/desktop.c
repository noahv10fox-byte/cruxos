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
#include <stdint.h>
#include <stddef.h>

#define MENUBAR_H 28
#define DOCK_H 78
#define TITLE_H 26
#define BTN 14
#define MAXW 8
#define TROWS 20
#define TCOLS 70

static int W, H;
static int desktop_on = 0;
static int desktop_theme = 0; /* 0 dark, 1 light */
static int current_wp = 1; /* 02-min-prompt */

static int focused_win = -1;
static int menu_open = 0;
static int menu_anim = 0;
static int ctx_open = 0;
static int ctx_x = 0, ctx_y = 0;
static uint64_t last_click_tick = 0;
static int last_click_x = 0, last_click_y = 0;
static int drag_mode = 0; /* 0 none, 1 move, 2 resize */
static int resize_mode = 0; /* 0 none, 1 right, 2 bottom, 3 corner */
static int alttab_open = 0;
static int alttab_sel = 0;
static int sw_overlay_frames = 0;
static int sw_overlay_sel = 0;

typedef struct {
    int x, y, w, h;
    int ox, oy, ow, oh; /* restore rect */
    char title[32];
    int visible;
    int minimized;
    int maximized;
    int focused;
    int dragging;
    int resizing;
    int open_anim;   /* 0 = fully open */
    int close_anim;  /* >0 closing */
    int min_anim;    /* >0 minimizing to dock */
    int restore_anim;/* >0 restoring from dock */
    int dox, doy;
    int app; /* 0 term, 1 about, 2 activity, 4 sombra */
} Window;

s