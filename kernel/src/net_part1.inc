        if (len > sizeof(buf)) return;
        memcpy_u8(buf, payload, len);
        struct icmp_hdr *r = (struct icmp_hdr *)buf;
        r->type = 0;
        r->checksum = 0;
        r->checksum = htons(checksum16(buf, len));
        ip_send(src_ip, 1, buf, len);
    }
}

/* ---------- UDP ---------- */
static void handle_udp(const uint8_t *src_ip, const uint8_t *payload, size_t len) {
    if (len < sizeof(struct udp_hdr)) return;
    const struct udp_hdr *uh = (const struct udp_hdr *)payload;
    uint16_t ulen = ntohs(uh->len);
    if (uh->checksum != 0) {
        uint8_t tmp[1500];
        if (ulen > sizeof(tmp)) return;
        /* pseudo-header + udp */
        uint32_t sum = 0;
        /* src ip */
        for (int i = 0; i < 4; i += 2) sum += ((uint16_t)src_ip[i] << 8) | src_ip[i+1];
        /* dst ip (my_ip) */
        for (int i = 0; i < 4; i += 2) sum += ((uint16_t)my_ip[i] << 8) | my_ip[i+1];
        sum += 17;
        sum += ntohs(uh->len);
        /* udp header + data, with checksum zeroed */
        uint8_t u[1500];
        if (ulen > sizeof(u)) return;
        memcpy_u8(u, payload, ulen);
        ((struct udp_hdr *)u)->checksum = 0;
        uint32_t s2 = 0;
        for (size_t i = 0; i + 1 < ulen; i += 2) s2 += ((uint16_t)u[i] << 8) | u[i+1];
        if (ulen & 1) s2 += ((uint16_t)u[ulen-1] << 8);
        sum += s2;
        while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
        if ((uint16_t)(~sum) != ntohs(uh->checksum)) {
            serial_puts("net: bad udp checksum\n");
            return;
        }
    }
    if (ulen < sizeof(struct udp_hdr) || ulen > len) return;
    uint16_t sport = ntohs(uh->src_port);
    uint16_t dport = ntohs(uh->dst_port);
    const uint8_t *data = payload + sizeof(struct udp_hdr);
    uint16_t dlen = ulen - sizeof(struct udp_hdr);
    udpq_push(src_ip, sport, dport, data, dlen);
    {
        uint32_t ipu = (uint32_t)src_ip[0] | ((uint32_t)src_ip[1]<<8) | ((uint32_t)src_ip[2]<<16) | ((uint32_t)src_ip[3]<<24);
        telemetry_emit(EVT_NET_RX, 2, 0, (int64_t)ipu, (int64_t)sport, (int64_t)dport, "udp");
    }
}

/* ---------- IPv4 receive ---------- */
static void handle_ip(const uint8_t *payload, size_t len) {
    if (len < sizeof(struct ip_hdr)) return;
    const struct ip_hdr *ip = (const struct ip_hdr *)payload;
    uint8_t ver = (uint8_t)(ip->ver_ihl >> 4);
    uint8_t ihl = (uint8_t)((ip->ver_ihl & 0x0F) * 4);
    if (ver != 4 || ihl < 20) return;
    if (ihl > len) return;
    uint16_t total = ntohs(ip->total_len);
    if (total < ihl || total > len) return;
    if (checksum16(ip, ihl) != 0) {
        serial_puts("net: bad ip checksum\n");
        return;
    }
    if (memcmp_u8(ip->dst, my_ip, 4) != 0) return;
    const uint8_t *data = payload + ihl;
    size_t dlen = total - ihl;
    if (ip->proto == 1) handle_icmp(ip->src, data, dlen);
    else if (ip->proto == 17) handle_udp(ip->src, data, dlen);
    else if (ip->proto == 6) {
        /* TCP: track SYN-ACK / RST */
        if (dlen >= 20) {
            tcp_rx_seq++;
            last_tcp_src_ip = (uint32_t)ip->src[0] | ((uint32_t)ip->src[1]<<8) | ((uint32_t)ip->src[2]<<16) | ((uint32_t)ip->src[3]<<24);
            last_tcp_dst_port = (uint16_t)((data[0]<<8)|data[1]); /* src port of remote = our dst */
            /* Wait: data[0..1] is src port (remote), data[2..3] is dst port (us). We track by our src port which is data[2..3]? 
               For scan, we sent SYN with src_port = 40000+... and dst_port = target. Response has src_port=target, dst_port=our src.
               We match on dst_port of response == our src port. */
            last_tcp_dst_port = (uint16_t)((data[2]<<8)|data[3]);
            last_tcp_flags = data[13];
            /* capture any TCP payload for http_get */
            uint8_t _tcphl = (uint8_t)((data[12] >> 4) * 4);
            if (_tcphl < 20) _tcphl = 20;
            if (_tcphl <= dlen) {
                size_t _plen = dlen - _tcphl;
                if (_plen > 0) {
                    size_t _cp = _plen;
                    if (_cp > sizeof(tcp_resp_buf)) _cp = sizeof(tcp_resp_buf);
                    memcpy_u8(tcp_resp_buf, data + _tcphl, _cp);
                    tcp_resp_len = (int)_cp;
                    tcp_resp_ready = 1;
                }
            }
        }
    }
}

/* ---------- Public API ---------- */
void net_init(void) {
    for (int i = 0; i < ARP_CACHE; i++) arp_cache[i].used = 0;
    for (int i = 0; i < UDPQ; i++) udpq[i].used = 0;
    e1000_init();
}

int net_present(void) { return e1000_present(); }

const uint8_t *net_mac_bytes(void) { return e1000_mac(); }

void net_on_irq(void) { net_irq_pending = 1; }

void net_poll(void) {
    if (!e1000_present()) return;
    net_irq_pending = 0;
    uint8_t buf[2048];
    for (int n = 0; n < 32; n++) {
        int len = e1000_poll_rx(buf, sizeof(buf));
        if (len <= 0) break;
        rx_pkts++;
        sniff_push(buf, len, 0);
        if (len < (int)sizeof(struct eth_hdr)) continue;
        struct eth_hdr *eh = (struct eth_hdr *)buf;
        uint16_t type = ntohs(eh->type);
        const uint8_t *payload = buf + sizeof(struct eth_hdr);
        size_t plen = (size_t)len - sizeof(struct eth_hdr);
        if (type == ETH_TYPE_ARP) handle_arp(payload, plen);
        else if (type == ETH_TYPE_IP) handle_ip(payload, plen);
    }
}

uint64_t net_tx_packets(void) { return tx_pkts; }
uint64_t net_rx_packets(void) { return rx_pkts; }

static void ip_to_str(const uint8_t *ip, char *out) {
    int p = 0;
    for (int i = 0; i < 4; i++) {
        uint8_t v = ip[i];
        if (v >= 100) { out[p++] = (char)('0' + (v / 100)); out[p++] = (char)('0' + ((v / 10) % 10)); out[p++] = (char)('0' + (v % 10)); }
        else if (v >= 10) { out[p++] = (char)('0' + (v / 10)); out[p++] = (char)('0' + (v % 10)); }
        else { out[p++] = (char)('0' + v); }
        if (i < 3) out[p++] = (char)'.';
    }
    out[p] = '\0';
}

const char *net_ip_str(void) {
    static char s[20];
    ip_to_str(my_ip, s);
    return s;
}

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
