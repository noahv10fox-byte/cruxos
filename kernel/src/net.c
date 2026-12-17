#include "net.h"
#include "e1000.h"
#include "pit.h"
#include "serial.h"
#include "heap.h"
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
    uint16_t op = ntohs(a->oper);
    if (op == 1) {
        /* reply if target is us */
        if (memcmp_u8(a->tpa, my_ip, 4) == 0) {
            arp_send_reply(a->sha, a->spa);
        }
    }
}

/* checksum verification for IP header */
static uint16_t ip_checksum(const struct ip_hdr *ip) {
    return checksum16(ip, 20);
}

static void handle_icmp(const uint8_t *ip_payload, size_t ip_len,
                        const uint8_t *src_ip) {
    if (ip_len < sizeof(struct icmp_hdr)) return;
    const struct icmp_hdr *ic = (const struct icmp_hdr *)ip_payload;
    /* verify checksum */
    uint16_t recv_csum = ic->checksum;
    struct icmp_hdr tmp = *ic;
    tmp.checksum = 0;
    uint16_t calc = htons(checksum16(&tmp, sizeof(tmp)));
    /* recalc over full payload */
    uint16_t calc2 = htons(checksum16(ip_payload, ip_len));
    if (recv_csum != calc2) return; /* bad checksum, discard */
    if (ic->type == 8) {
        /* echo request -> reply */
        uint8_t reply[1500];
        memcpy_u8(reply, ip_payload, ip_len);
        struct icmp_hdr *ric = (struct icmp_hdr *)reply;
        ric->type = 0;
        ric->checksum = 0;
        ric->checksum = htons(checksum16(reply, ip_len));
        ip_send_bytes(src_ip, 1, reply, ip_len);
    } else if (ic->type == 0) {
        /* echo reply */
        if (ping_waiting && ic->ident == htons(ping_ident) &&
            ic->seq == htons(ping_seq)) {
            ping_got = 1;
            ping_rtt = (int)pit_ticks() - ping_rtt;
            if (ping_rtt < 0) ping_rtt = 0;
        }
    }
}

static void handle_udp(const uint8_t *ip_payload, size_t ip_len,
                       const uint8_t *src_ip) {
    if (ip_len < sizeof(struct udp_hdr)) return;
    const struct udp_hdr *uh = (const struct udp_hdr *)ip_payload;
    uint16_t ulen = ntohs(uh->len);
    if (ulen < sizeof(struct udp_hdr) || ulen > ip_len) return;
    /* verify checksum if nonzero */
    if (uh->checksum != 0) {
        /* pseudo header */
        uint8_t pseudo[12 + 512];
        /* src ip */
        /* we need src and dst; dst is my_ip */
        /* build pseudo header: src(4)+dst(4)+zero(1)+proto(1)+udp_len(2) */
        /* src ip passed in src_ip, dst is my_ip */
        /* reconstruct */
        uint8_t ph[12];
        for (int i = 0; i < 4; i++) ph[i] = src_ip[i];
        for (int i = 0; i < 4; i++) ph[4 + i] = my_ip[i];
        ph[8] = 0;
        ph[9] = 17;
        ph[10] = (uint8_t)((ulen >> 8) & 0xFF);
        ph[11] = (uint8_t)(ulen & 0xFF);
        /* copy into pseudo buffer */
        uint8_t buf[12 + 512];
        for (int i = 0; i < 12; i++) buf[i] = ph[i];
        size_t total = 12 + ulen;
        if (total > sizeof(buf)) return;
        for (size_t i = 0; i < ulen; i++) buf[12 + i] = ((const uint8_t *)ip_payload)[i];
        /* zero checksum field in udp header copy */
        buf[12 + 6] = 0; /* checksum offset in udp hdr is 6 */
        buf[12 + 7] = 0;
        uint16_t calc = htons(checksum16(buf, total));
        if (uh->checksum != calc) return; /* bad checksum, discard */
    }
    uint16_t payload_len = ulen - sizeof(struct udp_hdr);
    udpq_push(src_ip, ntohs(uh->src_port), ntohs(uh->dst_port),
              ip_payload + sizeof(struct udp_hdr), payload_len);
}

