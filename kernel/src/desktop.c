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

static void draw_icon(int kind, int x, int y, int sz) {
    /* simple code-drawn icons */
    if (kind == 0) { /* terminal */
        vga_fill_rect(x, y+4, sz, sz-8, 0x111827);
        vga_fill_rect(x+2, y+6, sz-4, sz-12, 0x0f172a);
        vga_draw_text(x+6, y+sz/2-6, ">_", 0x34d399, 1);
        vga_fill_rect(x, y+4, sz, 3, 0x374151);
    } else if (kind == 1) { /* about / info */
        draw_circle(x+sz/2, y+sz/2, sz/2-2, 0x60a5fa);
        draw_circle(x+sz/2, y+sz/2, sz/2-5, 0x2563eb);
        vga_draw_text(x+sz/2-4, y+sz/2-8, "i", 0xffffff, 1);
    } else if (kind == 2) { /* activity / gears */
        draw_circle(x+sz/2, y+sz/2, sz/2-4, 0x94a3b8);
        draw_circle(x+sz/2, y+sz/2, sz/4, 0x475569);
        for(int i=0;i<8;i++){ int dx=(i%2==0)?(sz/2-2):(sz/3); int dy=(i%2==0)?4:(sz/3); vga_fill_rect(x+sz/2-3 + (i-4)*2, y+2 + (i%3)*6, 6, 6, 0xcbd5e1); }
        draw_circle(x+sz/2, y+sz/2, 4, 0xe2e8f0);
    } else if (kind == 3) { /* trash */
        vga_fill_rect(x+10, y+8, sz-20, 4, 0x9ca3af);
        vga_fill_rect(x+sz/2-6, y+4, 12, 4, 0x9ca3af);
        vga_fill_rect(x+12, y+14, sz-24, sz-20, 0xd1d5db);
        vga_fill_rect(x+16, y+18, 3, sz-28, 0x9ca3af);
        vga_fill_rect(x+sz/2-1, y+18, 3, sz-28, 0x9ca3af);
        vga_fill_rect(x+sz-16-3, y+18, 3, sz-28, 0x9ca3af);
    } else if (kind == 4) { /* folder */
        vga_fill_rect(x+4, y+10, sz-8, sz-16, 0xfbbf24);
        vga_fill_rect(x+4, y+6, sz/2-4, 8, 0xf59e0b);
        vga_fill_rect(x+6, y+14, sz-12, sz-22, 0xfde68a);
    } else if (kind == 5) { /* sombra / shield */
        vga_fill_rect(x+6, y+6, sz-12, sz-12, 0x111827);
        vga_fill_rect(x+8, y+8, sz-16, sz-16, 0x1f2937);
        /* red visor */
        vga_fill_rect(x+10, y+14, sz-20, 6, 0xef4444);
        /* antenna */
        vga_fill_rect(x+sz/2-2, y+2, 4, 6, 0x94a3b8);
        /* eyes */
        vga_fill_rect(x+12, y+16, 6, 3, 0xfca5a5);
        vga_fill_rect(x+sz-18, y+16, 6, 3, 0xfca5a5);
    } else if (kind == 6) { /* file/document */
        vga_fill_rect(x+8, y+6, sz-16, sz-10, 0xe5e7eb);
        vga_fill_rect(x+8, y+6, sz/2, 6, 0x94a3b8);
        vga_fill_rect(x+12, y+16, sz-24, 3, 0x94a3b8);
        vga_fill_rect(x+12, y+24, sz-24, 3, 0x94a3b8);
        vga_fill_rect(x+12, y+32, sz-30, 3, 0x94a3b8);
    }
}

static void draw_wallpaper(void) {
    /* embedded wallpaper scaled to screen */
    int idx = current_wp; if (idx < 0 || idx >= WP_COUNT) idx = 1;
    const uint16_t *src = wp_data[idx];
    for (int y=0; y<H; y++) {
        int sy = y * WP_H / (H>0?H:1);
        if (sy >= WP_H) sy = WP_H-1;
        for (int x=0; x<W; x++) {
            int sx = x * WP_W / (W>0?W:1);
            if (sx >= WP_W) sx = WP_W-1;
            uint16_t v = src[sy*WP_W + sx];
            int r = (v >> 11) & 0x1F; r = (r << 3) | (r >> 2);
            int g = (v >> 5) & 0x3F; g = (g << 2) | (g >> 4);
            int b = v & 0x1F; b = (b << 3) | (b >> 2);
            vga_put_px(x, y, ((uint32_t)r<<16)|((uint32_t)g<<8)|b);
        }
    }
    /* desktop icons */
    int ix = 24, iy = MENUBAR_H + 24;
    /* Files icon */
    int selFiles = (mouse_x >= ix && mouse_x < ix+64 && mouse_y >= iy && mouse_y < iy+80);
    if (selFiles) fill_round_rect_blend_i(ix-4, iy-4, 72, 84, 8, 0xffffff, 30);
    draw_icon(4, ix+8, iy+4, 48);
    vga_draw_text(ix+8, iy+58, "Files", 0xffffff, 1);
    /* Terminal icon */
    int iy2 = iy + 96;
    int selTerm = (mouse_x >= ix && mouse_x < ix+64 && mouse_y >= iy2 && mouse_y < iy2+80);
    if (selTerm) fill_round_rect_blend_i(ix-4, iy2-4, 72, 84, 8, 0xffffff, 30);
    draw_icon(0, ix+8, iy2+4, 48);
    vga_draw_text(ix+2, iy2+58, "Terminal", 0xffffff, 1);
}

static void draw_menubar(void) {
    for (int y=0;y<MENUBAR_H;y++) for (int x=0;x<W;x++) vga_put_px(x,y, C_MENUBAR());
    vga_fill_rect(0, MENUBAR_H-1, W, 1, desktop_theme?0xd1d5db:0x111827);
    vga_draw_text(10, 6, "CruxOS", C_MENUTXT(), 1);
    vga_draw_text(80, 6, "File  Edit  View  Window  Help", C_MUTED(), 1);
    /* wifi/battery icons */
    vga_draw_text(W-230, 6, "Search", C_MUTED(), 1);
    vga_draw_text(W-150, 6, "WiFi", C_MUTED(), 1);
    vga_draw_text(W-110, 6, "100%", C_MUTED(), 1);
    /* clock: real RTC date + time */
    rtc_time_t rt; rtc_read(&rt);
    char tbuf[40];
    int ti = 0;
    const char *months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int mi = (rt.month >= 1 && rt.month <= 12) ? rt.month - 1 : 0;
    const char *mn = months[mi];
    for (int k = 0; mn[k]; k++) tbuf[ti++] = mn[k];
    tbuf[ti++] = ' ';
    int dd = rt.day; if (dd >= 10) tbuf[ti++] = '0' + (dd/10); tbuf[ti++] = '0' + (dd%10);
    tbuf[ti++] = ' ';
    int hh = rt.hour; tbuf[ti++] = '0' + (hh/10); tbuf[ti++] = '0' + (hh%10);
    tbuf[ti++] = ':';
    int mm = rt.minute; tbuf[ti++] = '0' + (mm/10); tbuf[ti++] = '0' + (mm%10);
    tbuf[ti] = 0;
    vga_draw_text(W - 150, 6, tbuf, C_MENUTXT(), 1);
    /* phase 25: workspace indicator */
    char wbuf[16]; int wi=0; const char *wp="Desk "; while(*wp) wbuf[wi++]=*wp++; wbuf[wi++]='1'+current_workspace; wbuf[wi]=0;
    vga_draw_text(W-320, 6, wbuf, C_MUTED(), 1);
    /* phase 25: mission control + notification center triggers */
    vga_draw_text(W-280, 6, "MC", C_MUTED(), 1);
    vga_draw_text(W-255, 6, "NC", C_MUTED(), 1);
    /* status dot */
    draw_circle(W-90, 14, 4, 0x22c55e);
}

