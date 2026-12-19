uint32_t net_parse_ip(const char *s) {
    uint32_t parts[4] = {0, 0, 0, 0};
    int pi = 0;
    for (int i = 0; s[i] && pi < 4; i++) {
        if (s[i] >= '0' && s[i] <= '9') parts[pi] = parts[pi] * 10 + (uint32_t)(s[i] - '0');
        else if (s[i] == '.') pi++;
        else break;
    }
    return (parts[0] & 0xFF) | ((parts[1] & 0xFF) << 8) |
           ((parts[2] & 0xFF) << 16) | ((parts[3] & 0xFF) << 24);
}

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

