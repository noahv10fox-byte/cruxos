static void cmd_scan(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: scan arp [ip] | scan ports <ip> [a-b]\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    if (strncmp(arg, "arp", 3) == 0) {
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        uint32_t base = 0;
        if (*p) base = net_parse_ip(p); else base = net_parse_ip("10.0.2.0");
        uint32_t netbase = base & 0x00FFFFFFu;
        outs("scan arp: scanning "); 
        /* print netbase */
        for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((netbase>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} outs(nb); if(k<3) outs("."); }
        outs("/24\n");
        int found = 0;
        /* scan likely hosts only (bounded sweep) */
        int candidates[6] = {1,2,3,4,15,254};
        scan_reset_arp();
        for (int ci = 0; ci < 6; ci++) {
            uint32_t ipu = netbase | ((uint32_t)candidates[ci] << 24);
            uint8_t mac[6];
            if (net_arp_resolve(ipu, mac, 2) == 0) {
                found++;
                scan_record_arp(ipu, mac);
                outs("  host: ");
                uint32_t ip = ipu;
                char ib[20]; int ii=0;
                for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((ip>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z];z++) ib[ii++]=nb[z]; if(k<3) ib[ii++]='.'; }
                ib[ii]=0;
                outs(ib);
                outs(" -> ");
                print_mac(mac);
                outs("\n");
            }
        }
        outs("scan arp: found "); print_u64((uint64_t)found); outs(" hosts\n");
    } else if (strncmp(arg, "ports", 5) == 0) {
        const char *p = arg + 5; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: scan ports <ip> [start-end]\n"); return; }
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t s=1, e=1024;
        if (*p) {
            /* parse start */
            uint16_t v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; }
            if (v>0) s=v;
            if (*p=='-') { p++; v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; } if (v>0) e=v; }
        }
        if (e < s) e = s;
        if (e - s > 255) e = (uint16_t)(s + 255);
        uint32_t ip = net_parse_ip(ipbuf);
        scan_result_t res[256];
        int n = scan_ports(ip, s, e, res, 256);
        if (n < 0) { outs("scan: failed\n"); return; }
        outs("scan ports: "); outs(ipbuf); outs("\n");
        for (int k=0;k<n;k++) {
            /* print port and state (0 open,1 closed,2 filtered) */
            char nb[8]; int ni=0; uint16_t vv=res[k].port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;}
            outs("  "); outs(nb); outs(": ");
            if (res[k].state==0) outs("OPEN");
            else if (res[k].state==1) outs("CLOSED");
            else outs("FILTERED");
            outs(" ("); 
            /* rtt */
            char rb[8]; ni=0; uint64_t rv=res[k].rtt_ticks; if(rv==0) rb[ni++]='0'; while(rv>0){rb[ni++]='0'+(rv%10);rv/=10;} rb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=rb[a];rb[a]=rb[b];rb[b]=x;}
            outs(rb); outs(" ticks)\n");
        }
    } else if (strncmp(arg, "udp", 3) == 0) {
        /* scan udp <ip> <port> */
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
        if (!*ipbuf || port==0) { print_err("usage: scan udp <ip> <port>\n"); return; }
        uint32_t ip = net_parse_ip(ipbuf);
        /* send empty udp and wait */
        int sr = net_udp_send(ip, port, 12345, "", 0);
        if (sr < 0) outs("scan udp: send failed\n");
        else outs("scan udp: sent\n");
    } else {
        print_err("usage: scan arp | scan ports | scan udp\n");
    }
    desktop_toast("scan done");
}