static void draw_dock(void) {
    int icons = 10;
    int slot = 58;
    int dw = icons*slot + 20;
    int dx = (W-dw)/2;
    int dy = H - DOCK_H - 6;
    fill_round_rect_blend_i(dx, dy, dw, DOCK_H, 18, C_DOCK(), 210);
    vga_fill_rect_blend(dx, dy, dw, 1, 0xffffff, desktop_theme?40:25);
    const char *labels[] = {"Terminal","Files","Browser","Notes","Music","Settings","Activity","About","Sombra","Trash"};
    static int dock_grow[10] = {0};
    int hover_idx = -1;
    for (int i=0;i<icons;i++) {
        int ix = dx + 10 + i*slot;
        int iy = dy + 10;
        int center = ix + 26;
        int dist = mouse_x - center;
        if (dist < 0) dist = -dist;
        int ishover = (mouse_y >= dy && mouse_y < dy + DOCK_H + 10 && dist < 46);
        if (ishover) hover_idx = i;
    }
    for (int i=0;i<icons;i++) {
        int ix = dx + 10 + i*slot;
        int iy = dy + 10;
        /* hover magnification with smooth easing */
        int target = 0;
        int center = ix + 26;
        int dist = mouse_x - center;
        if (dist < 0) dist = -dist;
        if (mouse_y >= dy && mouse_y < dy + DOCK_H + 10) {
            if (dist < 46) {
                int d = dist;
                int base = 46 - d;
                target = (base * base) / 150;
                if (target > 16) target = 16;
            }
            int ndist = dist - 72;
            if (ndist < 0) ndist = -ndist;
            if (ndist < 72) {
                int add = (72 - ndist) / 12;
                if (add > 6) add = 6;
                target += add;
                if (target > 18) target = 18;
            }
        }
        /* temporal smoothing for soft transition */
        int gcur = dock_grow[i];
        if (gcur < target) gcur += (target - gcur + 2) / 3;
        else if (gcur > target) gcur -= (gcur - target + 3) / 4;
        dock_grow[i] = gcur;
        int grow = gcur;
        int bx = ix - grow/2;
        int by = iy - grow;
        int bsz = 52 + grow;
        fill_round_rect_blend_i(bx, by, bsz, bsz, 12, 0xffffff, desktop_theme?60:20);
        int kind = (i==4)?3:(i==5)?5:(i==3)?4:(i==6)?6:i;
        draw_icon(kind, bx+2, by+2, bsz-4);
        /* running indicator */
        int running = 0;
        int appid = (i==0)?0:(i==1)?1:(i==2)?2:(i==3)?5:(i==4)?-1:(i==5)?4:(i==6)?6:-1;
        if (appid >= 0) for(int w=0;w<nwin;w++) if(wins[w].visible && wins[w].app==appid) running=1;
        if (i==4) running=0;
        if (i==5) running = shadow_get();
        if (running) { draw_circle(ix+26, dy+DOCK_H-8, 5, 0xef4444); draw_circle(ix+26, dy+DOCK_H-8, 2, 0xfca5a5); }
    }
    /* label for hovered icon */
    if (hover_idx >= 0 && hover_idx < 6) {
        const char *lab = labels[hover_idx];
        int ix = dx + 10 + hover_idx*slot;
        int iy = dy + 10;
        int center = ix + 26;
        int tw = 0; while (lab[tw]) tw++;
        int tx = center - (tw*8)/2;
        int ty = dy - 22;
        /* pill background */
        fill_round_rect_blend_i(tx - 6, ty - 4, tw*8 + 12, 18, 8, desktop_theme?0x1f2937:0xf5f5f7, 200);
        vga_draw_text(tx, ty, lab, desktop_theme?0xf5f5f7:0x1f2937, 1);
    }
}

static int isqrt(int n){ if(n<=0) return 0; int x=n, y=(x+1)/2; while(y<x){x=y; y=(x + n/x)/2;} return x; }

static void fill_round_rect_i(int x,int y,int w,int h,int r,uint32_t c){
    if (r > w/2) r = w/2; if (r > h/2) r = h/2; if (r < 0) r = 0;
    for(int yy=0; yy<h; yy++){
        int dx = 0;
        if (yy < r) { int dy=r-yy; dx = r - isqrt(r*r - dy*dy); }
        else if (yy >= h-r) { int dy=yy-(h-r-1); dx = r - isqrt(r*r - dy*dy); }
        if (dx < 0) dx = 0;
        vga_fill_rect(x+dx, y+yy, w-dx*2, 1, c);
    }
}
static void fill_round_rect_blend_i(int x,int y,int w,int h,int r,uint32_t c,uint8_t a){
    if (r > w/2) r = w/2; if (r > h/2) r = h/2; if (r < 0) r = 0;
    for(int yy=0; yy<h; yy++){
        int dx = 0;
        if (yy < r) { int dy=r-yy; dx = r - isqrt(r*r - dy*dy); }
        else if (yy >= h-r) { int dy=yy-(h-r-1); dx = r - isqrt(r*r - dy*dy); }
        if (dx < 0) dx = 0;
        vga_fill_rect_blend(x+dx, y+yy, w-dx*2, 1, c, a);
    }
}


