#include "net.h"
#include "telemetry.h"
#include "e1000.h"
#include "pit.h"
#include "serial.h"
#include "heap.h"

static void sniff_push(const uint8_t *frame, int len, const char *summary);

/* forward decls for phase 11 tcp tracker */
extern volatile uint16_t last_tcp_dst_port;
extern volatile uint8_t last_tcp_flags;
extern volatile uint32_t last_tcp_src_ip;
extern volatile uint32_t tcp_rx_seq;
#include <stdint.h>
#include <stddef.h>

static uint8_t my_ip[4] = {10, 0, 2, 15};
static uint8_t gw_ip[4] = {10, 0, 2, 2};
static uint8_t netmask[4] = {255, 255, 255, 0};

static uint64_t tx_pkts = 0;
static uint64_t rx_pkts = 0;
static volatile int net_irq_pending = 0;

#define ETH_TYPE_ARP 0x0806
#define ETH_TYPE_IP  0x0800

struct eth_hdr {
    uint8_t dst[6];
    uint8_t src[6];
    uint16_t type;
} __attribute__((packed));

struct arp_pkt {
    uint16_t htype;
    uint16_t ptype;
    uint8_t hlen;
    uint8_t plen;
    uint16_t oper;
    uint8_t sha[6];
    uint8_t spa[4];
    uint8_t tha[6];
    uint8_t tpa[4];
} __attribute__((packed));

struct ip_hdr {
    uint8_t ver_ihl;
    uint8_t tos;
    uint16_t total_len;
    uint16_t id;
    uint16_t flags_frag;
    uint8_t ttl;
    uint8_t proto;
    uint16_t checksum;
    uint8_t src[4];
    uint8_t dst[4];
} __attribute__((packed));

struct icmp_hdr {
    uint8_t type;
    uint8_t code;
    uint16_t checksum;
    uint16_t ident;
    uint16_t seq;
} __attribute__((packed));

struct udp_hdr {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t len;
    uint16_t checksum;
} __attribute__((packed));

static uint16_t htons(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }
static uint16_t ntohs(uint16_t v) { return htons(v); }

static void memcpy_u8(uint8_t *d, const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; i++) d[i] = s[i];
}
static int memcmp_u8(const uint8_t *a, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return (int)a[i] - (int)b[i];
    return 0;
}

static uint16_t checksum16(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t sum = 0;
    for (size_t i = 0; i + 1 < len; i += 2) {
        sum += ((uint16_t)p[i] << 8) | p[i + 1];
    }
    if (len & 1) sum += ((uint16_t)p[len - 1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

/* ---------- ARP cache ---------- */
#define ARP_CACHE 16
struct arp_entry { uint8_t ip[4]; uint8_t mac[6]; int used; };
static struct arp_entry arp_cache[ARP_CACHE];

static void arp_cache_put(const uint8_t *ip, const uint8_t *mac) {
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && memcmp_u8(arp_cache[i].ip, ip, 4) == 0) {
            memcpy_u8(arp_cache[i].mac, mac, 6);
            return;
        }
    }
    for (int i = 0; i < ARP_CACHE; i++) {
        if (!arp_cache[i].used) {
            arp_cache[i].used = 1;
            memcpy_u8(arp_cache[i].ip, ip, 4);
            memcpy_u8(arp_cache[i].mac, mac, 6);
            return;
        }
    }
    arp_cache[0].used = 1;
    memcpy_u8(arp_cache[0].ip, ip, 4);
    memcpy_u8(arp_cache[0].mac, mac, 6);
}

static int arp_cache_get(const uint8_t *ip, uint8_t *mac_out) {
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && memcmp_u8(arp_cache[i].ip, ip, 4) == 0) {
            memcpy_u8(mac_out, arp_cache[i].mac, 6);
            return 1;
        }
    }
    return 0;
}

/* ---------- UDP queue ---------- */
#define UDPQ 8
#define UDP_PAYLOAD_MAX 512
struct udp_dgram {
    int used;
    uint8_t src_ip[4];
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t len;
    uint8_t data[UDP_PAYLOAD_MAX];
};
static struct udp_dgram udpq[UDPQ];

