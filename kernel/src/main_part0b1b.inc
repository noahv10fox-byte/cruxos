static void cmd_mem(void) {
    uint64_t total = pmm_total_frames() * pmm_frame_size();
    uint64_t used = pmm_used_frames() * pmm_frame_size();
    uint64_t free = pmm_free_frames() * pmm_frame_size();
    char buf[128];
    outs("PMM: total=");
    {
        char tmp[32]; int ti=0; uint64_t v=total;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" used=");
    {
        char tmp[32]; int ti=0; uint64_t v=used;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" free=");
    {
        char tmp[32]; int ti=0; uint64_t v=free;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" bytes\n");
    outs("Heap: total=");
    {
        char tmp[32]; int ti=0; uint64_t v=heap_total_bytes();
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" used=");
    {
        char tmp[32]; int ti=0; uint64_t v=heap_used_bytes();
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" bytes\n");
    (void)buf;
}

static void cmd_fps(void) {
    extern int desktop_fps(void);
    int f = desktop_fps();
    outs("fps: ");
    char tmp[16]; int ti=0; int v=f; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs(tmp);
    outs("\n");
}


static void cmd_disk(const char *arg) {
    while (*arg == ' ') arg++;
    if (*arg == 0 || strcmp(arg, "info") == 0) {
        if (!ata_present()) { outs("disk: no ATA drive detected\n"); return; }
        char m[48]; ata_model(m);
        outs("disk: ATA present, model: "); outs(m); outs("\n");
        uint8_t buf[512];
        if (ata_read_sector(0, buf) == 0) {
            outs("disk: sector0 sig=");
            char hex[8]; int hi=0;
            unsigned char b=buf[510]; hex[hi++]= (b>>4)<10?'0'+(b>>4):'a'+(b>>4)-10; hex[hi++]= (b&0xF)<10?'0'+(b&0xF):'a'+(b&0xF)-10; b=buf[511]; hex[hi++]= (b>>4)<10?'0'+(b>>4):'a'+(b>>4)-10; hex[hi++]= (b&0xF)<10?'0'+(b&0xF):'a'+(b&0xF)-10; hex[hi]=0;
            outs(hex); outs("\n");
        } else {
            outs("disk: read sector 0 failed\n");
        }
        return;
    }
    if (strcmp(arg, "save") == 0) {
        int r = persist_save();
        if (r == 0) outs("disk: saved VFS to disk\n");
        else outs("disk: save failed (no disk or error)\n");
        return;
    }
    if (strcmp(arg, "load") == 0) {
        int r = persist_load();
        if (r == 0) outs("disk: loaded VFS from disk\n");
        else outs("disk: load failed (no disk or no saved image)\n");
        return;
    }
    print_err("usage: disk [info|save|load]\n");
}
