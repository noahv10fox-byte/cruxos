static void cmd_arp_table(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    void cb(const char *t){ outs(t); outs("\n"); }
    arp_table_print(cb);
}

static void cmd_sombra_status(void) {
    void cb(const char *t){ outs(t); outs("\n"); }
    sombra_status_print(cb);
}

static void cmd_ping(const char *arg) {
    if (!arg || !*arg) { print_err("usage: ping <ip>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint32_t ip = net_parse_ip(arg);
    int rtt = 0;
    int r = net_ping(ip, &rtt);
    if (r == 0) {
        outs("ping: reply from "); outs(arg); outs(" rtt="); print_u64((uint64_t)rtt); outs(" ticks\n");
    } else if (r == -2) {
        outs("ping: send failed\n");
    } else {
        outs("ping: timeout\n");
    }
    desktop_toast("ping done");
}

static void cmd_udp(const char *arg) {
    if (!arg || !*arg) { print_err("usage: udp <ip> <port> <text>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i = 0;
    const char *p = arg;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != ' ' && *p != '\t' && i < 63) ipbuf[i++] = *p++;
    ipbuf[i] = '\0';
    while (*p == ' ' || *p == '\t') p++;
    uint16_t port = 0;
    while (*p >= '0' && *p <= '9') { port = (uint16_t)(port * 10 + (uint16_t)(*p - '0')); p++; }
    while (*p == ' ' || *p == '\t') p++;
    const char *text = p;
    if (!*ipbuf || port == 0) { print_err("usage: udp <ip> <port> <text>\n"); return; }

    uint32_t ip = net_parse_ip(ipbuf);
    size_t tlen = strlen(text);
    int sr = net_udp_send(ip, port, 1234, text, tlen);
    if (sr < 0) { outs("udp: send failed\n"); return; }
    outs("udp: sent "); print_u64(tlen); outs(" bytes to "); outs(ipbuf); outs("\n");

    char rxbuf[512];
    int n = net_udp_recv(1234, rxbuf, sizeof(rxbuf) - 1, 1000);
    if (n >= 0) {
        rxbuf[n] = '\0';
        outs("udp: reply: "); outs(rxbuf); outs("\n");
    } else {
        outs("udp: no reply\n");
    }
}

static void print_event(const struct telemetry_event *e) {
    outs("  #");
    { char tmp[32]; int ti=0; uint64_t v=e->seq; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(" t=");
    { char tmp[32]; int ti=0; uint64_t v=e->tick; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(" ");
    outs(telemetry_type_name(e->type));
    outs(" pid=");
    { char tmp[32]; int ti=0; uint64_t v=e->pid; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    if (e->data[0]) { outs(" data="); outs(e->data); }
    outs("\n");
}

static void cmd_events(void) {
    uint64_t n = telemetry_count();
    outs("events: ");
    print_u64(n);
    outs(" (level=");
    { char tmp[8]; int ti=0; uint64_t v=telemetry_get_level(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(")\n");
    uint64_t show = n < 32 ? n : 32;
    uint64_t start = n - show;
    for (uint64_t i = start; i < n; i++) {
        const struct telemetry_event *e = telemetry_get(i);
        if (e) print_event(e);
    }
}
