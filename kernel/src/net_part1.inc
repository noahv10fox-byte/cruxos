int net_arp_resolve(uint32_t ip_u32, uint8_t *mac_out, int timeout_ticks) {
    uint8_t ip[4];
    ip[0] = (uint8_t)(ip_u32 & 0xFF);
    ip[1] = (uint8_t)((ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((ip_u32 >> 16) & 0xFF);
    ip[3] = (uint8_t)((ip_u32 >> 24) & 0xFF);
    if (arp_cache_get(ip, mac_out)) return 0;
    arp_send_request(ip);
    int spins = (timeout_ticks > 0 ? timeout_ticks : 1) * 2000;
    for (int spin = 0; spin < spins; spin++) {
        net_poll();
        if (arp_cache_get(ip, mac_out)) return 0;
        __asm__ volatile ("pause");
    }
    return -1;
}

int net_ping(uint32_t ip_u32, int *rtt_ticks) {
    if (!e1000_present()) return -1;
    uint8_t ip[4];
    ip[0] = (uint8_t)(ip_u32 & 0xFF);
    ip[1] = (uint8_t)((ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((ip_u32 >> 16) & 0xFF);
    ip[3] = (uint8_t)((ip_u32 >> 24) & 0xFF);

    uint8_t packet[64];
    struct icmp_hdr *ic = (struct icmp_hdr *)packet;
    ic->type = 8;
    ic->code = 0;
    ic->checksum = 0;
    ic->ident = htons(ping_ident);
    ping_seq++;
    ic->seq = htons(ping_seq);
    for (int i = (int)sizeof(struct icmp_hdr); i < 56; i++) packet[i] = (uint8_t)i;
    ic->checksum = htons(checksum16(packet, 56));

    ping_waiting = 1;
    ping_got = 0;
    ping_rtt = (int)pit_ticks();

    telemetry_emit(EVT_NET_PING, 2, 0, (int64_t)ip_u32, (int64_t)ping_seq, 0, "ping");
    int sr = ip_send(ip, 1, packet, 56);
    if (sr < 0) {
        ping_waiting = 0;
        return -2;
    }

    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (ping_got) {
            ping_waiting = 0;
            if (rtt_ticks) *rtt_ticks = ping_rtt;
            return 0;
        }
        __asm__ volatile ("pause");
    }
    ping_waiting = 0;
    return -3;
}


int net_ping_ttl(uint32_t ip_u32, uint8_t ttl, int *rtt_ticks, uint32_t *reply_ip, int *reply_type) {
    if (!e1000_present()) return -1;
    uint8_t ip[4];
    ip[0] = (uint8_t)(ip_u32 & 0xFF);
    ip[1] = (uint8_t)((ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((ip_u32 >> 16) & 0xFF);
    ip[3] = (uint8_t)((ip_u32 >> 24) & 0xFF);

    uint8_t packet[64];
    struct icmp_hdr *ic = (struct icmp_hdr *)packet;
    ic->type = 8;
    ic->code = 0;
    ic->checksum = 0;
    ic->ident = htons(ping_ident);
    ping_seq++;
    ic->seq = htons(ping_seq);
    for (int i = (int)sizeof(struct icmp_hdr); i < 56; i++) packet[i] = (uint8_t)i;
    ic->checksum = htons(checksum16(packet, 56));

    ping_waiting = 1;
    ping_got = 0;
    ping_rtt = (int)pit_ticks();
    ping_reply_type = -1;
    ping_reply_ip = 0;
    ip_ttl_next = (ttl == 0) ? 64 : ttl;

    telemetry_emit(EVT_NET_PING, 2, 0, (int64_t)ip_u32, (int64_t)ping_seq, 0, "ping");
    int sr = ip_send(ip, 1, packet, 56);
    ip_ttl_next = 64;
    if (sr < 0) {
        ping_waiting = 0;
        return -2;
    }

    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (ping_got) {
            ping_waiting = 0;
            if (rtt_ticks) *rtt_ticks = ping_rtt;
            if (reply_ip) *reply_ip = ping_reply_ip;
            if (reply_type) *reply_type = ping_reply_type;
            return 0;
        }
        __asm__ volatile ("pause");
    }
    ping_waiting = 0;
    if (reply_type) *reply_type = -1;
    return -3;
}

int net_udp_send(uint32_t dst_ip_u32, uint16_t dst_port, uint16_t src_port,
                 const void *data, size_t len) {
    if (!e1000_present()) return -1;
    uint8_t ip[4];
    ip[0] = (uint8_t)(dst_ip_u32 & 0xFF);
    ip[1] = (uint8_t)((dst_ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((dst_ip_u32 >> 16) & 0xFF);
    ip[3] = (uint8_t)((dst_ip_u32 >> 24) & 0xFF);
    uint8_t buf[1500];
    if (len > 1400) len = 1400;
    struct udp_hdr *uh = (struct udp_hdr *)buf;
    uh->src_port = htons(src_port);
    uh->dst_port = htons(dst_port);
    uh->len = htons((uint16_t)(sizeof(struct udp_hdr) + len));
    uh->checksum = 0;
    memcpy_u8(buf + sizeof(struct udp_hdr), (const uint8_t *)data, len);
    telemetry_emit(EVT_NET_UDP, 2, 0, (int64_t)dst_ip_u32, (int64_t)dst_port, (int64_t)len, "udp");
    return ip_send(ip, 17, buf, sizeof(struct udp_hdr) + len);
}

int net_udp_recv(uint16_t port, void *buf, size_t bufsize, int timeout_ticks) {
    uint64_t start = pit_ticks();
    for (int spin = 0; spin < 5000000; spin++) {
        net_poll();
        for (int i = 0; i < UDPQ; i++) {
            if (udpq[i].used && udpq[i].dst_port == port) {
                size_t n = udpq[i].len;
                if (n > bufsize) n = bufsize;
                memcpy_u8((uint8_t *)buf, udpq[i].data, n);
                udpq[i].used = 0;
                return (int)n;
            }
        }
        if ((int)(pit_ticks() - start) >= timeout_ticks) break;
    }
    return -1;
}

/* ============================================================
 * Phase 11 additions: sniffer, raw send, scans, tcp, shadow
 * ============================================================ */

/* ---- shadow mode ---- */
static int shadow_mode = 0;
void shadow_set(int on) { shadow_mode = on ? 1 : 0; }
int shadow_get(void) { return shadow_mode; }

/* ---- sniffer ---- */
static int sniff_on_flag = 0;
static uint64_t sniff_stat_total = 0;
static uint64_t sniff_stat_arp = 0;
static uint64_t sniff_stat_ip = 0;
static uint64_t sniff_stat_icmp = 0;
static uint64_t sniff_stat_tcp = 0;
static uint64_t sniff_stat_udp = 0;
static sniff_pkt_t sniff_buf[SNIFF_CAP];
static int sniff_head = 0;
static int sniff_n = 0;

void sniff_on(void) { sniff_on_flag = 1; sniff_stat_total = 0; sniff_stat_arp = 0; sniff_stat_ip = 0; sniff_stat_icmp = 0; sniff_stat_tcp = 0; sniff_stat_udp = 0; }
void sniff_stats_reset(void) { sniff_stat_total = 0; sniff_stat_arp = 0; sniff_stat_ip = 0; sniff_stat_icmp = 0; sniff_stat_tcp = 0; sniff_stat_udp = 0; }
void sniff_stats_get(uint64_t *total, uint64_t *arp, uint64_t *ip, uint64_t *icmp, uint64_t *tcp, uint64_t *udp) {
    if (total) *total = sniff_stat_total;
    if (arp) *arp = sniff_stat_arp;
    if (ip) *ip = sniff_stat_ip;
    if (icmp) *icmp = sniff_stat_icmp;
    if (tcp) *tcp = sniff_stat_tcp;
    if (udp) *udp = sniff_stat_udp;
}
void sniff_off(void) { sniff_on_flag = 0; }
int sniff_enabled(void) { return sniff_on_flag; }
static uint8_t sniff_filter_proto = 0;
static uint32_t sniff_filter_ip = 0;
void sniff_set_filter(uint8_t proto, uint32_t ip) { sniff_filter_proto = proto; sniff_filter_ip = ip; }
void sniff_get_filter(uint8_t *proto, uint32_t *ip) { if (proto) *proto = sniff_filter_proto; if (ip) *ip = sniff_filter_ip; }
int sniff_match(const sniff_pkt_t *p) {
    if (!p) return 0;
    if (sniff_filter_proto != 0) {
        if (sniff_filter_proto == 255) { if (p->proto == 0) return 0; }
        else if (p->proto != sniff_filter_proto) return 0;
    }
    if (sniff_filter_ip != 0) {
        uint32_t sip = (uint32_t)p->src_ip[0] | ((uint32_t)p->src_ip[1]<<8) | ((uint32_t)p->src_ip[2]<<16) | ((uint32_t)p->src_ip[3]<<24);
        uint32_t dip = (uint32_t)p->dst_ip[0] | ((uint32_t)p->dst_ip[1]<<8) | ((uint32_t)p->dst_ip[2]<<16) | ((uint32_t)p->dst_ip[3]<<24);
        if (sip != sniff_filter_ip && dip != sniff_filter_ip) return 0;
    }
    return 1;
}
void sniff_clear(void) { sniff_head = 0; sniff_n = 0; for (int i = 0; i < SNIFF_CAP; i++) sniff_buf[i].used = 0; sniff_stats_reset(); }
int sniff_count(void) { return sniff_n; }
const sniff_pkt_t *sniff_get(int idx) {
    if (idx < 0 || idx >= sniff_n) return 0;
    int pos = (sniff_head - sniff_n + idx + SNIFF_CAP * 2) % SNIFF_CAP;
    return &sniff_buf[pos];
}

static void sniff_push(const uint8_t *frame, int len, const char *summary) {
    if (!sniff_on_flag) return;
    sniff_stat_total++;
    if (len < (int)sizeof(struct eth_hdr)) return;
    sniff_pkt_t *p = &sniff_buf[sniff_head];
    /* reset */
    for (size_t i = 0; i < sizeof(*p); i++) ((uint8_t*)p)[i] = 0;
    p->used = 1;
    p->tick = pit_ticks();
    struct eth_hdr *eh = (struct eth_hdr *)frame;
    memcpy_u8(p->dst_mac, eh->dst, 6);
    memcpy_u8(p->src_mac, eh->src, 6);
    uint16_t et = ntohs(eh->type);
    p->len = (uint16_t)len;
    int hl = len; if (hl > SNIFF_HEX) hl = SNIFF_HEX;
    p->hex_len = hl;
    for (int i = 0; i < hl; i++) p->hex[i] = frame[i];
    if (et == ETH_TYPE_ARP && len >= (int)(sizeof(struct eth_hdr)+sizeof(struct arp_pkt))) {
        sniff_stat_arp++;
        const struct arp_pkt *a = (const struct arp_pkt *)(frame + sizeof(struct eth_hdr));
        memcpy_u8(p->src_ip, a->spa, 4);
        memcpy_u8(p->dst_ip, a->tpa, 4);
        p->proto = 0;
        p->src_port = 0; p->dst_port = 0;
    } else if (et == ETH_TYPE_IP && len >= (int)(sizeof(struct eth_hdr)+sizeof(struct ip_hdr))) {
        sniff_stat_ip++;
        /* proto-specific counters updated below after ip parsed */
        const struct ip_hdr *ip = (const struct ip_hdr *)(frame + sizeof(struct eth_hdr));
        memcpy_u8(p->src_ip, ip->src, 4);
        memcpy_u8(p->dst_ip, ip->dst, 4);
        p->proto = ip->proto;
        if (ip->proto == 1) sniff_stat_icmp++;
        else if (ip->proto == 6) sniff_stat_tcp++;
        else if (ip->proto == 17) sniff_stat_udp++;
        uint8_t ihl = (uint8_t)((ip->ver_ihl & 0x0F) * 4);
        if (ip->proto == 17 && len >= (int)(sizeof(struct eth_hdr)+ihl+sizeof(struct udp_hdr))) {
            const struct udp_hdr *uh = (const struct udp_hdr *)(frame + sizeof(struct eth_hdr) + ihl);
            p->src_port = ntohs(uh->src_port);
            p->dst_port = ntohs(uh->dst_port);
        } else if (ip->proto == 6 && len >= (int)(sizeof(struct eth_hdr)+ihl+20)) {
            const uint8_t *tcp = frame + sizeof(struct eth_hdr) + ihl;
            p->src_port = (uint16_t)((tcp[0]<<8)|tcp[1]);
            p->dst_port = (uint16_t)((tcp[2]<<8)|tcp[3]);
        }
    }
    if (!sniff_match(p)) return;
    /* summary */
    int sp = 0;
    const char *proto_name = (p->proto==6)?"TCP":(p->proto==17)?"UDP":(p->proto==1)?"ICMP":"IP";
    /* build "srcip -> dstip proto sport->dport len" */
    /* simple: store provided summary or default */
    if (summary) {
        int i = 0; while (summary[i] && sp < 95) p->summary[sp++] = summary[i++];
    } else {
        /* default minimal */
        const char *s = proto_name;
        int i = 0; while (s[i] && sp < 95) p->summary[sp++] = s[i++];
    }
    p->summary[sp] = 0;
    sniff_head = (sniff_head + 1) % SNIFF_CAP;
    if (sniff_n < SNIFF_CAP) sniff_n++;
}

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

int tcp_send_syn(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port, uint32_t seq) {
    uint8_t pkt[60];
    for (int i = 0; i < 60; i++) pkt[i] = 0;
    /* tcp header */
    pkt[0] = (uint8_t)(src_port >> 8); pkt[1] = (uint8_t)(src_port & 0xFF);
    pkt[2] = (uint8_t)(dst_port >> 8); pkt[3] = (uint8_t)(dst_port & 0xFF);
    /* seq */
    pkt[4]=(uint8_t)(seq>>24); pkt[5]=(uint8_t)(seq>>16); pkt[6]=(uint8_t)(seq>>8); pkt[7]=(uint8_t)(seq);
    /* ack 0 */
    /* data offset 5 (20 bytes), flags SYN */
    pkt[12] = (5 << 4);
    pkt[13] = 0x02; /* SYN */
    /* window */
    pkt[14] = 0xFF; pkt[15] = 0xFF;
    /* checksum placeholder */
    uint8_t srcip[4], dstip[4];
    uint32_t ipu = net_parse_ip(net_ip_str());
    /* my_ip */
    /* need my_ip; reconstruct from net_ip_str? simpler: use static */
    /* We'll fetch via net_ip_str parse */
    /* Actually net_parse_ip returns u32 little-endian packed; convert */
    /* Use a helper: parse into array */
    /* Re-parse string */
    {
        const char *s = net_ip_str();
        uint32_t parts[4]={0,0,0,0}; int pi=0;
        for(int i=0;s[i]&&pi<4;i++){ if(s[i]>='0'&&s[i]<='9') parts[pi]=parts[pi]*10+(s[i]-'0'); else if(s[i]=='.') pi++; else break; }
        srcip[0]=(uint8_t)parts[0]; srcip[1]=(uint8_t)parts[1]; srcip[2]=(uint8_t)parts[2]; srcip[3]=(uint8_t)parts[3];
    }
