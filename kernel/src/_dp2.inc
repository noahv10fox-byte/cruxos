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
