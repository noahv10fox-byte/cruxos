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
int net_udp_send(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port,
                 const void *data, size_t len);
int net_udp_recv(uint16_t port, void *buf, size_t bufsize, int timeout_ticks);
uint32_t net_parse_ip(const char *s);

#endif
