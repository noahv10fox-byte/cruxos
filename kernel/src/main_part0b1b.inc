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