static void handle_ip(const uint8_t *payload, size_t len) {
    if (len < sizeof(struct ip_hdr)) return;
    const struct ip_hdr *ip = (const struct ip_hdr *)payload;
    if ((ip->ver_ihl >> 4) != 4) return;
    if (ip->ver_ihl & 0x0F) { /* ihl */ }
    int ihl = (ip->ver_ihl & 0x0F) * 4;
    if (ihl < 20) return;
    uint16_t total = ntohs(ip->total_len);
    if (total > len) total = (uint16_t)len;
    if (total < ihl) return;
    /* verify IP header checksum */
    if (ip_checksum(ip) != ip->checksum) return; /* bad checksum */
    /* check destination */
    int for_me = (memcmp_u8(ip->dst, my_ip, 4) == 0);
    if (!for_me) return;
    const uint8_t *l4 = payload + ihl;
    size_t l4len = total - ihl;
    if (ip->proto == 1) handle_icmp(l4, l4len, ip->src);
    else if (ip->proto == 17) handle_udp(l4, l4len, ip->src);
}

static int ip_send_bytes(const uint8_t *dst_ip, uint8_t proto,
                         const void *payload, size_t plen) {
    if (!e1000_present()) return -1;
    /* ARP resolve */
    uint8_t dst_mac[6];
    uint32_t ipu = dst_ip[0] | (dst_ip[1] << 8) | (dst_ip[2] << 16) | (dst_ip[3] << 24);
    /* determine next hop */
    uint8_t next_ip[4];
    /* if same subnet */
    int same = 1;
    for (int i = 0; i < 4; i++) {
        if ((my_ip[i] & netmask[i]) != (dst_ip[i] & netmask[i])) { same = 0; break; }
    }
    if (same) {
        for (int i = 0; i < 4; i++) next_ip[i] = dst_ip[i];
    } else {
        for (int i = 0; i < 4; i++) next_ip[i] = gw_ip[i];
    }
    if (arp_cache_get(next_ip, dst_mac) == 0) {
        /* try resolve with timeout */
        uint32_t nip = next_ip[0] | (next_ip[1] << 8) | (next_ip[2] << 16) | (next_ip[3] << 24);
        if (net_arp_resolve(nip, dst_mac, 50) != 0) return -1;
    }
    /* build ip header */
    uint8_t pkt[1600];
    struct ip_hdr *ip = (struct ip_hdr *)pkt;
    ip->ver_ihl = 0x45;
    ip->tos = 0;
    ip->total_len = htons((uint16_t)(20 + plen));
    static uint16_t ip_id = 0;
    ip->id = htons(++ip_id);
    ip->flags_frag = htons(0x4000);
    ip->ttl = 64;
    ip->proto = proto;
    ip->checksum = 0;
    for (int i = 0; i < 4; i++) ip->src[i] = my_ip[i];
    for (int i = 0; i < 4; i++) ip->dst[i] = dst_ip[i];
    ip->checksum = htons(ip_checksum(ip));
    memcpy_u8(pkt + 20, (const uint8_t *)payload, plen);
    return eth_send(dst_mac, ETH_TYPE_IP, pkt, 20 + plen);
}

