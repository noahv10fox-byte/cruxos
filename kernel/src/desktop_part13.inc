void desktop_handle_key(int c) {
    if (!desktop_on) return;
    last_input_tick = pit_ticks();
    desktop_dirty = 1;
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
    if (mc_open) {
        if (c == 27) { mc_open = 0; mc_anim = 0; return; }
        if (c == '1') { current_workspace = 0; desktop_toast("Desk 1"); }
        if (c == '2') { current_workspace = 1; desktop_toast("Desk 2"); }
        if (c == '3') { current_workspace = 2; desktop_toast("Desk 3"); }
        if (c == '4') { current_workspace = 3; desktop_toast("Desk 4"); }
        return;
    }
    if (nc_open) {
        if (c == 27) { nc_open = 0; return; }
        return;
    }
    if (c == 27) { menu_open = 0; ctx_open = 0; alttab_open = 0; sw_overlay_frames = 0; mc_open=0; nc_open=0; return; }
    if (c == KEY_F1 || c == KEY_ALT_TAB) {
        /* collect visible windows */
        int idxs[MAXW]; int n = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized && wins[i].workspace == current_workspace) idxs[n++] = i;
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
        if (spotlight_open) { spotlight_len = 0; spotlight_buf[0] = 0; spotlight_anim=10; cc_open = 0; menu_open = 0; mc_open=0; nc_open=0; }
        return;
    }
    if (c == KEY_F3) {
        mc_open = !mc_open; nc_open = 0; cc_open = 0; spotlight_open = 0; return;
    }
    if (c == KEY_F4) {
        nc_open = !nc_open; mc_open = 0; cc_open = 0; spotlight_open = 0; return;
    }
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
    /* keyboard menu: 'm' toggles menu (only when terminal not focused) */
    int term_focused = (focused_win >= 0 && focused_win < nwin && wins[focused_win].app == 0);
    if (!term_focused) {
        if (c == 'm') { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; }
        if (c == 'l') { desktop_set_theme(1); }
        if (c == 'd') { desktop_set_theme(0); }
    }
}

void desktop_term_putc(char c) { term_putc(c); desktop_dirty = 1; }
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
    toast_dur = 1800; /* ~1.8s */
    desktop_dirty = 1;
}

int desktop_fps(void) { return fps_current; }
int desktop_frame_ticks(void) { return frame_ticks_last; }
int desktop_input_latency_ticks(void) { return last_input_latency_ticks; }
void desktop_mark_dirty(void) { desktop_dirty = 1; }
int desktop_needs_render(void) {
    if (desktop_dirty) return 1;
    if (menu_anim > 0 || cc_anim > 0 || mc_anim > 0 || nc_anim > 0 || spotlight_anim > 0 || sw_overlay_frames > 0 || toast_dur > 0) return 1;
    for (int i = 0; i < nwin; i++) {
        if (wins[i].open_anim > 0 || wins[i].close_anim > 0 || wins[i].min_anim > 0 || wins[i].restore_anim > 0) return 1;
    }
    /* cursor blink phase */
    int cp = (int)((pit_ticks() / 50) % 2);
    if (cp != last_cursor_phase) return 1;
    return 0;
}

void desktop_set_wallpaper(int n) {
    if (n < 0 || n >= WP_COUNT) return;
    current_wp = n;
    if (desktop_on) desktop_render();
}