static void udpq_push(const uint8_t *src_ip, uint16_t sport, uint16_t dport,
                     const uint8_t *data, uint16_t len) {
    if (len > UDP_PAYLOAD_MAX) len = UDP_PAYLOAD_MAX;
    for (int i = 0; i < UDPQ; i++) {
        if (!udpq[i].used) {
            udpq[i].used = 1;
            memcpy_u8(udpq[i].src_ip, src_ip, 4);
            udpq[i].src_port = sport;
            udpq[i].dst_port = dport;
            udpq[i].len = len;
            memcpy_u8(udpq[i].data, data, len);
            return;
        }
    }
    udpq[0].used = 1;
    memcpy_u8(udpq[0].src_ip, src_ip, 4);
    udpq[0].src_port = sport;
    udpq[0].dst_port = dport;
    udpq[0].len = len;
    memcpy_u8(udpq[0].data, data, len);
}

/* ---------- ping state ---------- */
static volatile int ping_waiting = 0;
static volatile uint16_t ping_seq = 0;
static volatile int ping_got = 0;
static volatile int ping_rtt = 0;
static volatile int ping_reply_type = 0;
static volatile uint32_t ping_reply_ip = 0;
static uint8_t ip_ttl_next = 64;
static volatile uint16_t ping_ident = 0x1234;

/* ---------- Ethernet send ---------- */
static int eth_send(const uint8_t *dst_mac, uint16_t eth_type,
                    const void *payload, size_t plen) {
    if (!e1000_present() || plen > 1500) return -1;
    uint8_t frame[1600];
    struct eth_hdr *eh = (struct eth_hdr *)frame;
    memcpy_u8(eh->dst, dst_mac, 6);
    memcpy_u8(eh->src, e1000_mac(), 6);
    eh->type = htons(eth_type);
    memcpy_u8(frame + sizeof(struct eth_hdr), (const uint8_t *)payload, plen);
    size_t total = sizeof(struct eth_hdr) + plen;
    if (total < 60) {
        for (size_t i = total; i < 60; i++) frame[i] = 0;
        total = 60;
    }
    int r = e1000_send(frame, total);
    if (r == 0) tx_pkts++;
    return r;
}

static void arp_send_request(const uint8_t *target_ip) {
    struct arp_pkt a;
    a.htype = htons(1);
    a.ptype = htons(0x0800);
    a.hlen = 6;
    a.plen = 4;
    a.oper = htons(1);
    memcpy_u8(a.sha, e1000_mac(), 6);
    memcpy_u8(a.spa, my_ip, 4);
    for (int i = 0; i < 6; i++) a.tha[i] = 0;
    memcpy_u8(a.tpa, target_ip, 4);
    uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    eth_send(bcast, ETH_TYPE_ARP, &a, sizeof(a));
}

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
    {
        uint32_t ip = dst_ip;
        dstip[0]=(uint8_t)(ip&0xFF); dstip[1]=(uint8_t)((ip>>8)&0xFF); dstip[2]=(uint8_t)((ip>>16)&0xFF); dstip[3]=(uint8_t)((ip>>24)&0xFF);
    }
    uint16_t csum = tcp_checksum(srcip, dstip, pkt, 20);
    pkt[16]=(uint8_t)(csum>>8); pkt[17]=(uint8_t)(csum&0xFF);
    return net_raw_ip_send(dst_ip, 6, pkt, 20);
}

/* TCP response tracker globals (set in handle_ip for TCP) */
volatile uint16_t last_tcp_dst_port = 0;
volatile uint8_t last_tcp_flags = 0;
volatile uint32_t last_tcp_src_ip = 0;
volatile uint32_t tcp_rx_seq = 0;

/* Phase 13: captured TCP response payload */
volatile int tcp_resp_ready = 0;
volatile int tcp_resp_len = 0;
uint8_t tcp_resp_buf[512];

