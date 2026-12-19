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

