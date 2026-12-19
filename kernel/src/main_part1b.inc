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

static void crux_ensure_dirs(void) {
    vfs_mkdir("/etc/crux");
    vfs_mkdir("/packages");
    struct vfs_node *idx = vfs_ensure_file("/etc/crux/index.txt");
    if (idx && idx->size == 0) {
        const char *d = "bash 5.2 1MB shell\n"
                        "coreutils 9.4 2MB core utilities\n"
                        "vim 9.1 3MB editor\n"
                        "gcc 13.2 50MB compiler\n";
        size_t pos = 0; vfs_file_write(idx, d, strlen(d), &pos);
    }
    vfs_ensure_file("/etc/crux/installed.txt");
}

static int crux_is_installed(const char *name) {
    struct vfs_node *f = vfs_resolve("/etc/crux/installed.txt");
    if (!f || !f->data) return 0;
    /* search token */
    size_t i = 0;
    while (i < f->size) {
        /* read a line */
        char line[64]; size_t li = 0;
        while (i < f->size && f->data[i] != '\n' && li < 63) line[li++] = (char)f->data[i++];
        line[li] = '\0';
        if (i < f->size && f->data[i] == '\n') i++;
        /* compare first token */
        char tok[32]; size_t ti=0;
        while (line[ti] && line[ti]!=' ' && ti<31) { tok[ti]=line[ti]; ti++; } tok[ti]='\0';
        if (strcmp(tok, name)==0) return 1;
    }
    return 0;
}

static void crux_mark_installed(const char *name, int on) {
    /* rebuild installed.txt simply: append on install, filter on remove not fully; do append/remove via rewrite */
    struct vfs_node *f = vfs_ensure_file("/etc/crux/installed.txt");
    if (!f) return;
    /* read current */
    char buf[1024]; size_t n = 0;
    if (f->data && f->size < 1023) { for (size_t _i=0;_i<f->size;_i++) buf[_i]=f->data[_i]; n = f->size; }
    buf[n] = '\0';
    if (on) {
        /* append name if not present */
        if (crux_is_installed(name)) return;
        size_t pos = f->size;
        size_t nl = strlen(name);
        /* ensure newline */
        if (n > 0 && buf[n-1] != '\n') { char c='\n'; vfs_file_write(f,&c,1,&pos); }
        vfs_file_write(f, name, nl, &pos);
        char c='\n'; vfs_file_write(f,&c,1,&pos);
    } else {
        /* rewrite without name */
        char out[1024]; size_t o=0; out[0]='\0';
        size_t i=0;
        while (i < f->size) {
            char line[64]; size_t li=0;
            size_t start=i;
            while (i < f->size && f->data[i] != '\n' && li < 63) line[li++] = (char)f->data[i++];
            line[li]='\0';
            if (i < f->size && f->data[i]=='\n') i++;
            char tok[32]; size_t ti=0;
            while (line[ti] && line[ti]!=' ' && ti<31) { tok[ti]=line[ti]; ti++; } tok[ti]='\0';
            if (strcmp(tok, name) != 0) {
                size_t L = i - start;
                if (o + L < 1023) { for (size_t _i=0;_i<L;_i++) out[o+_i]=f->data[start+_i]; o += L; }
            }
        }
        out[o]='\0';
        f->size = 0;
        size_t pos = 0;
        if (o>0) vfs_file_write(f, out, o, &pos);
    }
}

