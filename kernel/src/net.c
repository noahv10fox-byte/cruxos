#include "net.h"
#include "pci.h"
#include "e1000.h"
#include "pit.h"
#include "serial.h"
#include "telemetry.h"
#include <stdint.h>
#include <stddef.h>

/* ---------- small utils ---------- */
static void *memcpy_u8(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
static int memcmp_u8(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}
static uint16_t htons(uint16_t v) { return (uint16_t)((v << 8) | (v >> 8)); }
static uint16_t ntohs(uint16_t v) { return htons(v); }
static uint32_t htonl(uint32_t v) {
    return ((v & 0xFF) << 24) | ((v & 0xFF00) << 8) | ((v & 0xFF0000) >> 8) | ((v & 0xFF000000u) >> 24);
}
static uint32_t ntohl(uint32_t v) { return htonl(v); }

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

/* ---------- config ---------- */
static uint8_t my_ip[4]      = {10, 0, 2, 15};
static uint8_t gw_ip[4]      = {10, 0, 2, 2};
static uint8_t netmask[4]    = {255, 255, 255, 0};
static uint8_t broadcast[6]  = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
static int nic_ready = 0;
static uint64_t rx_pkts = 0;
static uint64_t tx_pkts = 0;

/* ---------- ARP cache ---------- */
#define ARP_CACHE 16
struct arp_entry {
    uint8_t ip[4];
    uint8_t mac[6];
    int used;
};
static struct arp_entry arp_cache[ARP_CACHE];

static void arp_cache_put(const uint8_t *ip, const uint8_t *mac) {
    /* update existing */
    for (int i = 0; i < ARP_CACHE; i++) {
        if (arp_cache[i].used && memcmp_u8(arp_cache[i].ip, ip, 4) == 0) {
            memcpy_u8(arp_cache[i].mac, mac, 6);
            return;
        }
    }
    /* find free */
    for (int i = 0; i < ARP_CACHE; i++) {
        if (!arp_cache[i].used) {
            arp_cache[i].used = 1;
            memcpy_u8(arp_cache[i].ip, ip, 4);
            memcpy_u8(arp_cache[i].mac, mac, 6);
            return;
        }
    }
    /* overwrite slot 0 */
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

/* ---------- headers ---------- */
struct eth_hdr {
    uint8_t dst[6];
    uint8_t src[6];
    uint16_t type;
} __attribute__((packed));

struct arp_pkt {
    uint16_t htype;
    uint16_t ptype;
    uint8_t  hlen;
    uint8_t  plen;
    uint16_t oper;
    uint8_t  sha[6];
    uint8_t  spa[4];
    uint8_t  tha[6];
    uint8_t  tpa[4];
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

#define ETH_TYPE_ARP 0x0806
#define ETH_TYPE_IP  0x0800

/* ---------- RX queue for UDP ---------- */
#define UDPQ 8
#define UDPQ_MAX 512
struct udpq_entry {
    int used;
    uint8_t src_ip[4];
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t len;
    uint8_t data[UDPQ_MAX];
};
static struct udpq_entry udpq[UDPQ];

static void udpq_push(const uint8_t *src_ip, uint16_t sport, uint16_t dport,
                      const uint8_t *data, uint16_t len) {
    for (int i = 0; i < UDPQ; i++) {
        if (!udpq[i].used) {
            udpq[i].used = 1;
            memcpy_u8(udpq[i].src_ip, src_ip, 4);
            udpq[i].src_port = sport;
            udpq[i].dst_port = dport;
            if (len > UDPQ_MAX) len = UDPQ_MAX;
            udpq[i].len = len;
            memcpy_u8(udpq[i].data, data, len);
            return;
        }
    }
}

/* ---------- ICMP reply capture ---------- */
static volatile int ping_waiting = 0;
static volatile int ping_got = 0;
static volatile uint16_t ping_ident = 0x4343;
static volatile uint16_t ping_seq = 0;
static volatile int ping_rtt = 0;

/* ---------- send helpers ---------- */
static int send_eth(const uint8_t *dst_mac, uint16_t type, const void *payload, size_t plen) {
    uint8_t frame[1600];
    if (plen + sizeof(struct eth_hdr) > sizeof(frame)) return -1;
    struct eth_hdr *eh = (struct eth_hdr *)frame;
    memcpy_u8(eh->dst, dst_mac, 6);
    memcpy_u8(eh->src, e1000_mac(), 6);
    eh->type = htons(type);
    memcpy_u8(frame + sizeof(struct eth_hdr), payload, plen);
    int r = e1000_send(frame, sizeof(struct eth_hdr) + plen);
    if (r == 0) tx_pkts++;
    return r;
}

static void arp_send_request(const uint8_t *target_ip) {
    struct arp_pkt a;
    a.htype = htons(1);
    a.ptype = htons(ETH_TYPE_IP);
    a.hlen = 6;
    a.plen = 4;
    a.oper = htons(1);
    memcpy_u8(a.sha, e1000_mac(), 6);
    memcpy_u8(a.spa, my_ip, 4);
    for (int i=0;i<6;i++) a.tha[i]=0;
    memcpy_u8(a.tpa, target_ip, 4);
    send_eth(broadcast, ETH_TYPE_ARP, &a, sizeof(a));
}

static void arp_send_reply(const uint8_t *dst_mac, const uint8_t *dst_ip) {
    struct arp_pkt a;
    a.htype = htons(1);
    a.ptype = htons(ETH_TYPE_IP);
    a.hlen = 6;
    a.plen = 4;
    a.oper = htons(2);
    memcpy_u8(a.sha, e1000_mac(), 6);
    memcpy_u8(a.spa, my_ip, 4);
    memcpy_u8(a.tha, dst_mac, 6);
    memcpy_u8(a.tpa, dst_ip, 4);
    send_eth(dst_mac, ETH_TYPE_ARP, &a, sizeof(a));
}

/* ---------- ARP ---------- */
static void handle_arp(const uint8_t *payload, size_t len) {
    if (len < sizeof(struct arp_pkt)) return;
    const struct arp_pkt *a = (const struct arp_pkt *)payload;
    if (ntohs(a->htype) != 1 || ntohs(a->ptype) != ETH_TYPE_IP) return;
    if (a->hlen != 6 || a->plen != 4) return;
    arp_cache_put(a->spa, a->sha);
    {
        uint32_t ipu = (uint32_t)a->spa[0] | ((uint32_t)a->spa[1]<<8) | ((uint32_t)a->spa[2]<<16) | ((uint32_t)a->spa[3]<<24);
        telemetry_emit(EVT_NET_ARP, 2, 0, (int64_t)ipu, ntohs(a->oper), 0, "arp");
    }
    uint16_t oper = ntohs(a->oper);
    if (oper == 1) {
        /* who has tpa? if it's us, reply */
        if (memcmp_u8(a->tpa, my_ip, 4) == 0) {
            arp_send_reply(a->sha, a->spa);
        }
    }
}

/* ---------- IP send ---------- */
static int ip_send(const uint8_t *dst_ip, uint8_t proto, const void *payload, size_t plen) {
    uint8_t next_hop[4];
    /* simple route: if same /24 use dst, else gateway */
    int same = 1;
    for (int i = 0; i < 4; i++) {
        if ((dst_ip[i] & netmask[i]) != (my_ip[i] & netmask[i])) { same = 0; break; }
    }
    if (same) memcpy_u8(next_hop, dst_ip, 4);
    else memcpy_u8(next_hop, gw_ip, 4);

    uint8_t dst_mac[6];
    if (!arp_cache_get(next_hop, dst_mac)) {
        arp_send_request(next_hop);
        uint64_t start = pit_ticks();
        while ((int)(pit_ticks() - start) < 200) {
            net_poll();
            if (arp_cache_get(next_hop, dst_mac)) break;
            __asm__ volatile ("hlt");
        }
        if (!arp_cache_get(next_hop, dst_mac)) return -2;
    }

    uint8_t pkt[1600];
    struct ip_hdr *ip = (struct ip_hdr *)pkt;
    ip->ver_ihl = 0x45;
    ip->tos = 0;
    ip->total_len = htons((uint16_t)(sizeof(struct ip_hdr) + plen));
    ip->id = htons(1);
    ip->flags_frag = 0;
    ip->ttl = 64;
    ip->proto = proto;
    ip->checksum = 0;
    memcpy_u8(ip->src, my_ip, 4);
    memcpy_u8(ip->dst, dst_ip, 4);
    ip->checksum = htons(checksum16(ip, sizeof(struct ip_hdr)));
    memcpy_u8(pkt + sizeof(struct ip_hdr), payload, plen);
    {
        uint32_t ipu = (uint32_t)dst_ip[0] | ((uint32_t)dst_ip[1]<<8) | ((uint32_t)dst_ip[2]<<16) | ((uint32_t)dst_ip[3]<<24);
        telemetry_emit(EVT_NET_TX, 2, 0, (int64_t)ipu, (int64_t)proto, (int64_t)plen, "ip");
    }
    return send_eth(dst_mac, ETH_TYPE_IP, pkt, sizeof(struct ip_hdr) + plen);
}

/* ---------- ICMP ---------- */
static void send_icmp_echo_reply(const uint8_t *dst_ip, const struct icmp_hdr *req, size_t len) {
    uint8_t buf[1500];
    if (len > sizeof(buf)) return;
    memcpy_u8(buf, req, len);
    struct icmp_hdr *r = (struct icmp_hdr *)buf;
    r->type = 0;
    r->code = 0;
    r->checksum = 0;
    r->checksum = htons(checksum16(buf, len));
    ip_send(dst_ip, 1, buf, len);
}

static void handle_icmp(const uint8_t *src_ip, const uint8_t *payload, size_t len) {
    if (len < sizeof(struct icmp_hdr)) return;
    const struct icmp_hdr *ic = (const struct icmp_hdr *)payload;
    if (checksum16(payload, len) != 0) return;
    {
        uint32_t ipu = (uint32_t)src_ip[0] | ((uint32_t)src_ip[1]<<8) | ((uint32_t)src_ip[2]<<16) | ((uint32_t)src_ip[3]<<24);
        telemetry_emit(EVT_NET_RX, 2, 0, (int64_t)ipu, (int64_t)ic->type, 0, "icmp");
    }
    if (ic->type == 8) {
        /* echo request */
        send_icmp_echo_reply(src_ip, ic, len);
    } else if (ic->type == 0) {
        /* echo reply */
        if (ping_waiting && ic->ident == htons(ping_ident) && ic->seq == htons(ping_seq)) {
            ping_got = 1;
            ping_rtt = (int)(pit_ticks() - (uint64_t)ping_rtt);
        }
    }
}

/* ---------- UDP ---------- */
static uint16_t udp_checksum(const uint8_t *src_ip, const uint8_t *dst_ip,
                             const uint8_t *udp, size_t ulen) {
    /* pseudo header */
    uint32_t sum = 0;
    /* src ip */
    for (int i = 0; i < 4; i += 2) sum += ((uint16_t)src_ip[i] << 8) | src_ip[i+1];
    /* dst ip */
    for (int i = 0; i < 4; i += 2) sum += ((uint16_t)dst_ip[i] << 8) | dst_ip[i+1];
    sum += 17; /* proto */
    sum += (uint16_t)ulen;
    /* udp header+data */
    for (size_t i = 0; i + 1 < ulen; i += 2) sum += ((uint16_t)udp[i] << 8) | udp[i+1];
    if (ulen & 1) sum += ((uint16_t)udp[ulen-1] << 8);
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)(~sum);
}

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
}

/* ---------- public ---------- */
int net_init(void) {
    if (e1000_init() != 0) {
        serial_puts("net: no e1000\n");
        nic_ready = 0;
        return -1;
    }
    nic_ready = 1;
    /* seed arp cache with gateway none; will resolve on demand */
    serial_puts("net: ready\n");
    return 0;
}

int net_present(void) { return nic_ready && e1000_present(); }

const uint8_t *net_mac_bytes(void) { return e1000_mac(); }

void net_poll(void) {
    if (!e1000_present()) return;
    net_irq_pending = 0;
    uint8_t buf[2048];
    for (int n = 0; n < 32; n++) {
        int len = e1000_poll_rx(buf, sizeof(buf));
        if (len <= 0) break;
        rx_pkts++;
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
    uint64_t start = pit_ticks();
    while ((int)(pit_ticks() - start) < timeout_ticks) {
        net_poll();
        if (arp_cache_get(ip, mac_out)) return 0;
        __asm__ volatile ("hlt");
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

    uint64_t start = pit_ticks();
    while ((int)(pit_ticks() - start) < 200) {
        net_poll();
        if (ping_got) {
            ping_waiting = 0;
            if (rtt_ticks) *rtt_ticks = ping_rtt;
            return 0;
        }
        __asm__ volatile ("hlt");
    }
    ping_waiting = 0;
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
        if ((spin & 0xFFFF) == 0) __asm__ volatile ("hlt");
    }
    return -1;
}