static void draw_window(Window *wn) {
    if (!wn->visible) return;
    if (wn->minimized && wn->min_anim == 0 && wn->restore_anim == 0) return;
    int wx=wn->x, wy=wn->y, ww=wn->w, wh=wn->h;
    /* open animation: ease-out scale in */
    if (wn->open_anim > 0) {
        int t = 10 - wn->open_anim;
        int ease = (t * t * (30 - 2*t)) / 100; /* approx ease-out */
        int a = 10 - ease;
        if (a < 0) a = 0;
        wx += a*2; wy += a*2; ww -= a*4; wh -= a*4;
        if (ww < 80) ww = 80; if (wh < 60) wh = 60;
        wn->open_anim--;
    }
    if (wn->close_anim > 0) {
        int t = 10 - wn->close_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        wx += a*2; wy += a*2; ww -= a*4; wh -= a*4;
        if (ww < 40) ww = 40; if (wh < 30) wh = 30;
        wn->close_anim--;
        if (wn->close_anim == 0) { wn->visible = 0; }
    }
    /* minimize animation toward dock */
    if (wn->min_anim > 0) {
        int t = 10 - wn->min_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        int dockx = W/2, docky = H - 20;
        wx = wn->x + (dockx - wn->x) * a / 10;
        wy = wn->y + (docky - wn->y) * a / 10;
        ww = wn->w * (10 - a) / 10; if (ww < 20) ww = 20;
        wh = wn->h * (10 - a) / 10; if (wh < 16) wh = 16;
        wn->min_anim--;
        if (wn->min_anim == 0) { wn->minimized = 1; }
    }
    if (wn->restore_anim > 0) {
        int t = 10 - wn->restore_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        int dockx = W/2, docky = H - 20;
        wx = dockx + (wn->x - dockx) * a / 10;
        wy = docky + (wn->y - docky) * a / 10;
        ww = 20 + (wn->w - 20) * a / 10; if (ww < 20) ww = 20;
        wh = 16 + (wn->h - 16) * a / 10; if (wh < 16) wh = 16;
        wn->restore_anim--;
    }
    int r = 10;
    draw_shadow(wx, wy, ww, wh, r);
    fill_round_rect_i(wx, wy, ww, wh, r, C_WIN());
    /* title bar */
    uint32_t tcol = wn->focused ? C_TITLEACT() : C_TITLE();
    fill_round_rect_i(wx, wy, ww, TITLE_H, r, tcol);
    vga_fill_rect(wx, wy+TITLE_H-1, ww, 1, desktop_theme?0xcbd5e1:0x111827);
    /* clip bottom of title round */
    vga_fill_rect(wx, wy+r, ww, TITLE_H-r, tcol);
    /* buttons */
    int bx = wx+10; int by = wy + (TITLE_H-BTN)/2;
    draw_circle(bx+BTN/2, by+BTN/2, BTN/2, 0xff4040); /* close red */
    draw_circle(bx+BTN+8+BTN/2, by+BTN/2, BTN/2, 0xfebc2e); /* min yellow */
    draw_circle(bx+2*(BTN+8)+BTN/2, by+BTN/2, BTN/2, 0x28c840); /* max green */
    /* button symbols on hover/focus */
    if (wn->focused) {
        vga_draw_text(bx+3, by-1, "x", 0x7a1a16, 1);
        vga_draw_text(bx+BTN+10, by-1, "-", 0x7a5a00, 1);
        vga_draw_text(bx+2*(BTN+8)+3, by-1, "+", 0x0f5a1a, 1);
    }
    /* title */
    vga_draw_text(wx + ww/2 - ((int)0)*4, wy+5, wn->title, C_TEXT(), 1);
    /* border */
    /* simple 1px border */
    for(int x=wx; x<wx+ww; x++){ vga_put_px(x,wy, desktop_theme?0xcbd5e1:0x475569); vga_put_px(x,wy+wh-1, desktop_theme?0xcbd5e1:0x475569); }
    for(int y=wy; y<wy+wh; y++){ vga_put_px(wx,y, desktop_theme?0xcbd5e1:0x475569); vga_put_px(wx+ww-1,y, desktop_theme?0xcbd5e1:0x475569); }

    /* content */
    int cx = wx+10, cy = wy+TITLE_H+10;
    int cw = ww-20, ch = wh-TITLE_H-20;
    if (wn->app == 0) {
        /* terminal */
        vga_fill_rect(cx-4, cy-4, cw+8, ch+8, desktop_theme?0xf8fafc:0x0f172a);
        for (int rrow=0; rrow<TROWS && cy + rrow*16 < wy+wh-10; rrow++) {
            for (int cc=0; cc<TCOLS && cx + cc*8 < wx+ww-10; cc++) {
                char chh = term_grid[rrow][cc];
                if (chh && chh != ' ') {
                    char s[2]; s[0]=chh; s[1]=0;
                    vga_draw_text(cx+cc*8, cy+rrow*16, s, desktop_theme?0x111827:0x86efac, 1);
                }
            }
        }
    } else if (wn->app == 1) {
        vga_draw_text(cx, cy, "CruxOS v0.34.0", C_TEXT(), 2);
        vga_draw_text(cx, cy+44, "A small x86_64 OS.", C_MUTED(), 1);
        vga_draw_text(cx, cy+66, "Clean. Fast. Low RAM.", C_MUTED(), 1);
        vga_draw_text(cx, cy+96, "Made by Ciberespai Team", C_ACCENT(), 1);
    } else if (wn->app == 2) {
        vga_draw_text(cx, cy, "Activity", C_TEXT(), 1);
        char buf[72]; int bi=0;
        const char *p = "fps: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=(uint64_t)fps_current; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+28, buf, 0x22c55e, 1);
        uint64_t t = pit_ticks();
        bi=0; p="uptime ticks: "; while(*p) buf[bi++]=*p++;
        ti=0; v=t; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<68;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+50, buf, C_MUTED(), 1);
        extern uint64_t pmm_total_frames(void); extern uint64_t pmm_used_frames(void); extern uint64_t pmm_frame_size(void);
        uint64_t used = pmm_used_frames()*pmm_frame_size()/1024;
        uint64_t total = pmm_total_frames()*pmm_frame_size()/1024;
        bi=0; p="ram: "; while(*p) buf[bi++]=*p++;
        ti=0; v=used; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        const char *mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=total; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        const char *suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+72, buf, C_MUTED(), 1);
        uint64_t hu = heap_used_bytes()/1024; uint64_t ht = heap_total_bytes()/1024;
        bi=0; p="heap: "; while(*p) buf[bi++]=*p++;
        ti=0; v=hu; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=ht; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+94, buf, C_MUTED(), 1);
        /* frame time */
        bi=0; p="frame: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)desktop_frame_ticks()*10; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        suf=" ms"; while(*suf && bi<64) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+116, buf, C_MUTED(), 1);
        /* input latency */
        bi=0; p="input lat: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)desktop_input_latency_ticks()*10; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        suf=" ms"; while(*suf && bi<64) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+138, buf, C_MUTED(), 1);
        vga_draw_text(cx, cy+160, "Telemetry: active", C_MUTED(), 1);
        vga_draw_text(cx, cy+182, "Render: time-based", C_MUTED(), 1);
    } else if (wn->app == 4) {
        /* Sombra toolkit */
        int sh = shadow_get();
        vga_draw_text(cx, cy, "SOMBRA", sh?0xef4444:0x94a3b8, 2);
        vga_draw_text(cx, cy+36, sh?"mode: ON":"mode: OFF", sh?0x22c55e:0xf97316, 1);
        /* sniff */
        char buf[64]; int bi=0; const char *p="sniff: "; while(*p) buf[bi++]=*p++;
        if (sniff_enabled()) { buf[bi++]='O'; buf[bi++]='N'; }
        else { buf[bi++]='O'; buf[bi++]='F'; buf[bi++]='F'; }
        buf[bi]=0;
        vga_draw_text(cx, cy+60, buf, C_MUTED(), 1);
        /* sniff count */
        bi=0; p="packets: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=sniff_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+78, buf, C_MUTED(), 1);
        /* last arp */
        bi=0; p="arp hosts: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_arp_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+96, buf, C_MUTED(), 1);
        /* show last arp host ip */
        int ac = scan_last_arp_count();
        for (int ai=0; ai<ac && ai<3; ai++) {
            uint32_t ip=0; uint8_t mac[6]; scan_last_arp_get(ai,&ip,mac);
            bi=0; p=" - "; while(*p) buf[bi++]=*p++;
            for(int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((ip>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]=0; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z]&&bi<60;z++) buf[bi++]=nb[z]; if(k<3) buf[bi++]='.'; }
            buf[bi]=0;
            vga_draw_text(cx, cy+114+ai*16, buf, desktop_theme?0x1f2937:0xcbd5e1, 1);
        }
        /* ports */
        bi=0; p="port results: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_port_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+168, buf, C_MUTED(), 1);
        /* list port results */
        int pc = scan_last_port_count();
        for (int pi = 0; pi < pc && pi < 6; pi++) {
            uint16_t port=0; int state=0; int rtt=0;
            scan_last_port_get(pi, &port, &state, &rtt);
            bi = 0; p = "  "; while (*p) buf[bi++]=*p++;
            char nb[8]; int ni=0; uint16_t vv=port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k=0;nb[k]&&bi<60;k++) buf[bi++]=nb[k];
            const char *st = (state==0)?" OPEN":(state==1)?" CLOSED":" FILT";
            while (*st && bi < 62) buf[bi++]=*st++;
            buf[bi]=0;
            vga_draw_text(cx, cy+186+pi*14, buf, state==0?0x22c55e:C_MUTED(), 1);
        }
    }
    else if (wn->app == 5) {
        /* Files app */
        if (!files_dir) files_dir = vfs_root();
        vga_draw_text(cx, cy, "Files", C_TEXT(), 2);
        int row = cy + 32;
        /* up entry */
        if (files_dir && files_dir != vfs_root()) {
            vga_draw_text(cx, row, "..", C_MUTED(), 1);
            row += 16;
        }
        for (struct vfs_node *c = files_dir ? files_dir->child : 0; c && row + 14 < cy + 180; c = c->next) {
            char label[40]; int li = 0;
            if (c->type == 1) {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
                label[li++] = '/';
            } else {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
            }
            label[li] = 0;
            uint32_t col = (files_sel == c) ? C_ACCENT() : (c->type == 1 ? 0xfbbf24 : C_TEXT());
            vga_draw_text(cx, row, label, col, 1);
            row += 16;
        }
        /* preview */
        int py = cy + 180;
        if (py + 16 < wy + wh - 10) {
            vga_draw_text(cx, py, "Preview:", C_MUTED(), 1);
            py += 16;
            if (files_sel && files_sel->type == 0) {
                int yy = py;
                for (int i = 0; files_content[i] && yy + 14 < wy + wh - 10; ) {
                    char line[40]; int li = 0;
                    while (files_content[i] && files_content[i] != '\n' && li < 38) line[li++] = files_content[i++];
                    line[li] = 0;
                    if (files_content[i] == '\n') i++;
                    vga_draw_text(cx, yy, line, C_TEXT(), 1);
                    yy += 14;
                }
            } else {
                vga_draw_text(cx, py, "(select a file)", C_MUTED(), 1);
            }
        }
    }
    else if (wn->app == 6) {
        /* Browser */
        vga_draw_text(cx, cy, "Crux Browser", C_TEXT(), 2);
        vga_draw_text(cx, cy+30, "Home", C_MUTED(), 1);
        vga_fill_rect(cx, cy+52, cw, 24, desktop_theme ? 0xf1f5f9 : 0x0f172a);
        vga_draw_text(cx+8, cy+56, "https://cruxos.local/", C_MUTED(), 1);
        vga_draw_text(cx, cy+90, "Quick links:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+112, "- CruxOS Home", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+130, "- Files", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+148, "- Activity", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+166, "- Terminal help", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+184, "- Google", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+202, "- Firefox", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+220, "- Tor (.onion) panel", C_ACCENT(), 1);
        vga_draw_text(cx, cy+250, "Tor-like panel: .onion not resolved in this build.", C_MUTED(), 1);
    }
    else if (wn->app == 7) {
        /* Settings */
        vga_draw_text(cx, cy, "Settings", C_TEXT(), 2);
        vga_draw_text(cx, cy+34, "Theme:", C_MUTED(), 1);
        vga_draw_text(cx+80, cy+34, desktop_theme ? "Light" : "Dark", C_ACCENT(), 1);
        vga_draw_text(cx, cy+56, "Wallpaper:", C_MUTED(), 1);
        char wbuf[8]; wbuf[0]='0'+(current_wp%10); wbuf[1]=0;
        vga_draw_text(cx+100, cy+56, wbuf, C_ACCENT(), 1);
        vga_draw_text(cx, cy+78, "User:", C_MUTED(), 1);
        vga_draw_text(cx+60, cy+78, "crux", C_ACCENT(), 1);
        vga_draw_text(cx, cy+110, "Toggle theme from dock menu or Ctrl.", C_MUTED(), 1);
        vga_draw_text(cx, cy+132, "Notifications: on", C_MUTED(), 1);
        vga_draw_text(cx, cy+154, "Sound: on", C_MUTED(), 1);
        vga_draw_text(cx, cy+176, "Language: en", C_MUTED(), 1);
    }
    else if (wn->app == 8) {
        /* Music player */
        vga_draw_text(cx, cy, "Music", C_TEXT(), 2);
        vga_draw_text(cx, cy+34, "Now playing: (none)", C_MUTED(), 1);
        vga_fill_rect(cx, cy+60, cw, 8, desktop_theme?0xe2e8f0:0x1e293b);
        vga_fill_rect(cx, cy+60, cw/3, 8, 0x2563eb);
        vga_draw_text(cx, cy+80, "[ Play ] [ Pause ] [ Next ] [ Prev ]", C_ACCENT(), 1);
        vga_draw_text(cx, cy+108, "Volume: 80%", C_MUTED(), 1);
        vga_draw_text(cx, cy+130, "Playlist:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+150, "- track01.wav", C_MUTED(), 1);
        vga_draw_text(cx+8, cy+168, "- track02.wav", C_MUTED(), 1);
        vga_draw_text(cx+8, cy+186, "- track03.wav", C_MUTED(), 1);
    }
    else if (wn->app == 9) {
        /* Notes */
        vga_draw_text(cx, cy, "Notes", C_TEXT(), 2);
        vga_draw_text(cx, cy+30, "Scratchpad:", C_MUTED(), 1);
        vga_fill_rect(cx, cy+50, cw, ch-60, desktop_theme?0xfffbeb:0x1e293b);
        vga_draw_text(cx+8, cy+58, "Type notes here (demo).", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+76, "- remember to test crux store", C_MUTED(), 1);
        vga_draw_text(cx+8, cy+94, "- check net status", C_MUTED(), 1);
        vga_draw_text(cx+8, cy+112, "- update desktop theme", C_MUTED(), 1);
    }
    else if (wn->app == 10) {
        /* Clock */
        rtc_time_t rt; rtc_read(&rt);
        vga_draw_text(cx, cy, "Clock", C_TEXT(), 2);
        char tbuf[16]; int ti=0;
        int hh=rt.hour; tbuf[ti++]='0'+(hh/10); tbuf[ti++]='0'+(hh%10); tbuf[ti++]=':'; int mm=rt.minute; tbuf[ti++]='0'+(mm/10); tbuf[ti++]='0'+(mm%10); tbuf[ti++]=':'; int ss=rt.second; tbuf[ti++]='0'+(ss/10); tbuf[ti++]='0'+(ss%10); tbuf[ti]=0;
        vga_draw_text(cx, cy+40, tbuf, C_ACCENT(), 3);
        char dbuf[24]; int di=0; const char *months[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"}; int mi=(rt.month>=1&&rt.month<=12)?rt.month-1:0; const char *mn=months[mi]; for(int k=0;mn[k];k++) dbuf[di++]=mn[k]; dbuf[di++]=' '; int dd=rt.day; if(dd>=10) dbuf[di++]='0'+(dd/10); dbuf[di++]='0'+(dd%10); dbuf[di++]=','; dbuf[di++]=' '; int yy=rt.year; char yb[8]; int yi=0; if(yy==0) yb[yi++]='0'; while(yy>0){yb[yi++]='0'+(yy%10);yy/=10;} yb[yi]=0; for(int a=0,b=yi-1;a<b;a++,b--){char z=yb[a];yb[a]=yb[b];yb[b]=z;} for(int k=0;yb[k]&&di<22;k++) dbuf[di++]=yb[k]; dbuf[di]=0;
        vga_draw_text(cx, cy+96, dbuf, C_MUTED(), 1);
        vga_draw_text(cx, cy+120, "Timer: 00:00:00", C_MUTED(), 1);
        vga_draw_text(cx, cy+142, "Stopwatch: ready", C_MUTED(), 1);
    }

    /* resize grip */
    for (int gy=0; gy<12; gy++) for (int gx=0; gx<12; gx++) {
        if (gx+gy > 10) vga_put_px(wx+ww-14+gx, wy+wh-14+gy, desktop_theme?0x94a3b8:0x64748b);
    }
}

static void draw_cursor(void) {
    int x = mouse_x, y = mouse_y;
    /* shadow */
    for (int i=0;i<12;i++) {
        for(int j=0;j<2+i/2;j++) vga_put_px(x+j+2, y+i+2, 0x000000);
    }
    /* pointer */
    static const char *ptr[] = {
        "X",
        "XX",
        "XXX",
        "XXXX",
        "XXXXX",
        "XXXXXX",
        "XXXXXXX",
        "XXXXXXXX",
        "XXXXXXXXX",
        "XXXXXXXXXX",
        "XXXXXXXX",
        "XXXXXX",
        "XX XXX",
        "X  XXX",
        "    XXX",
        "     XX"
    };
    for(int row=0; row<16; row++){
        const char *p = ptr[row];
        for(int col=0; p[col]; col++){
            if (p[col]=='X') vga_put_px(x+col, y+row, 0xf8fafc);
        }
    }
    /* outline */
    for(int row=0; row<16; row++){
        const char *p = ptr[row];
        int len=0; while(p[len]) len++;
        for(int col=0; col<len; col++){
            if (p[col]=='X') {
                /* border if neighbor not X */
                int up = (row>0 && col < (int)sizeof(ptr[0]) && ptr[row-1][col]=='X');
                (void)up;
            }
        }
    }
    /* (outline pass removed for safety) */
}

static void draw_menu(void){
    if (!menu_open) return;
    int mx=8, my=MENUBAR_H+2, mw=180, mh=192;
    int off = menu_anim * 6;
    int aoff = my - off;
    if (aoff < -mh) return;
    draw_shadow(mx, aoff, mw, mh, 8);
    fill_round_rect_i(mx, aoff, mw, mh, 8, desktop_theme?0xffffff:0x1f2937);
    vga_draw_text(mx+12, aoff+10, "About CruxOS", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+34, "Open Terminal", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+58, "Open Files", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+82, "Open Sombra", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+106, "Toggle Theme", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+130, "Shut Down", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+154, "Close Menu", C_MUTED(), 1);
    if (menu_anim > 0) menu_anim--;
}


static void draw_context(void){
    if (!ctx_open) return;
    int mw=170, mh=96;
    draw_shadow(ctx_x,ctx_y,mw,mh,8);
    fill_round_rect_i(ctx_x,ctx_y,mw,mh,8, desktop_theme?0xffffff:0x1f2937);
    vga_draw_text(ctx_x+12, ctx_y+10, "Open Terminal", C_TEXT(), 1);
    vga_draw_text(ctx_x+12, ctx_y+34, "Open Activity", C_TEXT(), 1);
    vga_draw_text(ctx_x+12, ctx_y+58, "Toggle Theme", C_MUTED(), 1);
}

static int new_window(const char *title, int x, int y, int w, int h, int app) {
    if (nwin >= MAXW) return -1;
    Window *wn = &wins[nwin];
    wn->x=x; wn->y=y; wn->w=w; wn->h=h;
    wn->ox=x; wn->oy=y; wn->ow=w; wn->oh=h;
    int i=0; while (title[i] && i<31) { wn->title[i]=title[i]; i++; } wn->title[i]=0;
    wn->visible=1; wn->minimized=0; wn->maximized=0;
    wn->focused=0; wn->dragging=0; wn->resizing=0;
    wn->open_anim=10; wn->close_anim=0; wn->min_anim=0; wn->restore_anim=0; wn->dox=0; wn->doy=0; wn->app=app;
    wn->workspace = current_workspace;
    return nwin++;
}

static int cascade_slot = 0;
void desktop_focus(int idx);
static void desktop_open_app(int app, const char *label){
    for(int j=0;j<nwin;j++){
        if (wins[j].app == app){
            current_workspace = wins[j].workspace;
            if (!wins[j].visible) {
                /* cascade position on first open */
                int base_x = 120 + (cascade_slot % 6) * 28;
                int base_y = 90 + (cascade_slot % 6) * 28;
                if (base_x + wins[j].w > W - 20) base_x = 80;
                if (base_y + wins[j].h > H - DOCK_H - 40) base_y = 70;
                wins[j].x = base_x; wins[j].y = base_y;
                cascade_slot++;
            }
            wins[j].visible = 1;
            wins[j].minimized = 0;
            wins[j].restore_anim = 10;
            wins[j].open_anim = 10;
            desktop_focus(j);
            if (label) desktop_toast(label);
            return;
        }
    }
}

void desktop_init(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    mouse_set_bounds(W, H);
    mouse_x = W/2; mouse_y = H/2;
    for (int r=0;r<TROWS;r++) for(int c=0;c<TCOLS;c++) term_grid[r][c]=' ';
    new_window("Terminal", 120, 90, 520, 360, 0);
    new_window("About CruxOS", 360, 140, 320, 240, 1);
    new_window("Activity", 220, 160, 340, 260, 2);
    new_window("Sombra", 160, 200, 340, 260, 4);
    new_window("Files", 260, 120, 440, 440, 5);
    new_window("Browser", 140, 100, 560, 380, 6);
    new_window("Settings", 280, 150, 400, 320, 7);
    new_window("Music", 200, 180, 420, 300, 8);
    new_window("Notes", 320, 120, 400, 340, 9);
    new_window("Clock", 360, 200, 280, 220, 10);
    files_dir = vfs_root();
    files_content[0] = 0;
    /* clean boot: no windows open */
    for (int i=0;i<nwin;i++) { wins[i].visible = 0; wins[i].focused = 0; wins[i].open_anim = 0; }
    focused_win = -1;
    cascade_slot = 0;
    desktop_on = 1;
}

void desktop_boot_splash(int step, int total) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    /* gradient background */
    for (int y=0;y<H;y++) {
        uint32_t c = lerp_color(0x0a0f1f, 0x1a2744, y, H);
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    vga_draw_text((W-6*8*4)/2, H/2 - 70, "CruxOS", 0x60a5fa, 4);
    vga_draw_text((W-200)/2, H/2 - 10, "Booting kernel...", 0x94a3b8, 1);
    int bw = W*2/3; int bh = 16;
    int bx = (W-bw)/2; int by = H/2 + 30;
    vga_fill_rect(bx, by, bw, bh, 0x1e293b);
    int fill = (total>0) ? (bw*step/total) : 0;
    vga_fill_rect(bx, by, fill, bh, 0x2563eb);
    for (int i=0;i<bw;i++){ vga_put_px(bx+i,by,0x2563eb); vga_put_px(bx+i,by+bh-1,0x2563eb);}
    for (int i=0;i<bh;i++){ vga_put_px(bx,by+i,0x2563eb); vga_put_px(bx+bw-1,by+i,0x2563eb);}
    vga_flush();
}

int desktop_active(void) { return desktop_on; }
void desktop_set_active(int v) { desktop_on = v; if (v) desktop_render(); }

void desktop_render(void) {
    uint64_t _rs = pit_ticks();
    last_render_start = _rs;
    if (last_input_tick > last_render) {
        int lat = (int)(_rs - last_input_tick);
        if (lat < 0) lat = 0;
        last_input_latency_ticks = lat;
    }
    fps_frame_count++;
    if (fps_window_start == 0) fps_window_start = pit_ticks();
    {
        uint64_t nowt = pit_ticks();
        uint64_t el = nowt - fps_window_start;
        if (el >= 100) {
            fps_current = (fps_frame_count * 100) / (int)(el > 0 ? el : 1);
            if (fps_current < 1) fps_current = 1;
            if (fps_current > 999) fps_current = 999;
            fps_frame_count = 0;
            fps_window_start = nowt;
        }
    }
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    draw_wallpaper();
    draw_menubar();
    /* z-order: draw minimized-to-dock? no */
    for (int i=0;i<nwin;i++) {
        if (!wins[i].visible || wins[i].minimized) continue;
        if (wins[i].workspace != current_workspace) continue;
        draw_window(&wins[i]);
    }
    draw_dock();
    draw_menu();
    draw_context();
    if (sw_overlay_frames > 0) {
        /* switcher overlay */
        int n = 0; int idxs[MAXW];
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized) idxs[n++] = i;
        int bw = 320, bh = 40 + n * 34;
        int bx = (W - bw) / 2, by = (H - bh) / 2;
        fill_round_rect_blend_i(bx - 4, by - 4, bw + 8, bh + 8, 16, 0x000000, 120);
        fill_round_rect_i(bx, by, bw, bh, 14, desktop_theme ? 0xf5f5f7 : 0x1f2937);
        vga_draw_text(bx + 16, by + 10, "Switch window (F1/Alt+Tab)", C_MUTED(), 1);
        for (int i = 0; i < n; i++) {
            int iy = by + 34 + i * 34;
            int sel = (idxs[i] == sw_overlay_sel);
            if (sel) fill_round_rect_i(bx + 8, iy - 4, bw - 16, 28, 8, C_TITLEACT());
            vga_draw_text(bx + 16, iy + 2, wins[idxs[i]].title, sel ? C_TEXT() : C_MUTED(), 1);
        }
        sw_overlay_frames--;
    }
    /* toast */
    if (toast_dur > 0) {
        uint64_t now = pit_ticks();
        int elapsed = (int)(now - toast_start);
        if (elapsed >= toast_dur) { toast_dur = 0; }
        else {
            int a = 255 - (elapsed * 255 / toast_dur);
            if (a < 0) a = 0;
            int tw = 220, th = 36;
            int tx = W - tw - 20, ty = H - th - 90;
            fill_round_rect_blend_i(tx, ty, tw, th, 10, desktop_theme ? 0x1f2937 : 0xf5f5f7, (uint8_t)(a * 200 / 255));
            vga_draw_text(tx + 12, ty + 10, toast_msg, desktop_theme ? 0xf5f5f7 : 0x1f2937, 1);
        }
    }
    /* spotlight search overlay */
    if (spotlight_open) {
        if (spotlight_anim > 0) spotlight_anim--;
        int sa = 10 - spotlight_anim;
        int syoff = (10 - sa) * 3;
        /* dim background */
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t c = vga_get_px(x, y);
                int r = ((c >> 16) & 0xFF) * 6 / 10;
                int g = ((c >> 8) & 0xFF) * 6 / 10;
                int b = (c & 0xFF) * 6 / 10;
                vga_put_px(x, y, ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
            }
        int bw = 520, bh = 56;
        int bx = (W - bw) / 2, by = H / 4 - syoff;
        fill_round_rect_blend_i(bx - 6, by - 6, bw + 12, bh + 12, 16, 0x000000, 140);
        fill_round_rect_i(bx, by, bw, bh, 12, desktop_theme ? 0xffffff : 0x1f2937);
        /* search icon */
        draw_circle(bx + 24, by + 28, 10, 0x94a3b8);
        draw_circle(bx + 24, by + 28, 6, desktop_theme ? 0xffffff : 0x1f2937);
        vga_draw_text(bx + 44, by + 18, spotlight_buf, C_TEXT(), 2);
        /* blinking cursor */
        if ((pit_ticks() / 50) % 2 == 0) {
            int cxp = bx + 44 + spotlight_len * 16;
            vga_fill_rect(cxp, by + 16, 2, 32, C_ACCENT());
        }
        /* hint */
        vga_draw_text(bx + 16, by + bh + 8, "Type to search apps and files. Esc to close.", C_MUTED(), 1);
        /* results */
        int ry = by + bh + 30;
        const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser", "Settings", "Music", "Notes", "Clock"};
        int appids[] = {0,1,2,5,4,6,7,8,9,10};
        int apps_n = 10;
        for (int i = 0; i < apps_n; i++) {
            /* filter */
            int match = 1;
            if (spotlight_len > 0) {
                match = 0;
                /* simple substring match (case-insensitive-ish) */
                int j = 0, k = 0;
                while (apps[i][j] && spotlight_buf[k]) {
                    char a = apps[i][j]; if (a >= 'A' && a <= 'Z') a += 32;
                    char b = spotlight_buf[k]; if (b >= 'A' && b <= 'Z') b += 32;
                    if (a == b) { k++; }
                    j++;
                    if (k == spotlight_len) { match = 1; break; }
                }
                if (k != spotlight_len) match = 0;
            }
            if (!match) continue;
            fill_round_rect_i(bx, ry, bw, 28, 8, desktop_theme ? 0xf1f5f9 : 0x334155);
            vga_draw_text(bx + 16, ry + 6, apps[i], C_TEXT(), 1);
            ry += 32;
        }
    }
    /* control center panel */
    if (cc_open) {
        if (cc_anim > 0) cc_anim--;
        int ca = 10 - cc_anim;
        int slide = (10 - ca) * 4;
        int pw = 260, ph = 320;
        int px = W - pw - 12, py = MENUBAR_H + 8 - slide;
        fill_round_rect_blend_i(px - 4, py - 4, pw + 8, ph + 8, 14, 0x000000, 140);
        fill_round_rect_i(px, py, pw, ph, 12, desktop_theme ? 0xffffff : 0x1f2937);
        vga_draw_text(px + 16, py + 12, "Control Center", C_TEXT(), 2);
        /* toggles */
        int ty = py + 56;
        /* Theme */
        vga_draw_text(px + 16, ty + 4, "Dark / Light theme", C_MUTED(), 1);
        fill_round_rect_i(px + pw - 60, ty, 48, 24, 12, desktop_theme ? 0x2563eb : 0x475569);
        draw_circle(px + pw - 60 + (desktop_theme ? 36 : 12), ty + 12, 8, 0xffffff);
        ty += 44;
        /* Wallpaper */
        vga_draw_text(px + 16, ty + 4, "Wallpaper", C_MUTED(), 1);
        char wbuf[16]; int wi = 0; wbuf[wi++] = '0' + (current_wp % 10); wbuf[wi] = 0;
        vga_draw_text(px + pw - 40, ty + 4, wbuf, C_TEXT(), 1);
        ty += 44;
        /* WiFi (decorative) */
        vga_draw_text(px + 16, ty + 4, "WiFi", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "On", 0x22c55e, 1);
        ty += 44;
        /* Battery (decorative) */
        vga_draw_text(px + 16, ty + 4, "Battery", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "100%", 0x22c55e, 1);
        ty += 44;
        /* Focus / notifications (decorative) */
        vga_draw_text(px + 16, ty + 4, "Do Not Disturb", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "Off", C_MUTED(), 1);
    }

    /* phase 25: mission control overlay */
    if (mc_open) {
        if (mc_anim > 0) mc_anim--;
        int a = 10 - mc_anim; /* 0..10 */
        /* dim (fade in) */
        int dim = 5 + (5 * (10 - a)) / 10; /* 10..5 */
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
            uint32_t c = vga_get_px(x,y);
            int r=((c>>16)&0xFF)*dim/10, g=((c>>8)&0xFF)*dim/10, b=(c&0xFF)*dim/10;
            vga_put_px(x,y,((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b);
        }
        int slide = (10 - a) * 2;
        vga_draw_text(W/2-80, 16 - slide, "Mission Control", C_TEXT(), 2);
        /* workspace tabs */
        for (int ws=0; ws<WORKSPACE_COUNT; ws++) {
            int tx = W/2 - (WORKSPACE_COUNT*70)/2 + ws*70;
            int ty = 48;
            uint32_t col = (ws==current_workspace) ? C_ACCENT() : (desktop_theme?0xd1d5db:0x334155);
            fill_round_rect_i(tx, ty, 60, 24, 8, col);
            char lb[8]; lb[0]='D'; lb[1]='e'; lb[2]='s'; lb[3]='k'; lb[4]=' '; lb[5]='1'+ws; lb[6]=0;
            vga_draw_text(tx+8, ty+4, lb, desktop_theme?0xffffff:0xf5f5f7, 1);
        }
        /* windows */
        int cols = 4;
        int cw = (W - 80) / cols;
        int ch = 140;
        int idx = 0;
        for (int i=0;i<nwin;i++) {
            if (!wins[i].visible) continue;
            int col = idx % cols;
            int row = idx / cols;
            int bx = 40 + col*cw;
            int by = 90 + row*(ch+20);
            if (by + ch > H - 20) continue;
            draw_shadow(bx+4, by+4, cw-16, ch, 8);
            fill_round_rect_i(bx+4, by+4, cw-16, ch, 8, desktop_theme?0xffffff:0x1f2937);
            /* mini title bar */
            fill_round_rect_i(bx+4, by+4, cw-16, 22, 8, wins[i].workspace==current_workspace ? C_TITLEACT() : C_TITLE());
            vga_fill_rect(bx+4, by+4+14, cw-16, 8, wins[i].workspace==current_workspace ? C_TITLEACT() : C_TITLE());
            vga_draw_text(bx+12, by+8, wins[i].title, C_TEXT(), 1);
            char wsl[8]; wsl[0]='D'; wsl[1]='e'; wsl[2]='s'; wsl[3]='k'; wsl[4]=' '; wsl[5]='1'+wins[i].workspace; wsl[6]=0;
            vga_draw_text(bx+12, by+32, wsl, C_MUTED(), 1);
            idx++;
        }
        vga_draw_text(W/2-140, H-24, "Click a window. Esc to close.", C_MUTED(), 1);
    }

    /* phase 25: notification center panel */
    if (nc_open) {
        if (nc_anim > 0) nc_anim--;
        int na = 10 - nc_anim;
        int slide = (10 - na) * 6;
        int pw = 300, ph = H - MENUBAR_H - 20;
        int px = W - pw - 12 + slide, py = MENUBAR_H + 8;
        fill_round_rect_blend_i(px - 6, py - 6, pw + 12, ph + 12, 16, 0x000000, 160);
        fill_round_rect_i(px, py, pw, ph, 12, desktop_theme ? 0xffffff : 0x1f2937);
        vga_draw_text(px+16, py+12, "Notifications", C_TEXT(), 2);
        /* widgets */
        int ty = py + 52;
        /* Clock widget */
        fill_round_rect_i(px+12, ty, pw-24, 60, 10, desktop_theme ? 0xf1f5f9 : 0x334155);
        rtc_time_t rt; rtc_read(&rt);
        char tbuf[16]; int ti=0; int hh=rt.hour; tbuf[ti++]='0'+(hh/10); tbuf[ti++]='0'+(hh%10); tbuf[ti++]=':'; int mm=rt.minute; tbuf[ti++]='0'+(mm/10); tbuf[ti++]='0'+(mm%10); tbuf[ti]=0;
        vga_draw_text(px+24, ty+8, tbuf, C_ACCENT(), 3);
        vga_draw_text(px+24, ty+40, "Clock", C_MUTED(), 1);
        ty += 72;
        /* FPS widget */
        fill_round_rect_i(px+12, ty, pw-24, 44, 10, desktop_theme ? 0xf1f5f9 : 0x334155);
        char fbuf[24]; int fi=0; const char *fp="FPS: "; while(*fp) fbuf[fi++]=*fp++; 
        char tmp[12]; int tti=0; uint64_t v=fps_current; if(v==0) tmp[tti++]='0'; while(v>0){tmp[tti++]='0'+(v%10);v/=10;} tmp[tti]=0; for(int a=0,b=tti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;} for(int k=0;tmp[k]&&fi<22;k++) fbuf[fi++]=tmp[k]; fbuf[fi]=0;
        vga_draw_text(px+24, ty+12, fbuf, C_TEXT(), 1);
        ty += 56;
        /* RAM widget */
        fill_round_rect_i(px+12, ty, pw-24, 44, 10, desktop_theme ? 0xf1f5f9 : 0x334155);
        extern uint64_t pmm_total_frames(void); extern uint64_t pmm_used_frames(void); extern uint64_t pmm_frame_size(void);
        uint64_t used = pmm_used_frames()*pmm_frame_size()/1024;
        uint64_t total = pmm_total_frames()*pmm_frame_size()/1024;
        char rbuf[32]; int ri=0; const char *rp="RAM: "; while(*rp) rbuf[ri++]=*rp++;
        /* used */
        char ntmp[12]; int nti=0; uint64_t nv=used; if(nv==0) ntmp[nti++]='0'; while(nv>0){ntmp[nti++]='0'+(nv%10);nv/=10;} ntmp[nti]=0; for(int a=0,b=nti-1;a<b;a++,b--){char z=ntmp[a];ntmp[a]=ntmp[b];ntmp[b]=z;} for(int k=0;ntmp[k]&&ri<28;k++) rbuf[ri++]=ntmp[k];
        const char *mid=" / "; while(*mid && ri<30) rbuf[ri++]=*mid++;
        nti=0; nv=total; if(nv==0) ntmp[nti++]='0'; while(nv>0){ntmp[nti++]='0'+(nv%10);nv/=10;} ntmp[nti]=0; for(int a=0,b=nti-1;a<b;a++,b--){char z=ntmp[a];ntmp[a]=ntmp[b];ntmp[b]=z;} for(int k=0;ntmp[k]&&ri<31;k++) rbuf[ri++]=ntmp[k];
        const char *suf=" KiB"; while(*suf && ri<36) rbuf[ri++]=*suf++; rbuf[ri]=0;
        vga_draw_text(px+24, ty+12, rbuf, C_TEXT(), 1);
        ty += 56;
        /* Disk widget */
        fill_round_rect_i(px+12, ty, pw-24, 44, 10, desktop_theme ? 0xf1f5f9 : 0x334155);
        char dbuf[40]; int di=0; const char *dp = "Disk: "; while(*dp) dbuf[di++]=*dp++;
        if (ata_present()) { char mm[48]; ata_model(mm); int mi=0; while(mm[mi] && di<38) dbuf[di++]=mm[mi++]; }
        else { const char *nd="no drive"; while(*nd && di<38) dbuf[di++]=*nd++; }
        dbuf[di]=0;
        vga_draw_text(px+24, ty+12, dbuf, C_TEXT(), 1);
        ty += 56;
        /* recent toast */
        if (toast_dur > 0) {
            fill_round_rect_i(px+12, ty, pw-24, 44, 10, desktop_theme ? 0xfef3c7 : 0x3b3000);
            vga_draw_text(px+24, ty+12, toast_msg, desktop_theme ? 0x92400e : 0xfef3c7, 1);
        }
        vga_draw_text(px+16, ph+py-24, "Esc to close", C_MUTED(), 1);
    }

    draw_cursor();
    {
        int ft = (int)(pit_ticks() - last_render_start);
        if (ft < 0) ft = 0;
        frame_ticks_last = ft;
    }
    desktop_dirty = 0;
    last_render = pit_ticks();
    last_cursor_phase = (int)((pit_ticks() / 50) % 2);
    vga_flush();
}

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;
    if (mx != last_mouse_x || my != last_mouse_y) { desktop_dirty = 1; last_mouse_x = mx; last_mouse_y = my; }
    if (left) desktop_dirty = 1;

    /* dock hover grow handled in draw */

    /* dragging */
    for (int i=0;i<nwin;i++) {
        if (wins[i].dragging) {
            if (left) { wins[i].x = mx - wins[i].dox; wins[i].y = my - wins[i].doy; if (wins[i].y < MENUBAR_H) wins[i].y = MENUBAR_H; return; }
            else {
                /* snapping on release */
                Window *wn = &wins[i];
                if (wn->y <= MENUBAR_H + 8) {
                    /* maximize */
                    if (!wn->maximized) { wn->ox=wn->x; wn->oy=wn->y; wn->ow=wn->w; wn->oh=wn->h; }
                    wn->x=0; wn->y=MENUBAR_H; wn->w=W; wn->h=H-MENUBAR_H-DOCK_H-12; wn->maximized=1;
                } else if (wn->x <= 8) {
                    wn->maximized=0;
                    wn->x=0; wn->y=MENUBAR_H; wn->w=W/2; wn->h=H-MENUBAR_H-DOCK_H-12;
                } else if (wn->x + wn->w >= W - 8) {
                    wn->maximized=0;
                    wn->x=W/2; wn->y=MENUBAR_H; wn->w=W/2; wn->h=H-MENUBAR_H-DOCK_H-12;
                }
                wins[i].dragging = 0;
            }
        }
        if (wins[i].resizing) {
            if (left) {
                if (wins[i].resizing & 1) { int nw = mx - wins[i].x; if (nw < 140) nw = 140; wins[i].w = nw; }
                if (wins[i].resizing & 2) { int nh = my - wins[i].y; if (nh < 100) nh = 100; wins[i].h = nh; }
                return;
            } else { wins[i].resizing = 0; }
        }
    }

    /* click handling */
    if (left && !prev_left) {
        last_input_tick = pit_ticks();
        desktop_dirty = 1;
        /* menubar menu button */
        if (my < MENUBAR_H && mx < 70) { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; spotlight_open = 0; cc_open = 0; nc_open = 0; prev_left = left; return; }
        /* workspace / mc / nc triggers */
        if (my < MENUBAR_H && mx >= W-320 && mx < W-285) { current_workspace = (current_workspace + 1) % WORKSPACE_COUNT; desktop_toast("Workspace switched"); prev_left = left; return; }
        if (my < MENUBAR_H && mx >= W-280 && mx < W-255) { mc_open = !mc_open; if (mc_open) mc_anim = 10; nc_open = 0; cc_open = 0; spotlight_open = 0; prev_left = left; return; }
        if (my < MENUBAR_H && mx >= W-255 && mx < W-230) { nc_open = !nc_open; if (nc_open) nc_anim = 10; mc_open = 0; cc_open = 0; spotlight_open = 0; prev_left = left; return; }
        /* spotlight trigger */
        if (my < MENUBAR_H && mx >= W-230 && mx < W-195) { spotlight_open = !spotlight_open; if (spotlight_open) { spotlight_len = 0; spotlight_buf[0]=0; spotlight_anim=10; cc_open=0; mc_open=0; nc_open=0; } prev_left = left; return; }
        /* control center trigger */
        if (my < MENUBAR_H && mx >= W-160 && mx < W-80) { cc_open = !cc_open; if (cc_open) cc_anim=10; spotlight_open = 0; mc_open=0; nc_open=0; prev_left = left; return; }
        /* mission control click */
        if (mc_open) {
            /* workspace tabs */
            for (int ws=0; ws<WORKSPACE_COUNT; ws++) {
                int tx = W/2 - (WORKSPACE_COUNT*70)/2 + ws*70;
                int ty = 48;
                if (mx>=tx && mx<tx+60 && my>=ty && my<ty+24) { current_workspace = ws; desktop_toast("Workspace"); prev_left=left; return; }
            }
            /* windows */
            int cols = 4; int cw = (W - 80) / cols; int ch = 140; int idx = 0;
            for (int i=0;i<nwin;i++) {
                if (!wins[i].visible) continue;
                int col = idx % cols; int row = idx / cols;
                int bx = 40 + col*cw; int by = 90 + row*(ch+20);
                if (by + ch > H - 20) { idx++; continue; }
                if (mx>=bx+4 && mx<bx+4+cw-16 && my>=by+4 && my<by+4+ch) {
                    current_workspace = wins[i].workspace;
                    wins[i].minimized = 0; wins[i].visible = 1;
                    desktop_focus(i);
                    mc_open = 0; mc_anim = 0;
                    prev_left=left; return;
                }
                idx++;
            }
            mc_open = 0;
            prev_left = left; return;
        }
        if (nc_open) { nc_open = 0; prev_left = left; return; }
        if (menu_open) {
            /* check menu items */
            int mmx=8, mmy=MENUBAR_H+2;
            if (mx>=mmx && mx<mmx+180 && my>=mmy && my<mmy+192) {
                int idx = (my - (mmy+4)) / 24;
                if (idx==0) desktop_open_app(1, "About");
                if (idx==1) desktop_open_app(0, "Terminal");
                if (idx==2) desktop_open_app(5, "Files");
                if (idx==3) desktop_open_app(4, "Sombra");
                if (idx==4) { desktop_set_theme(!desktop_get_theme()); desktop_toast(desktop_get_theme()?"Theme: light":"Theme: dark"); }
                if (idx==5) { desktop_shutdown(); }
                menu_open = 0;
                prev_left = left; return;
            }
            menu_open = 0;
        }
        /* context menu hit? */
        if (ctx_open) {
            if (mx>=ctx_x && mx<ctx_x+170 && my>=ctx_y && my<ctx_y+96) {
                int idx = (my - (ctx_y+4)) / 24;
                if (idx==0) desktop_open_app(0, "Terminal");
                if (idx==1) desktop_open_app(2, "Activity");
                if (idx==2) { desktop_set_theme(!desktop_theme); }
                ctx_open = 0;
                prev_left = left; return;
            }
            ctx_open = 0;
        }
        /* dock */
        int icons = 10;
        int slot = 58;
        int dw = icons*slot + 20;
        int ddx = (W-dw)/2; int ddy = H - DOCK_H - 6;
        for (int i=0;i<icons;i++) {
            int ix = ddx + 10 + i*slot; int iy = ddy + 10;
            if (mx>=ix-6 && mx<ix+slot-6 && my>=iy-6 && my<iy+DOCK_H) {
                /* appmap: 0,5,6,9,8,7,2,1,4,-1 */
                int apps[] = {0,5,6,9,8,7,2,1,4,-1};
                if (apps[i] >= 0) desktop_open_app(apps[i], 0);
                else { for(int j=0;j<nwin;j++) if(!wins[j].minimized) wins[j].min_anim=10; }
                prev_left = left; return;
            }
        }
        /* windows */
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
            if (wins[i].workspace != current_workspace) continue;
            if (mx>=wins[i].x && my>=wins[i].y && mx<wins[i].x+wins[i].w && my<wins[i].y+wins[i].h) { hit=i; break; }
        }
        if (hit>=0) {
            /* bring to front */
            Window tmp = wins[hit];
            for (int k=hit;k<nwin-1;k++) wins[k]=wins[k+1];
            wins[nwin-1]=tmp;
            /* recompute focused_win index */
            focused_win = nwin-1;
            for (int j=0;j<nwin;j++) wins[j].focused = (j==focused_win);
            Window *wn = &wins[focused_win];
            int bx = wn->x + 10;
            int by = wn->y + (TITLE_H-BTN)/2;
            /* buttons */
            if (my < wn->y + TITLE_H) {
                if (mx>=bx && mx<bx+BTN && my>=by && my<by+BTN) { wn->close_anim = 10; prev_left=left; return; }
                if (mx>=bx+BTN+8 && mx<bx+BTN+8+BTN && my>=by && my<by+BTN) { wn->min_anim = 10; prev_left=left; return; }
                if (mx>=bx+2*(BTN+8) && mx<bx+2*(BTN+8)+BTN && my>=by && my<by+BTN) {
                    if (!wn->maximized) { wn->ox=wn->x; wn->oy=wn->y; wn->ow=wn->w; wn->oh=wn->h; wn->x=0; wn->y=MENUBAR_H; wn->w=W; wn->h=H-MENUBAR_H-DOCK_H-12; wn->maximized=1; }
                    else { wn->x=wn->ox; wn->y=wn->oy; wn->w=wn->ow; wn->h=wn->oh; wn->maximized=0; }
                    prev_left=left; return;
                }
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
                if (wn->app == 5) {
                        int base_y = wn->y + TITLE_H + 10 + 32;
                        int idx = (my - base_y) / 16;
                        if (idx >= 0) {
                            if (files_dir && files_dir != vfs_root() && idx == 0) {
                                files_dir = files_dir->parent ? files_dir->parent : vfs_root();
                                files_sel = 0;
                                files_content[0] = 0;
                            } else {
                                int off = (files_dir && files_dir != vfs_root()) ? 1 : 0;
                                int i = idx - off;
                                if (i >= 0) {
                                    struct vfs_node *c = files_dir ? files_dir->child : 0;
                                    while (c && i > 0) { c = c->next; i--; }
                                    if (c) {
                                        if (c->type == 1) {
                                            files_dir = c;
                                            files_sel = 0;
                                            files_content[0] = 0;
                                        } else {
                                            files_sel = c;
                                            size_t p = 0;
                                            int bi = 0;
                                            files_content[0] = 0;
                                            for (;;) {
                                                char tmp[128];
                                                size_t pp = p;
                                                int rr = vfs_file_read(c, tmp, 127, &pp);
                                                if (rr <= 0) break;
                                                tmp[rr] = 0;
                                                for (int k = 0; k < rr && bi < 511; k++) files_content[bi++] = tmp[k];
                                                p = pp;
                                            }
                                            files_content[bi] = 0;
                                        }
                                    }
                                }
                            }
                        }
                        prev_left = left; return;
                    }
                int onR = (mx >= wn->x + wn->w - 8) && (mx < wn->x + wn->w + 4) && (my >= wn->y + 4) && (my < wn->y + wn->h - 4);
                int onB = (my >= wn->y + wn->h - 8) && (my < wn->y + wn->h + 4) && (mx >= wn->x + 4) && (mx < wn->x + wn->w - 4);
                int onC = (mx >= wn->x + wn->w - 10) && (my >= wn->y + wn->h - 10);
                if (onC) { wn->resizing = 3; }
                else if (onR || onB) { wn->resizing = (onR?1:0)|(onB?2:0); }
            }
            prev_left = left; return;
        }
        /* desktop icons */
        int ix = 24, iy = MENUBAR_H + 24;
        if (mx >= ix && mx < ix+64 && my >= iy && my < iy+80) { desktop_open_app(5, "Files"); prev_left = left; return; }
        if (mx >= ix && mx < ix+64 && my >= iy+96 && my < iy+96+80) { desktop_open_app(0, "Terminal"); prev_left = left; return; }
        /* desktop background click: context menu */
        ctx_open = 1; ctx_x = mx; ctx_y = my;
        if (ctx_x + 170 > W) ctx_x = W - 180;
        if (ctx_y + 96 > H) ctx_y = H - 100;
        menu_open = 0;
    }
    /* double click detection: open app on icon? (desktop has none) */
    prev_left = left;
}

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    last_input_tick = pit_ticks();
    desktop_dirty = 1;
    if (spotlight_open) {
        if (c == 27) { spotlight_open = 0; return; }
        if (c == '\r' || c == '\n') {
            /* launch first matching app */
            const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser", "Settings", "Music", "Notes", "Clock"};
            int appids[] = {0, 1, 2, 5, 4, 6, 7, 8, 9, 10};
            for (int i = 0; i < 10; i++) {
                int match = 1;
                if (spotlight_len > 0) {
                    match = 0; int j=0,k=0;
                    while (apps[i][j] && spotlight_buf[k]) {
                        char a=apps[i][j]; if (a>='A'&&a<='Z') a+=32;
                        char b=spotlight_buf[k]; if (b>='A'&&b<='Z') b+=32;
                        if (a==b) k++;
                        j++;
                        if (k==spotlight_len){match=1;break;}
                    }
                    if (k!=spotlight_len) match=0;
                }
                if (match) {
                    int target_app = appids[i];
                    for (int w=0; w<nwin; w++) {
                        if (wins[w].app == target_app) {
                            wins[w].visible=1; wins[w].minimized=0; wins[w].restore_anim=10;
                            desktop_focus(w);
                            desktop_toast(apps[i]);
                        }
                    }
                    break;
                }
            }
            spotlight_open = 0;
            return;
        }
        if (c == '\b') {
            if (spotlight_len > 0) { spotlight_len--; spotlight_buf[spotlight_len]=0; }
            return;
        }
        if (c >= 32 && c < 127 && spotlight_len < 62) {
            spotlight_buf[spotlight_len++] = (char)c;
            spotlight_buf[spotlight_len] = 0;
        }
        return;
    }
    if (cc_open) {
        if (c == 27) { cc_open = 0; return; }
        if (c == 't') { desktop_set_theme(!desktop_get_theme()); desktop_toast(desktop_get_theme()?"Theme: light":"Theme: dark"); }
        if (c == 'w') { current_wp = (current_wp + 1) % WP_COUNT; if (desktop_on) desktop_render(); }
        return;
    }
    if (mc_open) {
        if (c == 27) { mc_open = 0; mc_anim = 0; return; }
        if (c == '1') { current_workspace = 0; desktop_toast("Desk 1"); }
        if (c == '2') { current_workspace = 1; desktop_toast("Desk 2"); }
        if (c == '3') { current_workspace = 2; desktop_toast("Desk 3"); }
        if (c == '4') { current_workspace = 3; desktop_toast("Desk 4"); }
        return;
    }
    if (nc_open) {
        if (c == 27) { nc_open = 0; return; }
        return;
    }
    if (c == 27) { menu_open = 0; ctx_open = 0; alttab_open = 0; sw_overlay_frames = 0; mc_open=0; nc_open=0; return; }
    if (c == KEY_F1 || c == KEY_ALT_TAB) {
        /* collect visible windows */
        int idxs[MAXW]; int n = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized && wins[i].workspace == current_workspace) idxs[n++] = i;
        if (n <= 1) return;
        alttab_sel = (alttab_sel + 1) % n;
        sw_overlay_sel = idxs[alttab_sel];
        sw_overlay_frames = 40;
        desktop_focus(sw_overlay_sel);
        desktop_toast(wins[focused_win].title);
        return;
    }
    if (c == KEY_F2) {
        spotlight_open = !spotlight_open;
        if (spotlight_open) { spotlight_len = 0; spotlight_buf[0] = 0; spotlight_anim=10; cc_open = 0; menu_open = 0; mc_open=0; nc_open=0; }
        return;
    }
    if (c == KEY_F3) {
        mc_open = !mc_open; nc_open = 0; cc_open = 0; spotlight_open = 0; return;
    }
    if (c == KEY_F4) {
        nc_open = !nc_open; mc_open = 0; cc_open = 0; spotlight_open = 0; return;
    }
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
    /* keyboard menu: 'm' toggles menu (only when terminal not focused) */
    int term_focused = (focused_win >= 0 && focused_win < nwin && wins[focused_win].app == 0);
    if (!term_focused) {
        if (c == 'm') { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; }
        if (c == 'l') { desktop_set_theme(1); }
        if (c == 'd') { desktop_set_theme(0); }
    }
}

