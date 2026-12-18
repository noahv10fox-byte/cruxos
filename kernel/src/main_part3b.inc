static void cmd_tcp(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: tcp <ip> <port> <text>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++;
    ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
    while (*p==' '||*p=='\t') p++;
    const char *text = p;
    if (!*ipbuf || port==0) { print_err("usage: tcp <ip> <port> <text>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    int rtt=0;
    int r = tcp_connect(ip, port, text, strlen(text), &rtt);
    if (r==0) {
        outs("tcp: connected rtt="); print_u64((uint64_t)rtt); outs(" ticks\n");
        if (tcp_last_got_response()) outs("tcp: response received\n");
        else outs("tcp: timeout (no response)\n");
    }
    else outs("tcp: failed\n");
}

static void cmd_dns(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: dns <ip> [name] | nslookup <name>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    /* parse: optional ip then name; if first token looks like ip, use as server, else default 10.0.2.3 */
    char first[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) first[i++]=*p++; first[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint32_t server = net_parse_ip("10.0.2.3");
    const char *name = first;
    /* if first contains a dot and digits (ip-like) and there's a following token, treat first as ip */
    if (*p && (first[0]>='0' && first[0]<='9')) {
        /* check if first has 3 dots */
        int dots=0; for (int k=0; first[k]; k++) if (first[k]=='.') dots++;
        if (dots==3) { server = net_parse_ip(first); name = p; }
    }
    if (!*name) { print_err("usage: dns <ip> [name]\n"); return; }
    /* trim name */
    char nbuf[128]; int ni=0;
    while (name[ni] && name[ni]!=' ' && name[ni]!='\t' && ni<127) { nbuf[ni]=name[ni]; ni++; }
    nbuf[ni]=0;
    char resp[128]; resp[0]=0;
    int rtt=0;
    int r = dns_query(server, nbuf, resp, sizeof(resp), &rtt);
    if (r==0) {
        outs(resp); outs(" (rtt="); 
        char tmp[16]; int ti=0; uint64_t v=(uint64_t)rtt; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); outs(" ticks)\n");
    } else if (r==-2) {
        outs("dns: timeout (no response)\n");
    } else if (r==-3) {
        outs(resp); outs("\n");
    } else {
        outs("dns: query failed\n");
    }
}
