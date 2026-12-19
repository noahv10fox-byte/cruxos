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


