        int ac = scan_last_arp_count();
        for (int ai=0; ai<ac && ai<3; ai++) {
            uint32_t ip=0; uint8_t mac[6]; scan_last_arp_get(ai,&ip,mac);
            bi=0; p=" - "; while(*p) buf[bi++]=*p++;
            for(int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((ip>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]=0; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z]&&bi<60;z++) buf[bi++]=nb[z]; if(k<3) buf[bi++]='.'; }
            buf[bi]=0;
            vga_draw_text(cx, cy+114+ai*16, buf, desktop_theme?0x1f2937:0xcbd5e1, 1);
        }
        /* ports */
        bi=0; p="port results: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_port_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+168, buf, C_MUTED(), 1);
        /* list port results */
        int pc = scan_last_port_count();
        for (int pi = 0; pi < pc && pi < 6; pi++) {
            uint16_t port=0; int state=0; int rtt=0;
            scan_last_port_get(pi, &port, &state, &rtt);
            bi = 0; p = "  "; while (*p) buf[bi++]=*p++;
            char nb[8]; int ni=0; uint16_t vv=port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k=0;nb[k]&&bi<60;k++) buf[bi++]=nb[k];
            const char *st = (state==0)?" OPEN":(state==1)?" CLOSED":" FILT";
            while (*st && bi < 62) buf[bi++]=*st++;
            buf[bi]=0;
            vga_draw_text(cx, cy+186+pi*14, buf, state==0?0x22c55e:C_MUTED(), 1);
        }
    }
    else if (wn->app == 5) {
        /* Files app */
        if (!files_dir) files_dir = vfs_root();
        vga_draw_text(cx, cy, "Files", C_TEXT(), 2);
        int row = cy + 32;
        /* up entry */
        if (files_dir && files_dir != vfs_root()) {
            vga_draw_text(cx, row, "..", C_MUTED(), 1);
            row += 16;
        }
        for (struct vfs_node *c = files_dir ? files_dir->child : 0; c && row + 14 < cy + 180; c = c->next) {
            char label[40]; int li = 0;
            if (c->type == 1) {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
                label[li++] = '/';
            } else {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
            }
            label[li] = 0;
            uint32_t col = (files_sel == c) ? C_ACCENT() : (c->type == 1 ? 0xfbbf24 : C_TEXT());
            vga_draw_text(cx, row, label, col, 1);
            row += 16;
        }
        /* preview */
        int py = cy + 180;
        if (py + 16 < wy + wh - 10) {
            vga_draw_text(cx, py, "Preview:", C_MUTED(), 1);
            py += 16;
            if (files_sel && files_sel->type == 0) {
                int yy = py;
                for (int i = 0; files_content[i] && yy + 14 < wy + wh - 10; ) {
                    char line[40]; int li = 0;
                    while (files_content[i] && files_content[i] != '\n' && li < 38) line[li++] = files_content[i++];
                    line[li] = 0;
                    if (files_content[i] == '\n') i++;
                    vga_draw_text(cx, yy, line, C_TEXT(), 1);
                    yy += 14;
                }
            } else {
                vga_draw_text(cx, py, "(select a file)", C_MUTED(), 1);
            }
        }
    }
    else if (wn->app == 6) {
        /* Browser */
        vga_draw_text(cx, cy, "Crux Browser", C_TEXT(), 2);
        vga_draw_text(cx, cy+30, "Home", C_MUTED(), 1);
        vga_fill_rect(cx, cy+52, cw, 24, desktop_theme ? 0xf1f5f9 : 0x0f172a);
        vga_draw_text(cx+8, cy+56, "https://cruxos.local/", C_MUTED(), 1);
        vga_draw_text(cx, cy+90, "Quick links:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+112, "- CruxOS Home", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+130, "- Files", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+148, "- Activity", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+166, "- Terminal help", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+184, "- Google", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+202, "- Firefox", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+220, "- Tor (.onion) panel", C_ACCENT(), 1);
        vga_draw_text(cx, cy+250, "Tor-like panel: .onion not resolved in this build.", C_MUTED(), 1);
    }
    else if (wn->app == 7) {
        /* Settings */
        vga_draw_text(cx, cy, "Settings", C_TEXT(), 2);
        vga_draw_text(cx, cy+34, "Theme:", C_MUTED(), 1);
        vga_draw_text(cx+80, cy+34, desktop_theme ? "Light" : "Dark", C_ACCENT(), 1);
        vga_draw_text(cx, cy+56, "Wallpaper:", C_MUTED(), 1);
        char wbuf[8]; wbuf[0]='0'+(current_wp%10); wbuf[1]=0;
        vga_draw_text(cx+100, cy+56, wbuf, C_ACCENT(), 1);
        vga_draw_text(cx, cy+78, "User:", C_MUTED(), 1);
        vga_draw_text(cx+60, cy+78, "crux", C_ACCENT(), 1);
        vga_draw_text(cx, cy+110, "Toggle theme from dock menu or Ctrl.", C_MUTED(), 1);
        vga_draw_text(cx, cy+132, "Notifications: on", C_MUTED(), 1);
        vga_draw_text(cx, cy+154, "Sound: on", C_MUTED(), 1);
        vga_draw_text(cx, cy+176, "Language: en", C_MUTED(), 1);
    }
    else if (wn->app == 8) {
        /* Music player */
        vga_draw_text(cx, cy, "Music", C_TEXT(), 2);
        vga_draw_text(cx, cy+34, "Now playing: (none)", C_MUTED(), 1);
        vga_fill_rect(cx, cy+60, cw, 8, desktop_theme?0xe2e8f0:0x1e293b);
        vga_fill_rect(cx, cy+60, cw/3, 8, 0x2563eb);
        vga_draw_text(cx, cy+80, "[ Play ] [ Pause ] [ Next ] [ Prev ]", C_ACCENT(), 1);
        vga_draw_text(cx, cy+108, "Volume: 80%", C_MUTED(), 1);
        vga_draw_text(cx, cy+130, "Playlist:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+150, "- track01.wav", C_MUTED(), 1);
