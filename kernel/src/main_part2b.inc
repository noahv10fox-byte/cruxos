static void cmd_trace(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: trace <pid>\n"); return; }
    uint32_t pid = 0;
    const char *p = arg;
    while (*p >= '0' && *p <= '9') { pid = pid*10 + (uint32_t)(*p-'0'); p++; }
    outs("trace: pid=");
    print_u64(pid);
    outs("\n");
    uint64_t n = telemetry_count();
    uint64_t found = 0;
    for (uint64_t i = 0; i < n; i++) {
        const struct telemetry_event *e = telemetry_get(i);
        if (e && e->pid == pid) { print_event(e); found++; }
    }
    outs("  total=");
    print_u64(found);
    outs("\n");
}

static void cmd_log(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: log level <n> | log save <path>\n"); return; }
    if (strncmp(arg, "level", 5) == 0) {
        const char *p = arg + 5;
        while (*p==' '||*p=='\t') p++;
        uint16_t lvl = 0;
        while (*p >= '0' && *p <= '9') { lvl = (uint16_t)(lvl*10 + (uint16_t)(*p-'0')); p++; }
        telemetry_set_level(lvl);
        outs("log level: ");
        print_u64(lvl);
        outs("\n");
    } else if (strncmp(arg, "save", 4) == 0) {
        const char *p = arg + 4;
        while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: log save <path>\n"); return; }
        if (telemetry_save(p) == 0) {
            outs("log save: "); outs(p); outs(" ok\n");
        } else {
            print_err("log save: failed\n");
        }
    } else {
        print_err("usage: log level <n> | log save <path>\n");
    }
}

static void cmd_halt(void) {
    outs("Halting...\n");
    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    for (;;) __asm__ volatile ("hlt");
}


static void cmd_sniff(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: sniff <on|off|dump|clear>\n"); return; }
    if (strcmp(arg, "on") == 0) { sniff_on(); outs("sniff: on\n"); }
    else if (strcmp(arg, "off") == 0) { sniff_off(); outs("sniff: off\n"); }
    else if (strcmp(arg, "stats") == 0) {
        uint64_t t,a,ip,ic,tc,uc; sniff_stats_get(&t,&a,&ip,&ic,&tc,&uc);
        outs("sniff: stats total="); 
        /* print */
        char tmp[32]; 
        #define PRN(v) { int ti=0; uint64_t vv=(v); if(vv==0) tmp[ti++]='0'; while(vv>0){tmp[ti++]='0'+(vv%10);vv/=10;} tmp[ti]='\0'; for(int x=0,y=ti-1;x<y;x++,y--){char z=tmp[x];tmp[x]=tmp[y];tmp[y]=z;} outs(tmp); }
        PRN(t); outs(" arp="); PRN(a); outs(" ip="); PRN(ip); outs(" icmp="); PRN(ic); outs(" tcp="); PRN(tc); outs(" udp="); PRN(uc); outs("\n");
        #undef PRN
    }
    else if (strcmp(arg, "clear") == 0) { sniff_clear(); outs("sniff: cleared\n"); }
    else if (strncmp(arg, "save", 4) == 0) {
        const char *p = arg + 4; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: sniff save <path>\n"); return; }
        if (sniff_save(p) == 0) { outs("sniff save: "); outs(p); outs(" ok\n"); }
        else print_err("sniff save: failed\n");
    }
    else if (strcmp(arg, "dump") == 0) {
        if (sniff_count() == 0) { outs("sniff: no packets\n"); return; }
        void snout(const char *t){ outs(t); outs("\n"); }
        sniff_dump_text(snout);
    } else if (strncmp(arg, "filter", 6) == 0) {
        const char *p = arg + 6; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: sniff filter <tcp|udp|icmp|ip|clear>\n"); return; }
        if (strncmp(p, "clear", 5) == 0) { sniff_set_filter(0, 0); outs("sniff: filter clear\n"); }
        else if (strncmp(p, "tcp", 3) == 0) { sniff_set_filter(6, 0); outs("sniff: filter tcp\n"); }
        else if (strncmp(p, "udp", 3) == 0) { sniff_set_filter(17, 0); outs("sniff: filter udp\n"); }
        else if (strncmp(p, "icmp", 4) == 0) { sniff_set_filter(1, 0); outs("sniff: filter icmp\n"); }
        else if (strncmp(p, "ip", 2) == 0) {
            const char *a = p + 2; while (*a==' '||*a=='\t') a++;
            if (*a) { sniff_set_filter(255, net_parse_ip(a)); outs("sniff: filter ip "); outs(a); outs("\n"); }
            else { sniff_set_filter(255, 0); outs("sniff: filter ip\n"); }
        } else print_err("usage: sniff filter <tcp|udp|icmp|ip|clear>\n");
    } else print_err("usage: sniff <on|off|dump|clear|filter ...>\n");
}
