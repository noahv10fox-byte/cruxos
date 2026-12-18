static void cmd_write(const char *arg) {
    if (!arg || !*arg) { print_err("write: missing args\\n"); return; }
    char path[256];
    size_t i = 0;
    while (arg[i] && arg[i] != ' ' && i < 255) { path[i] = arg[i]; i++; }
    path[i] = '\0';
    const char *text = arg + i;
    while (*text == ' ') text++;
    struct vfs_node *n = vfs_ensure_file(path);
    if (!n) { print_err("write: cannot create file\\n"); return; }
    n->size = 0;
    size_t pos = 0;
    size_t tlen = strlen(text);
    char buf[512];
    size_t bl = tlen;
    if (bl > 500) bl = 500;
    for (size_t k = 0; k < bl; k++) buf[k] = text[k];
    buf[bl] = '\n';
    bl++;
    int r = vfs_file_write(n, buf, bl, &pos);
    if (r < 0) { print_err("write: failed (full?)\\n"); return; }
    outs("ok\\n");
}

static void cmd_mkdir(const char *arg) {
    if (!arg || !*arg) { print_err("mkdir: missing path\\n"); return; }
    if (vfs_mkdir(arg) != 0) { print_err("mkdir: failed\\n"); return; }
    outs("ok\\n");
}

static void cmd_rm(const char *arg) {
    if (!arg || !*arg) { print_err("rm: missing path\\n"); return; }
    if (vfs_remove(arg) != 0) { print_err("rm: failed\\n"); return; }
    outs("ok\\n");
}

static void print_tree(struct vfs_node *n, int depth) {
    for (int i = 0; i < depth; i++) outs("  ");
    outs(n->name);
    if (n->type == 1) outs("/");
    outs("\\n");
    for (struct vfs_node *c = n->child; c; c = c->next) print_tree(c, depth + 1);
}

static void cmd_tree(void) {
    print_tree(vfs_root(), 0);
}

static void print_u64(uint64_t v) {
    char tmp[32]; int ti = 0;
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp);
}

static void print_mac(const uint8_t *m) {
    for (int i = 0; i < 6; i++) {
        int d = m[i] >> 4; outc((d < 10) ? '0' + d : 'a' + d - 10);
        d = m[i] & 0xF; outc((d < 10) ? '0' + d : 'a' + d - 10);
        if (i < 5) outc(':');
    }
}

static void cmd_net(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    outs("net: link up\n");
    outs("  MAC: "); print_mac(net_mac_bytes()); outs("\n");
    outs("  IP: "); outs(net_ip_str()); outs("\n");
    outs("  TX packets: "); print_u64(net_tx_packets()); outs("\n");
    outs("  RX packets: "); print_u64(net_rx_packets()); outs("\n");
}

static void cmd_arp(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint8_t mac[6];
    uint32_t gw = net_parse_ip("10.0.2.2");
    if (net_arp_resolve(gw, mac, 200) == 0) {
        outs("arp: 10.0.2.2 -> "); print_mac(mac); outs("\n");
    } else {
        outs("arp: resolve failed\n");
    }
}

static void cmd_http(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: http get <ip> <port> <path>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    /* parse: get <ip> <port> <path> */
    if (strncmp(arg, "get", 3) == 0) {
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
        while (*p==' '||*p=='\t') p++;
        const char *path = (*p) ? p : "/";
        if (!*ipbuf || port==0) { print_err("usage: http get <ip> <port> <path>\n"); return; }
        uint32_t ip = net_parse_ip(ipbuf);
        char resp[256];
        int rtt=0;
        int headers = 0;
        /* detect trailing 'headers' token */
        const char *hp = arg;
        while (*hp) hp++;
        /* search backwards-ish: scan arg for 'headers' */
        for (const char *q = arg; *q; q++) {
            if (q[0]=='h' && q[1]=='e' && q[2]=='a' && q[3]=='d' && q[4]=='e' && q[5]=='r' && q[6]=='s') { headers = 1; break; }
        }
        int r = http_get(ip, port, path, resp, sizeof(resp), &rtt, headers);
        if (r == 0) {
            outs("http: "); outs(resp); outs(" (rtt="); 
            /* print rtt */
            char tmp[16]; int ti=0; uint64_t v=(uint64_t)rtt; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); outs(" ticks)\n");
        } else if (r == -2) {
            outs("http: timeout (no response)\n");
        } else {
            outs("http: connect failed\n");
        }
    } else {
        print_err("usage: http get <ip> <port> <path>\n");
    }
}