/* Phase 12: scan state for the Sombra desktop window */
#define SCAN_ARP_MAX 32
static struct { uint32_t ip; uint8_t mac[6]; } scan_arp_last[SCAN_ARP_MAX];
static int scan_arp_last_n = 0;
void scan_reset_arp(void) { scan_arp_last_n = 0; }
void scan_record_arp(uint32_t ip, const uint8_t mac[6]) {
    if (scan_arp_last_n >= SCAN_ARP_MAX) return;
    scan_arp_last[scan_arp_last_n].ip = ip;
    for (int i = 0; i < 6; i++) scan_arp_last[scan_arp_last_n].mac[i] = mac[i];
    scan_arp_last_n++;
}
int scan_last_arp_count(void) { return scan_arp_last_n; }
void scan_last_arp_get(int idx, uint32_t *ip, uint8_t mac[6]) {
    if (idx < 0 || idx >= scan_arp_last_n) {
        if (ip) *ip = 0;
        if (mac) for (int i = 0; i < 6; i++) mac[i] = 0;
        return;
    }
    if (ip) *ip = scan_arp_last[idx].ip;
    if (mac) for (int i = 0; i < 6; i++) mac[i] = scan_arp_last[idx].mac[i];
}

#define SCAN_PORT_MAX 256
static scan_result_t scan_port_last[SCAN_PORT_MAX];
static int scan_port_last_n = 0;
int scan_last_port_count(void) { return scan_port_last_n; }

/* Phase 13: tcp response clear */
void tcp_resp_clear(void) { tcp_resp_ready = 0; tcp_resp_len = 0; }

/* Phase 13: arp cache dump helpers */
int arp_cache_count(void) {
    int n = 0;
    for (int i = 0; i < ARP_CACHE; i++) if (arp_cache[i].used) n++;
    return n;
}
int arp_cache_get_entry(int idx, uint32_t *ip, uint8_t mac[6]) {
    int cur = 0;
    for (int i = 0; i < ARP_CACHE; i++) {
        if (!arp_cache[i].used) continue;
        if (cur == idx) {
            if (ip) *ip = (uint32_t)arp_cache[i].ip[0] | ((uint32_t)arp_cache[i].ip[1] << 8) | ((uint32_t)arp_cache[i].ip[2] << 16) | ((uint32_t)arp_cache[i].ip[3] << 24);
            if (mac) for (int k = 0; k < 6; k++) mac[k] = arp_cache[i].mac[k];
            return 0;
        }
        cur++;
    }
    return -1;
}
int scan_last_port_get(int idx, uint16_t *port, int *state, int *rtt) {
    if (idx < 0 || idx >= scan_port_last_n) return -1;
    if (port) *port = scan_port_last[idx].port;
    if (state) *state = scan_port_last[idx].state;
    if (rtt) *rtt = scan_port_last[idx].rtt_ticks;
    return 0;
}

/* scan ports */
int scan_ports(uint32_t ip, uint16_t start, uint16_t end, scan_result_t *results, int maxres) {
    if (!net_present()) return -1;
    if (maxres <= 0 || !results) return -1;
    int nres = 0;
    uint16_t seqbase = 1000;
    int wide = ((int)end - (int)start) > 32;
    int spin_budget = wide ? 5000 : 16000;
    scan_port_last_n = 0;
    uint64_t scan_start = pit_ticks();
    for (uint16_t port = start; port <= end && nres < maxres; port++) {
        if ((int)(pit_ticks() - scan_start) > 600) break;
        if (port == 0) continue;
        uint64_t t0 = pit_ticks();
        uint32_t c0 = tcp_rx_seq;
        tcp_send_syn(ip, port, 40000 + (port % 1000), seqbase + port);
        /* wait for response (bounded poll budget, no reliance on timer IRQs) */
        int state = 2; /* 2 = filtered/timeout */
        for (int spin = 0; spin < spin_budget; spin++) {
            net_poll();
            if (tcp_rx_seq != c0 && last_tcp_dst_port == (40000 + (port % 1000))) {
                /* response received */
                if (last_tcp_flags & 0x12) { state = 0; } /* SYN-ACK => open */
                else if (last_tcp_flags & 0x04) { state = 1; } /* RST => closed */
                break;
            }
            __asm__ volatile("pause");
        }
        int rtt = (int)(pit_ticks() - t0);
        results[nres].port = port;
        results[nres].state = state;
        results[nres].rtt_ticks = rtt;
        if (scan_port_last_n < SCAN_PORT_MAX) {
            scan_port_last[scan_port_last_n].port = port;
            scan_port_last[scan_port_last_n].state = state;
            scan_port_last[scan_port_last_n].rtt_ticks = rtt;
            scan_port_last_n++;
        }
        nres++;
        /* small delay */
    }
    return nres;
}

