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
#include "ata.h"
#include <stdint.h>
#include <stddef.h>

#define MENUBAR_H 28
#define DOCK_H 78
#define TITLE_H 26
#define BTN 14
#define MAXW 12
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
/* spotlight search */
static int spotlight_open = 0;
static char spotlight_buf[64];
static int spotlight_len = 0;
/* control center */
static int cc_open = 0;
static int cc_anim = 0;
/* phase 25: workspaces + mission control + notification center */
static int current_workspace = 0;
#define WORKSPACE_COUNT 4
static int mc_open = 0;        /* mission control overlay */
static int mc_anim = 0;
static int nc_open = 0;        /* notification center */
static int nc_anim = 0;
static int spotlight_anim = 0;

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
    int workspace; /* phase 25: virtual desktop index */
} Window;

static Window wins[MAXW];
static int nwin = 0;
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;
static uint64_t last_render = 0;
static uint64_t last_render_start = 0;
static int last_cursor_phase = 0;
static int desktop_dirty = 1;
/* fps */
static uint64_t fps_window_start = 0;
static int fps_frame_count = 0;
static int fps_current = 0;
/* perf */
static int frame_ticks_last = 0;
static uint64_t last_input_tick = 0;
static int last_input_latency_ticks = 0;
static int last_mouse_x = -1, last_mouse_y = -1;
/* toast */
static char toast_msg[64];
static uint64_t toast_start = 0;
static int toast_dur = 0; /* ticks */

/* Files app state */
static struct vfs_node *files_dir = 0;
static struct vfs_node *files_sel = 0;
static char files_content[512];

/* Theme colors */
static uint32_t C_BG_TOP(void){ return desktop_theme ? 0x87b5e8 : 0x0b1a33; }
static uint32_t C_BG_BOT(void){ return desktop_theme ? 0xf6d7a8 : 0x2a1430; }
static uint32_t C_MENUBAR(void){ return desktop_theme ? 0xf5f5f7 : 0x1f2937; }
static uint32_t C_MENUTXT(void){ return desktop_theme ? 0x111827 : 0xf3f4f6; }
static uint32_t C_DOCK(void){ return desktop_theme ? 0xe8edf5 : 0x1a2233; }
static uint32_t C_WIN(void){ return desktop_theme ? 0xfafafa : 0x1f2937; }
static uint32_t C_WIN2(void){ return desktop_theme ? 0xffffff : 0x243044; }
static uint32_t C_TITLE(void){ return desktop_theme ? 0xe5e7eb : 0x334155; }
static uint32_t C_TITLEACT(void){ return desktop_theme ? 0xdbeafe : 0x3b4f6b; }
static uint32_t C_TEXT(void){ return desktop_theme ? 0x111827 : 0xe5e7eb; }
static uint32_t C_MUTED(void){ return desktop_theme ? 0x4b5563 : 0x9ca3af; }
static uint32_t C_ACCENT(void){ return 0x2563eb; }

static void term_putc(char c) {
    if (c == '\n') { term_col = 0; term_row++; if (term_row >= TROWS) { term_row = TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } return; }
    if (c == '\b') { if (term_col>0) term_col--; term_grid[term_row][term_col]=' '; return; }
    if (c == '\r') return;
    if (term_col >= TCOLS) { term_col=0; term_row++; if(term_row>=TROWS){term_row=TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } }
    if (term_row < TROWS && term_col < TCOLS) term_grid[term_row][term_col++] = c;
}

static int clampi(int v,int a,int b){ if(v<a) return a; if(v>b) return b; return v; }

static uint32_t lerp_color(uint32_t a, uint32_t b, int t, int max) {
    if (max <= 0) return b;
    if (t < 0) t = 0; if (t > max) t = max;
    int ar=(a>>16)&0xFF, ag=(a>>8)&0xFF, ab=a&0xFF;
    int br=(b>>16)&0xFF, bgc=(b>>8)&0xFF, bb=b&0xFF;
    int r = ar + (br-ar)*t/max;
    int g = ag + (bgc-ag)*t/max;
    int bl = ab + (bb-ab)*t/max;
    return ((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)bl;
}


static void fill_round_rect_i(int x,int y,int w,int h,int r,uint32_t c);
static void fill_round_rect_blend_i(int x,int y,int w,int h,int r,uint32_t c,uint8_t a);
static void draw_shadow(int x, int y, int w, int h, int r) {
    /* soft shadow: several layers */
    for (int i=6;i>=1;i--) {
        uint8_t a = (uint8_t)(8 + i*6);
        fill_round_rect_blend_i(x - i/2 + 2, y + i + 2, w + i, h + i/2, r+i/2, 0x000000, a);
    }
}

static void draw_circle(int cx,int cy,int rad,uint32_t c){
    for(int y=-rad;y<=rad;y++){
        for(int x=-rad;x<=rad;x++){
            if(x*x+y*y <= rad*rad) vga_put_px(cx+x, cy+y, c);
        }
    }
}

