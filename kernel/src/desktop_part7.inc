static int cascade_slot = 0;
void desktop_focus(int idx);
static void desktop_open_app(int app, const char *label){
    for(int j=0;j<nwin;j++){
        if (wins[j].app == app){
            current_workspace = wins[j].workspace;
            if (!wins[j].visible) {
                /* cascade position on first open */
                int base_x = 120 + (cascade_slot % 6) * 28;
                int base_y = 90 + (cascade_slot % 6) * 28;
                if (base_x + wins[j].w > W - 20) base_x = 80;
                if (base_y + wins[j].h > H - DOCK_H - 40) base_y = 70;
                wins[j].x = base_x; wins[j].y = base_y;
                cascade_slot++;
            }
            wins[j].visible = 1;
            wins[j].minimized = 0;
            wins[j].restore_anim = 10;
            wins[j].open_anim = 10;
            desktop_focus(j);
            if (label) desktop_toast(label);
            return;
        }
    }
}

void desktop_init(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    mouse_set_bounds(W, H);
    mouse_x = W/2; mouse_y = H/2;
    for (int r=0;r<TROWS;r++) for(int c=0;c<TCOLS;c++) term_grid[r][c]=' ';
    new_window("Terminal", 120, 90, 520, 360, 0);
    new_window("About CruxOS", 360, 140, 320, 240, 1);
    new_window("Activity", 220, 160, 340, 260, 2);
    new_window("Sombra", 160, 200, 340, 260, 4);
    new_window("Files", 260, 120, 440, 440, 5);
    new_window("Browser", 140, 100, 560, 380, 6);
    new_window("Settings", 280, 150, 400, 320, 7);
    new_window("Music", 200, 180, 420, 300, 8);
    new_window("Notes", 320, 120, 400, 340, 9);
    new_window("Clock", 360, 200, 280, 220, 10);
    files_dir = vfs_root();
    files_content[0] = 0;
    /* clean boot: no windows open */
    for (int i=0;i<nwin;i++) { wins[i].visible = 0; wins[i].focused = 0; wins[i].open_anim = 0; }
    focused_win = -1;
    cascade_slot = 0;
    desktop_on = 1;
}

void desktop_boot_splash(int step, int total) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    /* gradient background */
    for (int y=0;y<H;y++) {
        uint32_t c = lerp_color(0x0a0f1f, 0x1a2744, y, H);
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    vga_draw_text((W-6*8*4)/2, H/2 - 70, "CruxOS", 0x60a5fa, 4);
    vga_draw_text((W-200)/2, H/2 - 10, "Booting kernel...", 0x94a3b8, 1);
    int bw = W*2/3; int bh = 16;
    int bx = (W-bw)/2; int by = H/2 + 30;
    vga_fill_rect(bx, by, bw, bh, 0x1e293b);
    int fill = (total>0) ? (bw*step/total) : 0;
    vga_fill_rect(bx, by, fill, bh, 0x2563eb);
    for (int i=0;i<bw;i++){ vga_put_px(bx+i,by,0x2563eb); vga_put_px(bx+i,by+bh-1,0x2563eb);}
    for (int i=0;i<bh;i++){ vga_put_px(bx,by+i,0x2563eb); vga_put_px(bx+bw-1,by+i,0x2563eb);}
    vga_flush();
}

int desktop_active(void) { return desktop_on; }
void desktop_set_active(int v) { desktop_on = v; if (v) desktop_render(); }

