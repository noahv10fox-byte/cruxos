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

