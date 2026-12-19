    /* content */
    int cx = wx+10, cy = wy+TITLE_H+10;
    int cw = ww-20, ch = wh-TITLE_H-20;
    if (wn->app == 0) {
        /* terminal */
        vga_fill_rect(cx-4, cy-4, cw+8, ch+8, desktop_theme?0xf8fafc:0x0f172a);
        for (int rrow=0; rrow<TROWS && cy + rrow*16 < wy+wh-10; rrow++) {
            for (int cc=0; cc<TCOLS && cx + cc*8 < wx+ww-10; cc++) {
                char chh = term_grid[rrow][cc];
                if (chh && chh != ' ') {
                    char s[2]; s[0]=chh; s[1]=0;
                    vga_draw_text(cx+cc*8, cy+rrow*16, s, desktop_theme?0x111827:0x86efac, 1);
                }
            }
        }
    } else if (wn->app == 1) {
        vga_draw_text(cx, cy, "CruxOS v0.35.0", C_TEXT(), 2);
        vga_draw_text(cx, cy+44, "A small x86_64 OS.", C_MUTED(), 1);
        vga_draw_text(cx, cy+66, "Clean. Fast. Low RAM.", C_MUTED(), 1);
        vga_draw_text(cx, cy+96, "Made by Ciberespai Team", C_ACCENT(), 1);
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
        /* frame time */
        bi=0; p="frame: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)desktop_frame_ticks()*1; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        suf=" ms"; while(*suf && bi<64) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+116, buf, C_MUTED(), 1);
        /* input latency */
        bi=0; p="input lat: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)desktop_input_latency_ticks()*1; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        suf=" ms"; while(*suf && bi<64) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+138, buf, C_MUTED(), 1);
        vga_draw_text(cx, cy+160, "Telemetry: active", C_MUTED(), 1);
        vga_draw_text(cx, cy+182, "Render: time-based", C_MUTED(), 1);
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
