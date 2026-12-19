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

static Window wins[MAXW];
static int nwin = 0;
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;
static uint64_t last_render = 0;
/* fps */
static uint64_t fps_window_start = 0;
static int fps_frame_count = 0;
static int fps_current = 0;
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
    int appmap[] = {0,5,6,9,8,7,2,1,4,-1};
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
        int grow = 0;
        int center = ix + 26;
        int dist = mouse_x - center;
        if (dist < 0) dist = -dist;
        if (mouse_y >= dy && mouse_y < dy + DOCK_H + 10) {
            if (dist < 46) {
                /* ease-out: larger near center, smooth falloff */
                int d = dist;
                int base = 46 - d;
                grow = (base * base) / 150;
                if (grow > 16) grow = 16;
            }
        }
        /* neighbor influence (macOS style) */
        if (mouse_y >= dy && mouse_y < dy + DOCK_H + 10) {
            int ndist = dist - 72;
            if (ndist < 0) ndist = -ndist;
            if (ndist < 72) {
                int add = (72 - ndist) / 12;
                if (add > 6) add = 6;
                grow += add;
                if (grow > 18) grow = 18;
            }
        }
        int bx = ix - grow/2;
        int by = iy - grow;
        int bsz = 52 + grow;
        fill_round_rect_blend_i(bx, by, bsz, bsz, 12, 0xffffff, desktop_theme?60:20);
        int kind = (i==4)?3:(i==5)?5:(i==3)?4:(i==6)?6:i;
        draw_icon(kind, bx+2, by+2, bsz-4);
        /* running indicator */
        int running = 0;
        int appid = (i==0)?0:(i==1)?1:(i==2)?2:(i==3)?5:(i==4)?-1:(i==5)?4:(i==6)?6:-1;
        if (appid >= 0) for(int w=0;w<nwin;w++) if(wins[w].visible && !wins[w].minimized && wins[w].app==appid) running=1;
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
        vga_draw_text(cx, cy, "CruxOS v0.28.0", C_TEXT(), 2);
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
        vga_draw_text(cx, cy+124, "Telemetry: active", C_MUTED(), 1);
        vga_draw_text(cx, cy+146, "Render: time-based", C_MUTED(), 1);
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
        for (struct vfs_node *c = files_dir ? files_dir->child : 0; c && row + 14 < wy + wh - 10; c = c->next) {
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
        int py = cy + 120;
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
        vga_fill_rect(cx, cy+52, cw, 24, desktop_theme ? 0xf1f59 : 0x0f172a);
        vga_draw_text(cx+8, cy+56, "https://cruxos.local/", C_MUTED(), 1);
        vga_draw_text(cx, cy+90, "Quick links:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+112, "- CruxOS Home", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+130, "- Files", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+148, "- Activity", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+166, "- Terminal help", C_ACCENT(), 1);
        vga_draw_text(cx, cy+200, "Tor-like panel: .onion not resolved in this build.", C_MUTED(), 1);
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
