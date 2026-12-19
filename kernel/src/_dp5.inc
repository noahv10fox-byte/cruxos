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
    return nwin++;
}

static int cascade_slot = 0;
void desktop_focus(int idx);
static void desktop_open_app(int app, const char *label){
    for(int j=0;j<nwin;j++){
        if (wins[j].app == app){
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
    new_window("Files", 260, 120, 420, 320, 5);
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
