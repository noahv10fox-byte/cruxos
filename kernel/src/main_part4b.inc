static void cmd_crc32(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg) arg = "";
    char out[9];
    crc32_hex((const uint8_t*)arg, strlen(arg), out);
    outs("crc32: "); outs(out); outs("\n");
}

static void cmd_shadow(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: shadow <on|off>\n"); return; }
    if (strcmp(arg, "on")==0) { shadow_set(1); outs("shadow: on\n"); }
    else if (strcmp(arg, "off")==0) { shadow_set(0); outs("shadow: off\n"); }
    else print_err("usage: shadow <on|off>\n");
}

static void cmd_crypt(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    char mode[8]; int mi=0;
    const char *p = arg;
    while (*p && *p!=' ' && *p!='\t' && mi<7) mode[mi++]=*p++;
    mode[mi]='\0';
    while (*p==' '||*p=='\t') p++;
    char path[256]; int pi=0;
    while (*p && *p!=' ' && *p!='\t' && pi<255) path[pi++]=*p++;
    path[pi]='\0';
    while (*p==' '||*p=='\t') p++;
    const char *key = p;
    if (!*mode || !*path || !*key) { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    int r;
    if (strcmp(mode,"enc")==0) r = crypto_encrypt_file(path, key);
    else if (strcmp(mode,"dec")==0) r = crypto_decrypt_file(path, key);
    else { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    if (r==0) outs("crypt: ok\n"); else print_err("crypt: failed\n");
}

static void cmd_spoof(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || strncmp(arg,"arp",3)!=0) { print_err("usage: spoof arp <target> <spoofed> <count>\n"); return; }
    const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
    char tbuf[64], sbuf[64]; int i=0;
    while (*p && *p!=' ' && *p!='\t' && i<63) tbuf[i++]=*p++; tbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    i=0; while (*p && *p!=' ' && *p!='\t' && i<63) sbuf[i++]=*p++; sbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    int count=5; 
    if (*p) { count=0; while (*p>='0' && *p<='9') { count=count*10+(*p-'0'); p++; } if (count<=0) count=5; }
    if (!*tbuf || !*sbuf) { print_err("usage: spoof arp <target> <spoofed> <count>\n"); return; }
    if (!shadow_get()) { print_err("spoof: shadow mode required (shadow on)\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint32_t tip = net_parse_ip(tbuf);
    uint32_t sip = net_parse_ip(sbuf);
    int r = arp_poison(tip, sip, count);
    if (r==0) { outs("spoof: done\n"); } else print_err("spoof: failed\n");
}

static void cmd_synflood(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: synflood <ip> <port> <count>\n"); return; }
    if (!shadow_get()) { print_err("synflood: shadow mode required\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
    while (*p==' '||*p=='\t') p++;
    int count=100; if (*p) { count=0; while (*p>='0' && *p<='9') { count=count*10+(*p-'0'); p++; } if (count<=0) count=100; if (count>500) count=500; }
    if (!*ipbuf || port==0) { print_err("usage: synflood <ip> <port> <count>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    int r = syn_flood(ip, port, count);
    outs("synflood: sent "); print_u64((uint64_t)r); outs("\n");
}
