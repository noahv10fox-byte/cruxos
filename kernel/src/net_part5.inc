void sniff_dump_text(void (*out)(const char*)) {
    if (!out) return;
    char line[160]; (void)line;
    int shown = 0;
    for (int i = 0; i < sniff_n; i++) {
        const sniff_pkt_t *p = sniff_get(i);
        if (!p || !p->used) continue;
        if (!sniff_match(p)) continue;
        shown++;
        /* build line */
        int sp = 0;
        /* tick */
        /* convert tick to str */
        char tmp[32]; int ti=0; uint64_t v=p->tick; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='0'+0; tmp[ti]='\0'; /* fix below */
        /* redo properly */
        ti=0; v=p->tick; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0';
        for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;}
        /* assemble */
        char buf[256]; int bi=0;
        /* #i tick */
        buf[bi++]='#'; 
        /* index */
        char idxs[8]; int ii=0; int iv=i; if(iv==0) idxs[ii++]='0'; while(iv>0){idxs[ii++]='0'+(iv%10);iv/=10;} idxs[ii]='\0'; for(int a=0,b=ii-1;a<b;a++,b--){char x=idxs[a];idxs[a]=idxs[b];idxs[b]=x;}
        for(int k=0;idxs[k];k++) buf[bi++]=idxs[k];
        buf[bi++]=' '; 
        for(int k=0;tmp[k];k++) buf[bi++]=tmp[k];
        /* src mac */
        buf[bi++]=' '; 
        static const char *hx="0123456789abcdef";
        for(int m=0;m<6;m++){ buf[bi++]=hx[(p->src_mac[m]>>4)&0xF]; buf[bi++]=hx[p->src_mac[m]&0xF]; if(m<5) buf[bi++]=':'; }
        /* arrow */
        buf[bi++]=' '; buf[bi++]='-'; buf[bi++]='>'; buf[bi++]=' ';
        for(int m=0;m<6;m++){ buf[bi++]=hx[(p->dst_mac[m]>>4)&0xF]; buf[bi++]=hx[p->dst_mac[m]&0xF]; if(m<5) buf[bi++]=':'; }
        /* ip */
        /* src ip */
        buf[bi++]=' ';
        for(int k=0;k<4;k++){ char nbuf[4]; int ni=0; uint8_t vv=p->src_ip[k]; if(vv==0) nbuf[ni++]='0'; while(vv>0){nbuf[ni++]='0'+(vv%10);vv/=10;} nbuf[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nbuf[a];nbuf[a]=nbuf[b];nbuf[b]=x;} for(int k2=0;nbuf[k2];k2++) buf[bi++]=nbuf[k2]; if(k<3) buf[bi++]='.'; }
        buf[bi++]='-'; buf[bi++]='>'; 
        for(int k=0;k<4;k++){ char nbuf[4]; int ni=0; uint8_t vv=p->dst_ip[k]; if(vv==0) nbuf[ni++]='0'; while(vv>0){nbuf[ni++]='0'+(vv%10);vv/=10;} nbuf[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nbuf[a];nbuf[a]=nbuf[b];nbuf[b]=x;} for(int k2=0;nbuf[k2];k2++) buf[bi++]=nbuf[k2]; if(k<3) buf[bi++]='.'; }
        buf[bi++]=' ';
        const char *pn = (p->proto==6)?"TCP":(p->proto==17)?"UDP":(p->proto==1)?"ICMP":"IP";
        for(int k=0;pn[k];k++) buf[bi++]=pn[k];
        if (p->proto==6||p->proto==17){ 
            /* ports */
            char nb[8]; int ni=0; uint16_t vv=p->src_port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} buf[bi++]=' '; for(int k=0;nb[k];k++) buf[bi++]=nb[k];
            buf[bi++]='-'; buf[bi++]='>'; 
            ni=0; vv=p->dst_port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k=0;nb[k];k++) buf[bi++]=nb[k];
        }
        /* len */
        buf[bi++]=' '; buf[bi++]='l';buf[bi++]='e';buf[bi++]='n';buf[bi++]='=';
        char nb[8]; int ni=0; uint16_t vv=p->len; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k=0;nb[k];k++) buf[bi++]=nb[k];
        buf[bi]='\0';
        out(buf);
        /* hex dump */
        char hline[256]; int hi=0; hline[hi++]=' '; 
        int n = p->hex_len; if (n > 64) n = 64;
        for(int k=0;k<n;k++){ hline[hi++]=hx[(p->hex[k]>>4)&0xF]; hline[hi++]=hx[p->hex[k]&0xF]; hline[hi++]=' '; }
        hline[hi]='\0';
        out(hline);
    }
    if (shown == 0) out("sniff: no matching packets");
}

/* ---- raw send ---- */
int net_raw_send(const uint8_t *dst_mac, uint16_t eth_type, const void *payload, size_t plen) {
    return eth_send(dst_mac, eth_type, payload, plen);
}
int net_raw_ip_send(uint32_t dst_ip, uint8_t proto, const void *payload, size_t plen) {
    uint8_t ip[4];
    ip[0]=(uint8_t)(dst_ip&0xFF); ip[1]=(uint8_t)((dst_ip>>8)&0xFF);
    ip[2]=(uint8_t)((dst_ip>>16)&0xFF); ip[3]=(uint8_t)((dst_ip>>24)&0xFF);
    return ip_send(ip, proto, payload, plen);
}

/* hook into net_poll to push sniffed packets */
/* We'll modify net_poll by adding sniff push after rx parse. Instead, add a wrapper. */

/* ---- TCP helpers ---- */
static uint16_t tcp_checksum(const uint8_t *src_ip, const uint8_t *dst_ip,
                             const uint8_t *tcp, size_t tlen) {
    uint32_t sum = 0;
    for (int i = 0; i < 4; i += 2) sum += ((uint16_t)src_ip[i] << 8) | src_ip[i+1];
    for (int i = 0; i < 4; i += 2) sum += ((uint16_t)dst_ip[i] << 8) | dst_ip[i+1];
    sum += 6; /* protocol TCP */
    sum += (uint16_t)tlen;
    for (size_t i = 0; i + 1 < tlen; i += 2) sum += ((uint16_t)tcp[i] << 8) | tcp[i+1];
    if (tlen & 1) sum += ((uint16_t)tcp[tlen-1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

