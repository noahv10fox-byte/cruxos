static void cmd_wallpaper(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: wallpaper <0..15>\n"); return; }
    int n=0; const char *p=arg; while (*p>='0' && *p<='9') { n=n*10+(*p-'0'); p++; }
    extern void desktop_set_wallpaper(int);
    desktop_set_wallpaper(n);
    outs("wallpaper: "); 
    char tmp[8]; int ti=0; int v=n; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs(tmp); outs("\n");
}

static void cmd_ticks(void) {
    uint64_t t = pit_ticks();
    char tmp[32]; int ti=0;
    if (t==0) tmp[ti++]='0';
    while (t>0){ tmp[ti++]='0'+(t%10); t/=10; }
    tmp[ti]='\0';
    for (int a=0,b=ti-1;a<b;a++,b--){ char c=tmp[a]; tmp[a]=tmp[b]; tmp[b]=c; }
    outs("ticks=");
    outs(tmp);
    outs("\n");
}

static void cmd_tasks(void) {
    __asm__ volatile ("cli");
    outs("Tasks:\n");
    outs("  id  state    ticks  name\n");
    for (task_t *t = task_list_head(); t; t = t->next) {
        char tmp[32]; int ti=0;
        { uint64_t v=t->id; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char c=tmp[a];tmp[a]=tmp[b];tmp[b]=c;} }
        outs("  "); outs(tmp);
        const char *sn = task_state_name(t->state);
        int len = 0; while (sn[len]) len++;
        outs("  "); outs(sn);
        for (int i = len + 2; i < 9; i++) outs(" ");
        ti=0; { uint64_t v=t->ticks_used; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char c=tmp[a];tmp[a]=tmp[b];tmp[b]=c;} }
        outs(tmp);
        outs("  "); outs(t->name);
        outs("\n");
    }
    __asm__ volatile ("sti");
}


static void cmd_time(void) {
    rtc_time_t t;
    rtc_read(&t);
    /* year */
    {
        uint64_t v = t.year; char b[8]; int bi=0; if(v==0) b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b);
    }
    outs("-");
    if (t.month < 10) outs("0");
    { uint64_t v=t.month; char b[4]; int bi=0; if(v==0)b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b); }
    outs("-");
    if (t.day < 10) outs("0");
    { uint64_t v=t.day; char b[4]; int bi=0; if(v==0)b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b); }
    outs(" ");
    if (t.hour < 10) outs("0");
    { uint64_t v=t.hour; char b[4]; int bi=0; if(v==0)b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b); }
    outs(":");
    if (t.minute < 10) outs("0");
    { uint64_t v=t.minute; char b[4]; int bi=0; if(v==0)b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b); }
    outs(":");
    if (t.second < 10) outs("0");
    { uint64_t v=t.second; char b[4]; int bi=0; if(v==0)b[bi++]='0'; while(v>0){b[bi++]='0'+(v%10);v/=10;} b[bi]='\0'; for(int a=0,bb=bi-1;a<bb;a++,bb--){char c=b[a];b[a]=b[bb];b[bb]=c;} outs(b); }
    outs("\n");
}

static void cmd_rand(void) {
    uint32_t r = rng_next();
    char tmp[16]; int ti=0; uint64_t v=r; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs("rand: "); outs(tmp); outs("\n");
}
