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
    return nwin++;
}

void desktop_init(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    mouse_set_bounds(W, H);
    mouse_x = W/2; mouse_y = H/2;
    for (int r=0;r<TROWS;r++) for(int c=0;c<TCOLS;c++) term_grid[r][c]=' ';
    new_window("Terminal", 60, 80, 520, 360, 0);
    new_window("About CruxOS", 620, 100, 320, 240, 1);
    new_window("Activity", 620, 360, 320, 240, 2);
    new_window("Sombra", 60, 460, 340, 260, 4);
    new_window("Files", 360, 120, 360, 300, 5);
    new_window("Browser", 120, 90, 520, 360, 6);
    files_dir = vfs_root();
    files_content[0] = 0;
    wins[0].focused = 1; focused_win = 0;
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
        int bx = (W - bw) / 2, by = H / 4;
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
        const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
        int apps_n = 6;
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
  