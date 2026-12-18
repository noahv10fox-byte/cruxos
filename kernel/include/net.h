#ifndef NET_H
#define NET_H

#include <stdint.h>
#include <stddef.h>

void net_init(void);
int net_present(void);
const char *net_ip_str(void);
const uint8_t *net_mac_bytes(void);
void net_poll(void);
void net_on_irq(void);
uint64_t net_tx_packets(void);
uint64_t net_rx_packets(void);
int net_arp_resolve(uint32_t ip, uint8_t *mac_out, int timeout_ticks);
int net_ping(uint32_t ip, int *rtt_ticks);
int net_ping_ttl(uint32_t ip, uint8_t ttl, int *rtt_ticks, uint32_t *reply_ip, int *reply_type);
int net_udp_send(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port,
                 const void *data, size_t len);
int net_udp_recv(uint16_t port, void *buf, size_t bufsize, int timeout_ticks);
uint32_t net_parse_ip(const char *s);

/* Phase 11: raw network + sniffer + scans */
#define SNIFF_CAP 64
#define SNIFF_HEX 128

typedef struct {
    int used;
    uint64_t tick;
    uint8_t src_mac[6];
    uint8_t dst_mac[6];
    uint8_t src_ip[4];
    uint8_t dst_ip[4];
    uint16_t src_port;
    uint16_t dst_port;
    uint8_t proto; /* 6 tcp, 17 udp, 1 icmp, 0 other */
    uint16_t len;
    uint8_t hex[SNIFF_HEX];
    int hex_len;
    char summary[96];
} sniff_pkt_t;

void sniff_on(void);
void sniff_off(void);
int sniff_enabled(void);
void sniff_clear(void);
int sniff_count(void);
const sniff_pkt_t *sniff_get(int idx);
void sniff_dump_text(void (*out)(const char*));

/* Phase 12: filter (proto: 0=any,6=tcp,17=udp,1=icmp; ip 0=any) */
void sniff_set_filter(uint8_t proto, uint32_t ip);
void sniff_get_filter(uint8_t *proto, uint32_t *ip);
int sniff_match(const sniff_pkt_t *p);

/* Phase 15: sniff stats counters */
void sniff_stats_reset(void);
void sniff_stats_get(uint64_t *total, uint64_t *arp, uint64_t *ip, uint64_t *icmp, uint64_t *tcp, uint64_t *udp);

/* scan state for UI */
void scan_reset_arp(void);
void scan_record_arp(uint32_t ip, const uint8_t mac[6]);
int scan_last_arp_count(void);
void scan_last_arp_get(int idx, uint32_t *ip, uint8_t mac[6]);
int scan_last_port_count(void);
int scan_last_port_get(int idx, uint16_t *port, int *state, int *rtt);


/* raw send: build ethernet frame manually */
int net_raw_send(const uint8_t *dst_mac, uint16_t eth_type, const void *payload, size_t plen);

/* raw ip send with custom protocol byte */
int net_raw_ip_send(uint32_t dst_ip, uint8_t proto, const void *payload, size_t plen);

/* arp scan: discover hosts on /24, fills ips/mac (returns count) */
int scan_arp(uint32_t base_ip, int *found_count);

/* tcp syn scan: returns number of open ports found; fills arrays */
#define SCAN_MAX 64
typedef struct { uint16_t port; int state; int rtt_ticks; } scan_result_t;
int scan_ports(uint32_t ip, uint16_t start, uint16_t end, scan_result_t *results, int maxres);

/* tcp connect client */
int tcp_connect(uint32_t ip, uint16_t port, const void *data, size_t len, int *rtt_ticks);
int tcp_last_got_response(void);
int tcp_send_syn(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port, uint32_t seq);
int tcp_send_seg(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port,
                 uint32_t seq, uint8_t flags, const void *data, size_t len);

/* Phase 15: DNS query and banner grab */
int dns_query(uint32_t server_ip, const char *name, char *out, size_t outsz, int *rtt_ticks);
int banner_grab(uint32_t ip, uint16_t port, char *out, size_t outsz, int *rtt_ticks);

/* Phase 13: tcp response capture and helpers */
extern volatile int tcp_resp_ready;
extern volatile int tcp_resp_len;
extern uint8_t tcp_resp_buf[512];
void tcp_resp_clear(void);

/* arp table */
int arp_cache_count(void);
int arp_cache_get_entry(int idx, uint32_t *ip, uint8_t mac[6]);

/* sniff save */
int sniff_save(const char *path);

/* arp poison (shadow mode) */
int arp_poison(uint32_t target_ip, uint32_t spoofed_ip, int count);
void arp_poison_stop(void);
int arp_poison_active(void);

/* syn flood (limited) */
int syn_flood(uint32_t ip, uint16_t port, int count);
void syn_flood_stop(void);
int syn_flood_active(void);

/* shadow mode */
void shadow_set(int on);
int shadow_get(void);

#endif
