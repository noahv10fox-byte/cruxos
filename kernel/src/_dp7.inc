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
                if (idx==0) desktop_open_app(1, "About");
                if (idx==1) desktop_open_app(0, "Terminal");
                if (idx==2) desktop_open_app(5, "Files");
                if (idx==3) desktop_open_app(4, "Sombra");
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
                if (idx==0) desktop_open_app(0, "Terminal");
                if (idx==1) desktop_open_app(2, "Activity");
                if (idx==2) { desktop_set_theme(!desktop_theme); }
                ctx_open = 0;
                prev_left = left; return;
            }
            ctx_open = 0;
        }
        /* dock */
        int icons = 10;
        int slot = 58;
        int dw = icons*slot + 20;
        int ddx = (W-dw)/2; int ddy = H - DOCK_H - 6;
        for (int i=0;i<icons;i++) {
            int ix = ddx + 10 + i*slot; int iy = ddy + 10;
            if (mx>=ix-6 && mx<ix+slot-6 && my>=iy-6 && my<iy+DOCK_H) {
                /* appmap: 0,5,6,9,8,7,2,1,4,-1 */
                int apps[] = {0,5,6,9,8,7,2,1,4,-1};
                if (apps[i] >= 0) desktop_open_app(apps[i], 0);
                else { for(int j=0;j<nwin;j++) if(!wins[j].minimized) wins[j].min_anim=10; }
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
