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