/* scan arp */
int scan_arp(uint32_t base_ip, int *found_count) {
    if (!net_present()) return -1;
    int found = 0;
    uint32_t net = base_ip & 0x00FFFFFFu;
    /* scan common QEMU/user-net hosts first, then a few */
    int list[6] = {1,2,3,4,15,254};
    scan_reset_arp();
    for (int k = 0; k < 6; k++) {
        uint32_t ipu = net | ((uint32_t)list[k] << 24);
        uint8_t mac[6];
        if (net_arp_resolve(ipu, mac, 2) == 0) {
            found++;
            scan_record_arp(ipu, mac);
        }
    }
    if (found_count) *found_count = found;
    return found;
}

/* tcp send payload segment with given flags */
int tcp_send_seg(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port,
                        uint32_t seq, uint8_t flags, const void *data, size_t len) {
    uint8_t pkt[320];
    if (len > 280) len = 280;
    for (size_t i = 0; i < 20 + len; i++) pkt[i] = 0;
    pkt[0] = (uint8_t)(src_port >> 8); pkt[1] = (uint8_t)(src_port & 0xFF);
    pkt[2] = (uint8_t)(dst_port >> 8); pkt[3] = (uint8_t)(dst_port & 0xFF);
    pkt[4]=(uint8_t)(seq>>24); pkt[5]=(uint8_t)(seq>>16); pkt[6]=(uint8_t)(seq>>8); pkt[7]=(uint8_t)(seq);
    pkt[12] = (5 << 4);
    pkt[13] = flags;
    pkt[14] = 0xFF; pkt[15] = 0xFF;
    if (data && len > 0) {
        const uint8_t *d = (const uint8_t *)data;
        for (size_t i = 0; i < len; i++) pkt[20 + i] = d[i];
    }
    uint8_t srcip[4], dstip[4];
    {
        const char *s = net_ip_str();
        uint32_t parts[4] = {0,0,0,0}; int pi = 0;
        for (int i = 0; s[i] && pi < 4; i++) {
            if (s[i] >= '0' && s[i] <= '9') parts[pi] = parts[pi]*10 + (uint32_t)(s[i]-'0');
            else if (s[i] == '.') pi++;
            else break;
        }
        srcip[0]=(uint8_t)parts[0]; srcip[1]=(uint8_t)parts[1]; srcip[2]=(uint8_t)parts[2]; srcip[3]=(uint8_t)parts[3];
    }
    dstip[0]=(uint8_t)(dst_ip&0xFF); dstip[1]=(uint8_t)((dst_ip>>8)&0xFF);
    dstip[2]=(uint8_t)((dst_ip>>16)&0xFF); dstip[3]=(uint8_t)((dst_ip>>24)&0xFF);
    uint16_t csum = tcp_checksum(srcip, dstip, pkt, 20 + len);
    pkt[16]=(uint8_t)(csum>>8); pkt[17]=(uint8_t)(csum&0xFF);
    return net_raw_ip_send(dst_ip, 6, pkt, 20 + len);
}