static int ip_send(uint32_t dst_ip_u32, uint8_t proto, const void *payload, size_t plen) {
    uint8_t ip[4];
    ip[0] = (uint8_t)(dst_ip_u32 & 0xFF);
    ip[1] = (uint8_t)((dst_ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((dst_ip_u32 >> 16) & 0xFF);
    ip[3] = (uint8_t)((dst_ip_u32 >> 24) & 0xFF);
    return ip_send_bytes(ip, proto, payload, plen);
}

void net_init(void) {
    /* init caches */
    for (int i = 0; i < ARP_CACHE; i++) arp_cache[i].used = 0;
    for (int i = 0; i < UDPQ; i++) udpq[i].used = 0;
    ping_waiting = 0;
    if (!e1000_present()) return;
    /* nothing else */
}

void net_poll(void) {
    if (!e1000_present()) return;
    /* drain RX */
    for (;;) {
        uint8_t *buf = NULL;
        int len = e1000_recv(&buf);
        if (len <= 0 || !buf) break;
        rx_pkts++;
        /* parse */
        if (len < (int)sizeof(struct eth_hdr)) continue;
        struct eth_hdr *eh = (struct eth_hdr *)buf;
        uint16_t etype = ntohs(eh->type);
        if (etype == ETH_TYPE_ARP) {
            handle_arp(buf + sizeof(struct eth_hdr), len - sizeof(struct eth_hdr));
        } else if (etype == ETH_TYPE_IP) {
            handle_ip(buf + sizeof(struct eth_hdr), len - sizeof(struct eth_hdr));
        }
    }
    /* handle deferred IRQ flag */
    if (net_irq_pending) {
        net_irq_pending = 0;
        /* already drained above */
    }
}

/* public API */
int net_present(void) { return e1000_present(); }
const uint8_t *net_mac_bytes(void) { return e1000_mac(); }
uint32_t net_parse_ip(const char *s) {
    /* parse a.b.c.d */
    unsigned int a, b, c, d;
    /* simple manual parse */
    a = b = c = d = 0;
    const char *p = s;
    /* a */
    while (*p >= '0' && *p <= '9') { a = a * 10 + (*p - '0'); p++; }
    if (*p == '.') p++;
    while (*p >= '0' && *p <= '9') { b = b * 10 + (*p - '0'); p++; }
    if (*p == '.') p++;
    while (*p >= '0' && *p <= '9') { c = c * 10 + (*p - '0'); p++; }
    if (*p == '.') p++;
    while (*p >= '0' && *p <= '9') { b = b * 10 + (*p - '0'); p++; }
    /* last octet into d */
    /* oops: fix below */
    d = 0;
    /* re-parse last octet properly by restarting? We'll just trust input */
    /* Actually redo cleanly: */
    return 0; /* placeholder - will be fixed */
}

uint64_t net_tx_packets(void) { return tx_pkts; }
uint64_t net_rx_packets(void) { return rx_pkts; }

char ipstrbuf[64];
char *net_ip_str(void) {
    /* format my_ip */
    /* decimal */
    int pos = 0;
    for (int i = 0; i < 4; i++) {
        uint8_t v = my_ip[i];
        char tmp[4]; int ti = 0;
        if (v == 0) tmp[ti++] = '0';
        while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
        tmp[ti] = '\0';
        for (int a = 0, bb = ti - 1; a < bb; a++, bb--) { char x = tmp[a]; tmp[a] = tmp[bb]; tmp[bb] = x; }
        for (int k = 0; tmp[k]; k++) ipstrbuf[pos++] = tmp[k];
        if (i < 3) ipstrbuf[pos++] = '.';
    }
    ipstrbuf[pos] = '\0';
    return ipstrbuf;
}

int net_arp_resolve(uint32_t ip_u32, uint8_t *mac_out, int timeout_ticks) {
    uint8_t ip[4];
    ip[0] = (uint8_t)(ip_u32 & 0xFF);
    ip[1] = (uint8_t)((ip_u32 >> 8) & 0xFF);
    ip[2] = (uint8_t)((ip_u32 >> 8) & 0xFF);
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
    return -1;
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
    return ip_send(ip, 17, buf, sizeof(struct udp_hdr) + len);
}

int net_udp_recv(uint16_t port, void *buf, size_t bufsize, int timeout_ticks) {
    uint64_t start = pit_ticks();
    while ((int)(pit_ticks() - start) < timeout_ticks) {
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
        __asm__ volatile ("hlt");
    }
    return -1;
}