static void cmd_crux(const char *arg) {
    crux_ensure_dirs();
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: crux <list|search|install|remove|update> [name]\n"); return; }
    /* parse subcommand */
    char sub[16]; int si=0;
    while (*arg && *arg!=' ' && *arg!='\t' && si<15) sub[si++]=*arg++;
    sub[si]='\0';
    while (*arg==' '||*arg=='\t') arg++;
    if (strcmp(sub, "list")==0 || strcmp(sub, "-Q")==0) {
        outs("crux packages:\n");
        struct vfs_node *idx = vfs_resolve("/etc/crux/index.txt");
        if (!idx || !idx->data) { outs("(none)\n"); return; }
        size_t i=0;
        while (i < idx->size) {
            char line[128]; size_t li=0;
            while (i < idx->size && idx->data[i] != '\n' && li < 127) line[li++] = (char)idx->data[i++];
            line[li]='\0';
            if (i < idx->size && idx->data[i]=='\n') i++;
            if (li==0) continue;
            /* name is first token */
            char name[32]; size_t ni=0;
            size_t k=0; while (line[k] && line[k]!=' ' && ni<31) name[ni++]=line[k++]; name[ni]='\0';
            outs("  "); outs(name);
            if (crux_is_installed(name)) outs(" [installed]");
            outs("\n");
        }
        return;
    }
    if (strcmp(sub, "search")==0) {
        if (!*arg) { print_err("usage: crux search <term>\n"); return; }
        struct vfs_node *idx = vfs_resolve("/etc/crux/index.txt");
        if (!idx || !idx->data) { outs("(none)\n"); return; }
        size_t i=0; int found=0;
        while (i < idx->size) {
            char line[128]; size_t li=0;
            while (i < idx->size && idx->data[i] != '\n' && li < 127) line[li++] = (char)idx->data[i++];
            line[li]='\0';
            if (i < idx->size && idx->data[i]=='\n') i++;
            if (li==0) continue;
            /* substring check */
            int _match=0;
            size_t _ll=strlen(line), _aa=strlen(arg);
            if (_aa<=_ll) { for (size_t _i=0;_i+_aa<=_ll;_i++){ size_t _j=0; while(_j<_aa && line[_i+_j]==arg[_j]) _j++; if(_j==_aa){_match=1;break;} } }
            if (_match) { outs("  "); outs(line); outs("\n"); found=1; }
        }
        if (!found) outs("crux: no matches\n");
        return;
    }
    if (strcmp(sub, "install")==0) {
        if (!*arg) { print_err("usage: crux install <name>\n"); return; }
        char name[32]; size_t ni=0;
        while (arg[ni] && arg[ni]!=' ' && ni<31) { name[ni]=arg[ni]; ni++; } name[ni]='\0';
        /* check exists in index */
        struct vfs_node *idx = vfs_resolve("/etc/crux/index.txt");
        int exists=0;
        if (idx && idx->data) {
            size_t i=0;
            while (i < idx->size) {
                char line[128]; size_t li=0;
                while (i < idx->size && idx->data[i] != '\n' && li < 127) line[li++] = (char)idx->data[i++];
                line[li]='\0';
                if (i < idx->size && idx->data[i]=='\n') i++;
                char tok[32]; size_t ti=0; size_t k=0;
                while (line[k] && line[k]!=' ' && ti<31) tok[ti++]=line[k++]; tok[ti]='\0';
                if (strcmp(tok, name)==0) { exists=1; break; }
            }
        }
        if (!exists) { print_err("crux: package not found\n"); return; }
        crux_mark_installed(name, 1);
        /* create /bin/<name> */
        char path[64]; 
        /* build path */
        path[0]='/'; path[1]='b'; path[2]='i'; path[3]='n'; path[4]='/';
        size_t pi=5; size_t j=0; while (name[j] && pi<63) path[pi++]=name[j++]; path[pi]='\0';
        vfs_create(path);
        struct vfs_node *bn = vfs_resolve(path);
        if (bn) {
            const char *content = "crux package\n";
            size_t pos=0; vfs_file_write(bn, content, strlen(content), &pos);
        }
        outs("crux: installed "); outs(name); outs("\n");
        return;
    }
    if (strcmp(sub, "remove")==0) {
        if (!*arg) { print_err("usage: crux remove <name>\n"); return; }
        char name[32]; size_t ni=0;
        while (arg[ni] && arg[ni]!=' ' && ni<31) { name[ni]=arg[ni]; ni++; } name[ni]='\0';
        crux_mark_installed(name, 0);
        char path[64];
        path[0]='/'; path[1]='b'; path[2]='i'; path[3]='n'; path[4]='/';
        size_t pi=5; size_t j=0; while (name[j] && pi<63) path[pi++]=name[j++]; path[pi]='\0';
        vfs_remove(path);
        outs("crux: removed "); outs(name); outs("\n");
        return;
    }
    if (strcmp(sub, "update")==0) {
        /* apply /etc/crux/index.new if present */
        struct vfs_node *nw = vfs_resolve("/etc/crux/index.new");
        if (nw && nw->data && nw->size > 0) {
            /* backup current index */
            struct vfs_node *cur = vfs_resolve("/etc/crux/index.txt");
            struct vfs_node *bak = vfs_ensure_file("/etc/crux/index.bak");
            if (bak && cur && cur->data) {
                bak->size=0; size_t pos=0; vfs_file_write(bak, cur->data, cur->size, &pos);
            }
            /* apply */
            if (cur) {
                cur->size=0; size_t pos=0; vfs_file_write(cur, nw->data, nw->size, &pos);
            }
            vfs_remove("/etc/crux/index.new");
            outs("crux: index updated\n");
        } else {
            outs("crux: index already up to date\n");
        }
        return;
    }
    print_err("usage: crux <list|search|install|remove|update> [name]\n");
}

static void cmd_update(const char *arg) {
    (void)arg;
    /* rolling updater: apply pending index.new with rollback */
    struct vfs_node *nw = vfs_resolve("/etc/crux/index.new");
    if (!nw || !nw->data || nw->size == 0) {
        outs("update: nothing to do\n");
        return;
    }
    struct vfs_node *cur = vfs_resolve("/etc/crux/index.txt");
    struct vfs_node *bak = vfs_ensure_file("/etc/crux/index.bak");
    /* backup */
    if (bak && cur && cur->data) {
        bak->size = 0; size_t pos = 0; vfs_file_write(bak, cur->data, cur->size, &pos);
    }
    /* apply */
    if (cur) {
        cur->size = 0; size_t pos = 0;
        int r = vfs_file_write(cur, nw->data, nw->size, &pos);
        if (r < 0) {
            /* rollback */
            if (bak && bak->data) {
                cur->size = 0; size_t p2 = 0; vfs_file_write(cur, bak->data, bak->size, &p2);
            }
            print_err("update: failed, rolled back\n");
            return;
        }
    }
    vfs_remove("/etc/crux/index.new");
    outs("update: applied\n");
}
