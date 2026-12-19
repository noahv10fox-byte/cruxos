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

    /* phase 25: mission control overlay */
    if (mc_open) {
        if (mc_anim > 0) mc_anim--;
        int a = 10 - mc_anim; /* 0..10 */
        /* dim (fade in) */
        int dim = 5 + (5 * (10 - a)) / 10; /* 10..5 */
        for (int y=0;y<H;y++) for (int x=0;x<W;x++) {
            uint32_t c = vga_get_px(x,y);
            int r=((c>>16)&0xFF)*dim/10, g=((c>>8)&0xFF)*dim/10, b=(c&0xFF)*dim/10;
            vga_put_px(x,y,((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)b);
        }
        int slide = (10 - a) * 2;
        vga_draw_text(W/2-80, 16 - slide, "Mission Control", C_TEXT(), 2);
        /* workspace tabs */
        for (int ws=0; ws<WORKSPACE_COUNT; ws++) {
            int tx = W/2 - (WORKSPACE_COUNT*70)/2 + ws*70;
            int ty = 48;
            uint32_t col = (ws==current_workspace) ? C_ACCENT() : (desktop_theme?0xd1d5db:0x334155);
            fill_round_rect_i(tx, ty, 60, 24, 8, col);
            char lb[8]; lb[0]='D'; lb[1]='e'; lb[2]='s'; lb[3]='k'; lb[4]=' '; lb[5]='1'+ws; lb[6]=0;
            vga_draw_text(tx+8, ty+4, lb, desktop_theme?0xffffff:0xf5f5f7, 1);
        }
        /* windows */
        int cols = 4;
        int cw = (W - 80) / cols;
        int ch = 140;
        int idx = 0;
        for (int i=0;i<nwin;i++) {
            if (!wins[i].visible) continue;
            int col = idx % cols;
            int row = idx / cols;
            int bx = 40 + col*cw;
            int by = 90 + row*(ch+20);
            if (by + ch > H - 20) continue;
            draw_shadow(bx+4, by+4, cw-16, ch, 8);
            fill_round_rect_i(bx+4, by+4, cw-16, ch, 8, desktop_theme?0xffffff:0x1f2937);
            /* mini title bar */
            fill_round_rect_i(bx+4, by+4, cw-16, 22, 8, wins[i].workspace==current_workspace ? C_TITLEACT() : C_TITLE());
            vga_fill_rect(bx+4, by+4+14, cw-16, 8, wins[i].workspace==current_workspace ? C_TITLEACT() : C_TITLE());
            vga_draw_text(bx+12, by+8, wins[i].title, C_TEXT(), 1);
            char wsl[8]; wsl[0]='D'; wsl[1]='e'; wsl[2]='s'; wsl[3]='k'; wsl[4]=' '; wsl[5]='1'+wins[i].workspace; wsl[6]=0;
            vga_draw_text(bx+12, by+32, wsl, C_MUTED(), 1);
            idx++;
        }
        vga_draw_text(W/2-140, H-24, "Click a window. Esc to close.", C_MUTED(), 1);
    }

