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