/* tcp connect client */
static int tcp_got_response = 0;
int tcp_last_got_response(void) { return tcp_got_response; }
int tcp_connect(uint32_t ip, uint16_t port, const void *data, size_t len, int *rtt_ticks) {
    if (!net_present()) return -1;
    tcp_got_response = 0;
    uint64_t t0 = pit_ticks();
    uint16_t sp = 50000;
    uint32_t c0 = tcp_rx_seq;
    tcp_send_syn(ip, port, sp, 2000);
    /* wait syn-ack (bounded) */
    int ok = 0;
    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (tcp_rx_seq != c0 && last_tcp_dst_port == sp) {
            if (last_tcp_flags & 0x12) { ok = 1; break; }
            if (last_tcp_flags & 0x04) break; /* RST: refused */
        }
        __asm__ volatile("pause");
    }
    if (rtt_ticks) *rtt_ticks = (int)(pit_ticks() - t0);
    if (!ok) return -1;
    if (data && len > 0) {
        uint32_t c1 = tcp_rx_seq;
        tcp_send_seg(ip, port, sp, 2001, 0x18, data, len);
        for (int spin = 0; spin < 200000; spin++) {
            net_poll();
            if (tcp_rx_seq != c1) { tcp_got_response = 1; break; }
            __asm__ volatile("pause");
        }
    }
    return 0;
}

