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
static volatile uint16_t ping_ident = 0x1234;
static volatile int ping_reply_type = 0;
static volatile uint32_t ping_reply_ip = 0;
static uint8_t ip_ttl_next = 64;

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
            (void)src_ip;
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
