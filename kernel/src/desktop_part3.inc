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

