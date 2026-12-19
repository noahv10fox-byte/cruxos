  /* control center panel */
    if (cc_open) {
        int pw = 260, ph = 320;
        int px = W - pw - 12, py = MENUBAR_H + 8;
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

    draw_cursor();
    vga_flush();
}

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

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
        /* menubar menu button */
        if (my < MENUBAR_H && mx < 70) { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; spotlight_open = 0; cc_open = 0; prev_left = left; return; }
        /* spotlight trigger */
        if (my < MENUBAR_H && mx >= W-240 && mx < W-195) { spotlight_open = !spotlight_open; if (spotlight_open) { spotlight_len = 0; spotlight_buf[0]=0; cc_open=0; } prev_left = left; return; }
        /* control center trigger */
        if (my < MENUBAR_H && mx >= W-160 && mx < W-80) { cc_open = !cc_open; spotlight_open = 0; prev_left = left; return; }
        if (menu_open) {
            /* check menu items */
            int mmx=8, mmy=MENUBAR_H+2;
            if (mx>=mmx && mx<mmx+180 && my>=mmy && my<mmy+192) {
                int idx = (my - (mmy+4)) / 24;
                if (idx==0) { /* about */ for(int j=0;j<nwin;j++){ if(wins[j].app==1){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("About");} } }
                if (idx==1) { /* terminal */ for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} } }
                if (idx==2) { /* files */ for(int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} } }
                if (idx==3) { /* sombra */ for(int j=0;j<nwin;j++){ if(wins[j].app==4){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Sombra");} } }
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
                if (idx==0) { for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (idx==1) { for(int j=0;j<nwin;j++){ if(wins[j].app==2){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (idx==2) { desktop_set_theme(!desktop_theme); }
                ctx_open = 0;
                prev_left = left; return;
            }
            ctx_open = 0;
        }
        /* dock */
        int icons = 6;
        int slot = 72;
        int dw = icons*slot + 20;
        int ddx = (W-dw)/2; int ddy = H - DOCK_H - 6;
        for (int i=0;i<icons;i++) {
            int ix = ddx + 10 + i*slot; int iy = ddy + 10;
            if (mx>=ix-6 && mx<ix+slot-6 && my>=iy-6 && my<iy+DOCK_H) {
                if (i==0) { for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==1) { for(int j=0;j<nwin;j++){ if(wins[j].app==1){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==2) { for(int j=0;j<nwin;j++){ if(wins[j].app==2){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==3) { for(int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==4) { /* trash: minimize all */ for(int j=0;j<nwin;j++) if(!wins[j].minimized) wins[j].min_anim=10; }
                if (i==5) { for(int j=0;j<nwin;j++){ if(wins[j].app==4){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==6) { for(int j=0;j<nwin;j++){ if(wins[j].app==6){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                prev_left = left; return;
            }
        }
        /* windows */
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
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
                if (wn->app == 5 && my >= wn->y + TITLE_H) {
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
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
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
        if (mx >= ix && mx < ix+64 && my >= iy && my < iy+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} }
            prev_left = left; return;
        }
        if (mx >= ix && mx < ix+64 && my >= iy+96 && my < iy+96+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} }
            prev_left = left; return;
        }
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
    if (spotlight_open) {
        if (c == 27) { spotlight_open = 0; return; }
        if (c == '\r' || c == '\n') {
            /* launch first matching app */
            const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
            int appids[] = {0, 1, 2, 5, 4, 6};
            for (int i = 0; i < 6; i++) {

[read_files: showing lines 1-1070 of 1158. The window was shortened to stay under 50,000 characters. Use code_search to locate the part you need and read a window around it, or call read_files again with offset=1071 to continue.]oh; wn->maximized=0; }
                    prev_left=left; return;
                }
                if (wn->app == 5 && my >= wn->y + TITLE_H) {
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
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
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
        if (mx >= ix && mx < ix+64 && my >= iy && my < iy+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} }
            prev_left = left; return;
        }
        if (mx >= ix && mx < ix+64 && my >= iy+96 && my < iy+96+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} }
            prev_left = left; return;
        }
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
    if (spotlight_open) {
        if (c == 27) { spotlight_open = 0; return; }
        if (c == '\r' || c == '\n') {
            /* launch first matching app */
            const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
            int appids[] = {0, 1, 2, 5, 4, 6};
            for (int i = 0; i < 6; i++) {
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
    if (c == 27) { menu_open = 0; ctx_open = 0; alttab_open = 0; sw_overlay_frames = 0; return; }
    if (c == KEY_F1 || c == KEY_ALT_TAB) {
        /* collect visible windows */
        int idxs[MAXW]; int n = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized) idxs[n++] = i;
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
        if (spotlight_open) { spotlight_len = 0; spotlight_buf[0] = 0; cc_open = 0; menu_open = 0; }
        return;
    }
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
    /* keyboard menu: 'm' toggles menu */
    if (c == 'm') { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; }
    if (c == 'l') { desktop_set_theme(1); }
    if (c == 'd') { desktop_set_theme(0); }
}

void desktop_term_putc(char c) { term_putc(c); }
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
}

int desktop_fps(void) { return fps_current; }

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