void desktop_term_putc(char c) { term_putc(c); desktop_dirty = 1; }
void desktop_focus(int idx) {
    if (idx < 0 || idx >= nwin) return;
    if (idx == nwin-1) { focused_win = idx; for (int j=0;j<nwin;j++) wins[j].focused=(j==idx); return; }
    Window tmp = wins[idx];
    for (int k=idx;k<nwin-1;k++) wins[k]=wins[k+1];
    wins[nwin-1]=tmp;
    focused_win = nwin-1;
    for (int j=0;j<nwin;j++) wins[j].focused=(j==focused_win);
}

void desktop_toast(const char *msg) {
    if (!msg) return;
    int i=0; while (msg[i] && i<63) { toast_msg[i]=msg[i]; i++; } toast_msg[i]=0;
    toast_start = pit_ticks();
    toast_dur = 180; /* ~1.8s */
    desktop_dirty = 1;
}

int desktop_fps(void) { return fps_current; }
int desktop_frame_ticks(void) { return frame_ticks_last; }
int desktop_input_latency_ticks(void) { return last_input_latency_ticks; }
void desktop_mark_dirty(void) { desktop_dirty = 1; }
int desktop_needs_render(void) {
    if (desktop_dirty) return 1;
    if (menu_anim > 0 || cc_anim > 0 || mc_anim > 0 || nc_anim > 0 || spotlight_anim > 0 || sw_overlay_frames > 0 || toast_dur > 0) return 1;
    for (int i = 0; i < nwin; i++) {
        if (wins[i].open_anim > 0 || wins[i].close_anim > 0 || wins[i].min_anim > 0 || wins[i].restore_anim > 0) return 1;
    }
    /* cursor blink phase */
    int cp = (int)((pit_ticks() / 50) % 2);
    if (cp != last_cursor_phase) return 1;
    return 0;
}

void desktop_set_wallpaper(int n) {
    if (n < 0 || n >= WP_COUNT) return;
    current_wp = n;
    if (desktop_on) desktop_render();
}
int desktop_wallpaper(void) { return current_wp; }

void desktop_shutdown(void) { __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604)); for (;;) __asm__ volatile ("hlt"); }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
int desktop_get_theme(void) { return desktop_theme; }
void desktop_draw(void) { desktop_render(); }
