static void cmd_traceroute(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: traceroute <ip>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
    if (!*ipbuf) { print_err("usage: traceroute <ip>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    outs("traceroute: to "); outs(ipbuf); outs("\n");
    for (int hop = 1; hop <= 5; hop++) {
        uint32_t rip = 0; int rtype = -1; int rtt = 0;
        int r = net_ping_ttl(ip, (uint8_t)hop, &rtt, &rip, &rtype);
        outs("  hop ");
        char htmp[8]; int hi=0; int hv=hop; if(hv==0) htmp[hi++]='0'; while(hv>0){htmp[hi++]='0'+(hv%10);hv/=10;} htmp[hi]='\0'; for(int a=0,b=hi-1;a<b;a++,b--){char x=htmp[a];htmp[a]=htmp[b];htmp[b]=x;} outs(htmp); outs(": ");
        if (r == 0) {
            char tmp[16]; int tbi=0;
            uint32_t v=rip;
            for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((v>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z];z++) tmp[tbi++]=nb[z]; if(k<3) tmp[tbi++]='.'; }
            tmp[tbi]='\0'; outs(tmp);
            outs(" rtt="); print_u64((uint64_t)rtt); outs(" ticks\n");
            if (rip == ip) break;
        } else {
            outs("* timeout\n");
        }
    }
}

static void cmd_ports(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: ports <ip> [start-end]\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t start = 1, end = 32;
    if (*p) {
        uint16_t v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; }
        if (v>0) start=v;
        while (*p==' '||*p=='-'||*p=='\t') p++;
        v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; }
        if (v>=start) end=v;
        if (end-start > 64) end = (uint16_t)(start+64);
    }
    uint32_t ip = net_parse_ip(ipbuf);
    scan_result_t res[64];
    int nr = scan_ports(ip, start, end, res, 64);
    outs("ports: scanned "); print_u64(end-start+1); outs(" open=");
    int openn=0;
    for (int k=0;k<nr;k++) if (res[k].state==0) openn++;
    print_u64((uint64_t)openn); outs("\n");
    for (int k=0;k<nr;k++) {
        if (res[k].state==0) {
            outs("  "); print_u64(res[k].port); outs(" OPEN rtt="); print_u64((uint64_t)res[k].rtt_ticks); outs(" ticks\n");
        }
    }
    if (openn==0) outs("  (none)\n");
}

static char last_banner[256] = "(none)";

static void cmd_banner(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: banner <ip> <port> | banner show\n"); return; }
    if (strcmp(arg, "show") == 0) {
        outs("banner: "); outs(last_banner); outs("\n");
        return;
    }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
    if (!*ipbuf || port==0) { print_err("usage: banner <ip> <port>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    char buf[256]; buf[0]=0; int rtt=0;
    int r = banner_grab(ip, port, buf, sizeof(buf), &rtt);
    if (r == 0) {
        outs("banner: "); outs(buf); outs("\n");
        /* store last */
        int k=0; while (buf[k] && k<255) { last_banner[k]=buf[k]; k++; } last_banner[k]=0;
    } else {
        outs("banner: failed\n");
    }
}
