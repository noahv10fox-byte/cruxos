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
