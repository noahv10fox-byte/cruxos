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

static void cmd_aes(const char *arg) {
    (void)arg;
    if (aes_self_test()) outs("aes: self-test OK (AES-128)\n");
    else print_err("aes: self-test FAILED\n");
}

/* firewall */
static int fw_enabled = 0;
#define FW_MAX 16
static int fw_port[FW_MAX];
static int fw_allow[FW_MAX];
static int fw_count = 0;

static void cmd_fw(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: fw <on|off|add allow|block <port>|list|clear>\n"); return; }
    if (strcmp(arg, "on")==0) { fw_enabled=1; outs("fw: on\n"); return; }
    if (strcmp(arg, "off")==0) { fw_enabled=0; outs("fw: off\n"); return; }
    if (strcmp(arg, "list")==0) {
        outs("fw rules:\n");
        for (int i=0;i<fw_count;i++) {
            outs("  "); outs(fw_allow[i]?"allow":"block"); outs(" port ");
            /* print port */
            char tmp[8]; int ti=0; int v=fw_port[i]; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0';
            for (int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;}
            outs(tmp); outs("\n");
        }
        outs(fw_enabled?"  (enabled)\n":"  (disabled)\n");
        return;
    }
    if (strcmp(arg, "clear")==0) { fw_count=0; outs("fw: cleared\n"); return; }
    if (strncmp(arg, "add ", 4)==0) {
        const char *p = arg+4; while (*p==' '||*p=='\t') p++;
        int allow = 0;
        if (strncmp(p, "allow", 5)==0) { allow=1; p+=5; }
        else if (strncmp(p, "block", 5)==0) { allow=0; p+=5; }
        else { print_err("usage: fw add <allow|block> <port>\n"); return; }
        while (*p==' '||*p=='\t') p++;
        int port=0; while (*p>='0' && *p<='9') { port=port*10+(*p-'0'); p++; }
        if (port<=0 || port>65535) { print_err("fw: bad port\n"); return; }
        if (fw_count >= FW_MAX) { print_err("fw: full\n"); return; }
        fw_port[fw_count]=port; fw_allow[fw_count]=allow; fw_count++;
        outs("fw: added\n");
        return;
    }
    print_err("usage: fw <on|off|add allow|block <port>|list|clear>\n");
}

/* login / users */
static char current_user[32] = "root";

static void cmd_useradd(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: useradd <name>\n"); return; }
    /* store in /etc/passwd */
    struct vfs_node *f = vfs_ensure_file("/etc/passwd");
    if (!f) { print_err("useradd: failed\n"); return; }
    size_t pos = f->size;
    /* ensure newline */
    if (f->size > 0 && f->data[f->size-1] != '\n') { char c='\n'; vfs_file_write(f,&c,1,&pos); }
    size_t nl = strlen(arg);
    /* write name + newline (skip rest) */
    char name[32]; size_t ni=0;
    while (arg[ni] && arg[ni]!=' ' && ni<31) { name[ni]=arg[ni]; ni++; } name[ni]='\0';
    vfs_file_write(f, name, strlen(name), &pos);
    char c='\n'; vfs_file_write(f,&c,1,&pos);
    outs("useradd: ok\n");
}

static void cmd_login(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: login <user>\n"); return; }
    char name[32]; size_t ni=0;
    while (arg[ni] && arg[ni]!=' ' && ni<31) { name[ni]=arg[ni]; ni++; } name[ni]='\0';
    /* check passwd */
    struct vfs_node *f = vfs_resolve("/etc/passwd");
    int found = 0;
    if (f && f->data) {
        size_t i=0;
        while (i < f->size) {
            char line[32]; size_t li=0;
            while (i < f->size && f->data[i] != '\n' && li < 31) line[li++] = (char)f->data[i++];
            line[li]='\0';
            if (i < f->size && f->data[i]=='\n') i++;
            if (strcmp(line, name)==0) { found=1; break; }
        }
    }
    if (!found && strcmp(name, "root")!=0) { print_err("login: unknown user\n"); return; }
    /* set current user */
    size_t i=0; while (name[i] && i<31) { current_user[i]=name[i]; i++; } current_user[i]='\0';
    outs("login: "); outs(current_user); outs("\n");
}

static void cmd_whoami2(void) { outs(current_user); outs("\n"); }
