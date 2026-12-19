 Team", C_ACCENT(), 1);
    } else if (wn->app == 2) {
        vga_draw_text(cx, cy, "Activity", C_TEXT(), 1);
        char buf[72]; int bi=0;
        const char *p = "fps: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=(uint64_t)fps_current; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+28, buf, 0x22c55e, 1);
        uint64_t t = pit_ticks();
        bi=0; p="uptime ticks: "; while(*p) buf[bi++]=*p++;
        ti=0; v=t; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<68;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+50, buf, C_MUTED(), 1);
        extern uint64_t pmm_total_frames(void); extern uint64_t pmm_used_frames(void); extern uint64_t pmm_frame_size(void);
        uint64_t used = pmm_used_frames()*pmm_frame_size()/1024;
        uint64_t total = pmm_total_frames()*pmm_frame_size()/1024;
        bi=0; p="ram: "; while(*p) buf[bi++]=*p++;
        ti=0; v=used; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        const char *mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=total; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        const char *suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+72, buf, C_MUTED(), 1);
        uint64_t hu = heap_used_bytes()/1024; uint64_t ht = heap_total_bytes()/1024;
        bi=0; p="heap: "; while(*p) buf[bi++]=*p++;
        ti=0; v=hu; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=ht; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+94, buf, C_MUTED(), 1);
        vga_draw_text(cx, cy+124, "Telemetry: active", C_MUTED(), 1);
        vga_draw_text(cx, cy+146, "Render: time-based", C_MUTED(), 1);
    } else if (wn->app == 4) {
        /* Sombra toolkit */
        int sh = shadow_get();
        vga_draw_text(cx, cy, "SOMBRA", sh?0xef4444:0x94a3b8, 2);
        vga_draw_text(cx, cy+36, sh?"mode: ON":"mode: OFF", sh?0x22c55e:0xf97316, 1);
        /* sniff */
        char buf[64]; int bi=0; const char *p="sniff: "; while(*p) buf[bi++]=*p++;
        if (sniff_enabled()) { buf[bi++]='O'; buf[bi++]='N'; }
        else { buf[bi++]='O'; buf[bi++]='F'; buf[bi++]='F'; }
        buf[bi]=0;
        vga_draw_text(cx, cy+60, buf, C_MUTED(), 1);
        /* sniff count */
        bi=0; p="packets: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=sniff_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+78, buf, C_MUTED(), 1);
        /* last arp */
        bi=0; p="arp hosts: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_arp_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+96, buf, C_MUTED(), 1);
        /* show last arp host ip */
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
        for (struct vfs_node *c = files_dir ? files_dir->child : 0; c && row + 14 < wy + wh - 10; c = c->next) {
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
        int py = cy + 120;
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
        vga_draw_text(cx, cy+200, "Tor-like panel: .onion not resolved in this build.", C_MUTED(), 1);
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
       