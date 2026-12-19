                    prev_left=left; return;
                }
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
                if (wn->app == 5) {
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

