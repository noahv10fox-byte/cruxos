static void arp_send_reply(const uint8_t *dst_mac, const uint8_t *dst_ip) {
    struct arp_pkt a;
    a.htype = htons(1);
    a.ptype = htons(0x0800);
    a.hlen = 6;
    a.plen = 4;
    a.oper = htons(2);
    memcpy_u8(a.sha, e1000_mac(), 6);
    memcpy_u8(a.spa, my_ip, 4);
    memcpy_u8(a.tha, dst_mac, 6);
    memcpy_u8(a.tpa, dst_ip, 4);
    eth_send(dst_mac, ETH_TYPE_ARP, &a, sizeof(a));
}

static void handle_arp(const uint8_t *payload, size_t len) {
    if (len < sizeof(struct arp_pkt)) return;
    const struct arp_pkt *a = (const struct arp_pkt *)payload;
    if (ntohs(a->htype) != 1 || ntohs(a->ptype) != 0x0800) return;
    if (a->hlen != 6 || a->plen != 4) return;
    arp_cache_put(a->spa, a->sha);
    {
        uint32_t ipu = (uint32_t)a->spa[0] | ((uint32_t)a->spa[1]<<8) | ((uint32_t)a->spa[2]<<16) | ((uint32_t)a->spa[3]<<24);
        telemetry_emit(EVT_NET_ARP, 2, 0, (int64_t)ipu, ntohs(a->oper), 0, "arp");
    }
    uint16_t op = ntohs(a->oper);
    if (op == 1 && memcmp_u8(a->tpa, my_ip, 4) == 0) {
        arp_send_reply(a->sha, a->spa);
    }
}

/* ---------- IP send ---------- */
static uint16_t ip_ident = 1;

static int ip_send(const uint8_t *dst_ip, uint8_t proto,
                   const void *payload, size_t plen) {
    if (plen > 1400) return -1;
    uint8_t next_hop[4];
    int same = 1;
    for (int i = 0; i < 4; i++) {
        if ((dst_ip[i] & netmask[i]) != (my_ip[i] & netmask[i])) { same = 0; break; }
    }
    if (same) memcpy_u8(next_hop, dst_ip, 4);
    else memcpy_u8(next_hop, gw_ip, 4);

    uint8_t dst_mac[6];
    if (!arp_cache_get(next_hop, dst_mac)) {
        arp_send_request(next_hop);
        for (int spin = 0; spin < 400000; spin++) {
            net_poll();
            if (arp_cache_get(next_hop, dst_mac)) break;
            __asm__ volatile ("pause");
        }
        if (!arp_cache_get(next_hop, dst_mac)) return -2;
    }

    uint8_t pkt[1600];
    struct ip_hdr *ip = (struct ip_hdr *)pkt;
    ip->ver_ihl = 0x45;
    ip->tos = 0;
    ip->total_len = htons((uint16_t)(sizeof(struct ip_hdr) + plen));
    ip->id = htons(ip_ident++);
    ip->flags_frag = 0;
    ip->ttl = ip_ttl_next;
    ip->proto = proto;
    ip->checksum = 0;
    memcpy_u8(ip->src, my_ip, 4);
    memcpy_u8(ip->dst, dst_ip, 4);
    ip->checksum = htons(checksum16(ip, sizeof(struct ip_hdr)));
    memcpy_u8(pkt + sizeof(struct ip_hdr), (const uint8_t *)payload, plen);
    int _r = eth_send(dst_mac, ETH_TYPE_IP, pkt, sizeof(struct ip_hdr) + plen);
    if (_r == 0) {
        uint32_t ipu = (uint32_t)dst_ip[0] | ((uint32_t)dst_ip[1]<<8) | ((uint32_t)dst_ip[2]<<16) | ((uint32_t)dst_ip[3]<<24);
        telemetry_emit(EVT_NET_TX, 2, 0, (int64_t)ipu, (int64_t)proto, (int64_t)plen, "ip");
    }
    return _r;
}

/* ---------- ICMP ---------- */
static void handle_icmp(const uint8_t *src_ip, const uint8_t *payload, size_t len) {
    if (len < sizeof(struct icmp_hdr)) return;
    const struct icmp_hdr *ic = (const struct icmp_hdr *)payload;
    /* verify checksum */
    {
        uint8_t tmp[1500];
        if (len > sizeof(tmp)) return;
        memcpy_u8(tmp, payload, len);
        ((struct icmp_hdr *)tmp)->checksum = 0;
        if (htons(checksum16(tmp, len)) != ic->checksum) {
            serial_puts("net: bad icmp checksum\n");
            return;
        }
    }
    {
        uint32_t ipu = (uint32_t)src_ip[0] | ((uint32_t)src_ip[1]<<8) | ((uint32_t)src_ip[2]<<16) | ((uint32_t)src_ip[3]<<24);
        telemetry_emit(EVT_NET_RX, 2, 0, (int64_t)ipu, (int64_t)ic->type, 0, "icmp");
    }
    if (ic->type == 0) {
        if (ping_waiting && ntohs(ic->ident) == ping_ident &&
            ntohs(ic->seq) == ping_seq) {
            ping_rtt = (int)(pit_ticks() - (uint64_t)ping_rtt);
            ping_got = 1;
            ping_reply_type = 0;
            ping_reply_ip = (uint32_t)src_ip[0] | ((uint32_t)src_ip[1]<<8) | ((uint32_t)src_ip[2]<<16) | ((uint32_t)src_ip[3]<<24);
        }
        return;
    }
    if (ic->type == 11) {
        /* time exceeded: record source ip */
        if (ping_waiting) {
            ping_reply_type = 11;
            ping_reply_ip = (uint32_t)src_ip[0] | ((uint32_t)src_ip[1]<<8) | ((uint32_t)src_ip[2]<<16) | ((uint32_t)src_ip[3]<<24);
            ping_rtt = (int)(pit_ticks() - (uint64_t)ping_rtt);
            ping_got = 1;
        }
        return;
    }
    if (ic->type == 8) {
        uint8_t buf[1500];
        if (len > sizeof(buf)) return;
        memcpy_u8(buf, payload, len);
        struct icmp_hdr *r = (struct icmp_hdr *)buf;
        r->type = 0;
        r->checksum = 0;
        r->checksum = htons(checksum16(buf, len));
        ip_send(src_ip, 1, buf, len);
    }
}

