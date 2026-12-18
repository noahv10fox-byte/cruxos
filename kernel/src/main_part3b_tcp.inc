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
