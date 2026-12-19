    /* click handling */
    if (left && !prev_left) {
        last_input_tick = pit_ticks();
        desktop_dirty = 1;
        /* menubar menu button */
        if (my < MENUBAR_H && mx < 70) { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; spotlight_open = 0; cc_open = 0; nc_open = 0; prev_left = left; return; }
        /* workspace / mc / nc triggers */
        if (my < MENUBAR_H && mx >= W-320 && mx < W-285) { current_workspace = (current_workspace + 1) % WORKSPACE_COUNT; desktop_toast("Workspace switched"); prev_left = left; return; }
        if (my < MENUBAR_H && mx >= W-280 && mx < W-255) { mc_open = !mc_open; if (mc_open) mc_anim = 10; nc_open = 0; cc_open = 0; spotlight_open = 0; prev_left = left; return; }
        if (my < MENUBAR_H && mx >= W-255 && mx < W-230) { nc_open = !nc_open; if (nc_open) nc_anim = 10; mc_open = 0; cc_open = 0; spotlight_open = 0; prev_left = left; return; }
        /* spotlight trigger */
        if (my < MENUBAR_H && mx >= W-230 && mx < W-195) { spotlight_open = !spotlight_open; if (spotlight_open) { spotlight_len = 0; spotlight_buf[0]=0; spotlight_anim=10; cc_open=0; mc_open=0; nc_open=0; } prev_left = left; return; }
        /* control center trigger */
        if (my < MENUBAR_H && mx >= W-160 && mx < W-80) { cc_open = !cc_open; if (cc_open) cc_anim=10; spotlight_open = 0; mc_open=0; nc_open=0; prev_left = left; return; }
        /* mission control click */
        if (mc_open) {
            /* workspace tabs */
            for (int ws=0; ws<WORKSPACE_COUNT; ws++) {
                int tx = W/2 - (WORKSPACE_COUNT*70)/2 + ws*70;
                int ty = 48;
                if (mx>=tx && mx<tx+60 && my>=ty && my<ty+24) { current_workspace = ws; desktop_toast("Workspace"); prev_left=left; return; }
            }
            /* windows */
            int cols = 4; int cw = (W - 80) / cols; int ch = 140; int idx = 0;
            for (int i=0;i<nwin;i++) {
                if (!wins[i].visible) continue;
                int col = idx % cols; int row = idx / cols;
                int bx = 40 + col*cw; int by = 90 + row*(ch+20);
                if (by + ch > H - 20) { idx++; continue; }
                if (mx>=bx+4 && mx<bx+4+cw-16 && my>=by+4 && my<by+4+ch) {
                    current_workspace = wins[i].workspace;
                    wins[i].minimized = 0; wins[i].visible = 1;
                    desktop_focus(i);
                    mc_open = 0; mc_anim = 0;
                    prev_left=left; return;
                }
                idx++;
            }
            mc_open = 0;
            prev_left = left; return;
        }
        if (nc_open) { nc_open = 0; prev_left = left; return; }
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
            if (wins[i].workspace != current_workspace) continue;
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