/* arp poison */
static int poison_active = 0;
static uint32_t poison_target = 0;
static uint32_t poison_spoofed = 0;
int arp_poison(uint32_t target_ip, uint32_t spoofed_ip, int count) {
    if (!shadow_mode) return -1;
    if (!net_present()) return -1;
    poison_active = 1;
    poison_target = target_ip;
    poison_spoofed = spoofed_ip;
    /* send count arp replies */
    for (int i = 0; i < count && poison_active; i++) {
        uint8_t tmac[6];
        uint8_t tip[4] = { (uint8_t)(target_ip&0xFF),(uint8_t)((target_ip>>8)&0xFF),(uint8_t)((target_ip>>16)&0xFF),(uint8_t)((target_ip>>24)&0xFF) };
        if (net_arp_resolve(target_ip, tmac, 60) != 0) {
            /* broadcast */
            for (int k=0;k<6;k++) tmac[k]=0xFF;
        }
        /* build arp reply claiming spoofed_ip is at our mac */
        struct arp_pkt a;
        a.htype = htons(1); a.ptype = htons(0x0800); a.hlen=6; a.plen=4; a.oper = htons(2);
        memcpy_u8(a.sha, e1000_mac(), 6);
        uint8_t sip[4] = { (uint8_t)(spoofed_ip&0xFF),(uint8_t)((spoofed_ip>>8)&0xFF),(uint8_t)((spoofed_ip>>16)&0xFF),(uint8_t)((spoofed_ip>>24)&0xFF) };
        memcpy_u8(a.spa, sip, 4);
        memcpy_u8(a.tha, tmac, 6);
        memcpy_u8(a.tpa, tip, 4);
        uint8_t bcast[6]={0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        eth_send(tmac[0]==0xFF?bcast:tmac, ETH_TYPE_ARP, &a, sizeof(a));
        /* delay (bounded spin: timer IRQs may be slow or missing under QEMU TCG) */
        uint64_t s = pit_ticks();
        for (int d = 0; d < 300000 && (int)(pit_ticks()-s) < 20; d++) { net_poll(); __asm__ volatile("pause"); }
    }
    poison_active = 0;
    return 0;
}
void arp_poison_stop(void) { poison_active = 0; }
int arp_poison_active(void) { return poison_active; }

/* syn flood */
static int flood_active = 0;
int syn_flood(uint32_t ip, uint16_t port, int count) {
    if (!shadow_mode) return -1;
    if (!net_present()) return -1;
    flood_active = 1;
    int sent = 0;
    for (int i = 0; i < count && flood_active; i++) {
        tcp_send_syn(ip, port, (uint16_t)(30000 + (i % 1000)), 5000 + i);
        sent++;
        if (i % 50 == 0) {
            uint64_t s = pit_ticks();
            for (int d = 0; d < 30000 && (int)(pit_ticks()-s) < 2; d++) { __asm__ volatile("pause"); }
        }
    }
    flood_active = 0;
    return sent;
}
void syn_flood_stop(void) { flood_active = 0; }
int syn_flood_active(void) { return flood_active; }

/* ---- Phase 15: DNS query ---- */
int dns_query(uint32_t server_ip, const char *name, char *out, size_t outsz, int *rtt_ticks) {
    if (!net_present()) return -1;
    if (!name || !*name) return -1;
    uint64_t t0 = pit_ticks();
    /* build query */
    uint8_t qbuf[256]; int qi = 0;
    uint16_t id = 0x1234;
    qbuf[qi++] = (uint8_t)(id >> 8); qbuf[qi++] = (uint8_t)(id & 0xFF);
    qbuf[qi++] = 0x01; qbuf[qi++] = 0x00; /* flags: recursion desired */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01; /* qdcount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* ancount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* nscount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* arcount */
    /* encode name */
    /* handle single label or dotted name */
    /* We'll encode each dot-separated label */
    static char tmpname[256];
    int ti = 0; while (name[ti] && ti < 255) { tmpname[ti] = name[ti]; ti++; }
    tmpname[ti] = 0;
    int pos = 0;
    while (tmpname[pos]) {
        /* find next dot */
        int start = pos;
        while (tmpname[pos] && tmpname[pos] != '.') pos++;
        int lablen = pos - start;
        if (lablen > 63) lablen = 63;
        if (lablen > 0 && qi + 1 + lablen < 250) {
            qbuf[qi++] = (uint8_t)lablen;
            for (int k = 0; k < lablen; k++) qbuf[qi++] = (uint8_t)tmpname[start + k];
        }
        if (tmpname[pos] == '.') pos++;
    }
    qbuf[qi++] = 0; /* root */
    /* type A */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01;
    /* class IN */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01;

    /* send via UDP to port 53 */
    int sr = net_udp_send(server_ip, 53, 53000, qbuf, (size_t)qi);
    if (sr < 0) { if (rtt_ticks) *rtt_ticks = (int)(pit_ticks()-t0); return -1; }

    /* wait for response */
    uint8_t rbuf[512];
    int n = net_udp_recv(53000, rbuf, sizeof(rbuf), 200);
    if (rtt_ticks) *rtt_ticks = (int)(pit_ticks()-t0);
    if (n < 12) return -2; /* timeout/no response */

    /* parse response header */
    uint16_t rid = ((uint16_t)rbuf[0] << 8) | rbuf[1];
    (void)rid;
    uint16_t flags = ((uint16_t)rbuf[2] << 8) | rbuf[3];
    uint16_t qd = ((uint16_t)rbuf[4] << 8) | rbuf[5];
    uint16_t an = ((uint16_t)rbuf[6] << 8) | rbuf[7];
    if ((flags & 0x8000) == 0) return -2; /* not a response */
    if (an == 0) {
        /* NXDOMAIN or no answer */
        if (out && outsz > 0) {
            const char *m = "dns: no answer";
            size_t i = 0; while (m[i] && i < outsz-1) { out[i]=m[i]; i++; } out[i]=0;
        }
        return -3;
    }
    /* skip question section */
    int pos2 = 12;
    /* skip qd questions */
    for (int qi2 = 0; qi2 < qd && pos2 < n; qi2++) {
        /* skip name */
        while (pos2 < n && rbuf[pos2] != 0) {
            if ((rbuf[pos2] & 0xC0) == 0xC0) { pos2 += 2; break; }
            pos2 += rbuf[pos2] + 1;
        }
        if (pos2 < n && rbuf[pos2] == 0) pos2++;
        pos2 += 4; /* type + class */
    }
    /* parse answers */
    for (int ai = 0; ai < an && pos2 < n; ai++) {
        /* skip name (may be pointer) */
        if ((rbuf[pos2] & 0xC0) == 0xC0) pos2 += 2;
        else {
            while (pos2 < n && rbuf[pos2] != 0) pos2 += rbuf[pos2] + 1;
            if (pos2 < n) pos2++;
        }
        if (pos2 + 10 > n) break;
        uint16_t atype = ((uint16_t)rbuf[pos2] << 8) | rbuf[pos2+1];
        uint16_t aclass = ((uint16_t)rbuf[pos2+2] << 8) | rbuf[pos2+3];
        /* uint32_t ttl = ... */
        uint16_t rdlen = ((uint16_t)rbuf[pos2+8] << 8) | rbuf[pos2+9];
        pos2 += 10;
        if (atype == 1 && aclass == 1 && rdlen == 4 && pos2 + 4 <= n) {
            /* A record */
            uint8_t a = rbuf[pos2], b = rbuf[pos2+1], c = rbuf[pos2+2], d = rbuf[pos2+3];
            if (out && outsz > 0) {
                /* build "dns: name -> a.b.c.d" */
                char buf[128]; int bi = 0;
                const char *pr = "dns: "; while (*pr && bi < 120) buf[bi++] = *pr++;
                const char *nn = name; while (*nn && bi < 120) buf[bi++] = *nn++;
                const char *ar = " -> "; while (*ar && bi < 120) buf[bi++] = *ar++;
                /* print ip */
                uint8_t ipb[4] = {a,b,c,d};
                for (int k = 0; k < 4; k++) {
                    char nb[4]; int ni = 0; uint8_t vv = ipb[k];
                    if (vv == 0) nb[ni++] = '0';
                    while (vv > 0) { nb[ni++] = '0' + (vv % 10); vv /= 10; }
                    nb[ni] = 0;
                    for (int x = 0, y = ni - 1; x < y; x++, y--) { char t = nb[x]; nb[x] = nb[y]; nb[y] = t; }
                    for (int z = 0; nb[z] && bi < 120; z++) buf[bi++] = nb[z];
                    if (k < 3 && bi < 120) buf[bi++] = '.';
                }
                buf[bi] = 0;
                size_t i = 0; while (buf[i] && i < outsz - 1) { out[i] = buf[i]; i++; } out[i] = 0;
            }
            return 0;
        }
        pos2 += rdlen;
    }
    if (out && outsz > 0) {
        const char *m = "dns: no A record";
        size_t i = 0; while (m[i] && i < outsz-1) { out[i]=m[i]; i++; } out[i]=0;
    }
    return -3;
}

/* ---- Phase 15: banner grab ---- */
int banner_grab(uint32_t ip, uint16_t port, char *out, size_t outsz, int *rtt_ticks) {
    if (!net_present()) return -1;
    tcp_resp_clear();
    uint64_t t0 = pit_ticks();
    uint16_t sp = 50002;
    uint32_t c0 = tcp_rx_seq;
    tcp_send_syn(ip, port, sp, 3000);
    int ok = 0;
    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (tcp_rx_seq != c0 && last_tcp_dst_port == sp) {
            if (last_tcp_flags & 0x12) { ok = 1; break; }
            if (last_tcp_flags & 0x04) break;
        }
        __asm__ volatile("pause");
    }
    if (rtt_ticks) *rtt_ticks = (int)(pit_ticks() - t0);
    if (!ok) return -1;
    /* wait for banner data (server sends on connect) */
    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (tcp_resp_ready) break;
        __asm__ volatile("pause");
    }
    if (out && outsz > 0) {
        if (tcp_resp_ready && tcp_resp_len > 0) {
            size_t n = (size_t)tcp_resp_len;
            if (n >= outsz) n = outsz - 1;
            /* sanitize: only printable */
            size_t bi = 0;
            for (size_t i = 0; i < n && bi < outsz - 1; i++) {
                char c = (char)tcp_resp_buf[i];
                if (c == '\r' || c == '\n') { if (bi > 0 && out[bi-1] != ' ') out[bi++] = ' '; }
                else if (c >= 32 && c < 127) out[bi++] = c;
            }
            out[bi] = 0;
            if (bi == 0) { const char *m = "(no banner)"; size_t i=0; while (m[i] && i<outsz-1){out[i]=m[i];i++;} out[i]=0; }
        } else {
            const char *m = "(no banner)";
            size_t i = 0; while (m[i] && i < outsz - 1) { out[i] = m[i]; i++; } out[i] = 0;
        }
    }
    return 0;
}
