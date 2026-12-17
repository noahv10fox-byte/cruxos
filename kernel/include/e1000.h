#ifndef E1000_H
#define E1000_H

#include <stdint.h>
#include <stddef.h>

int e1000_init(void);
int e1000_present(void);
int e1000_irq_line(void);
void e1000_ack_irq(void);
const uint8_t *e1000_mac(void);
int e1000_send(const void *data, size_t len);
int e1000_poll_rx(void *buf, size_t bufsize);
uint64_t e1000_tx_count(void);
uint64_t e1000_rx_count(void);

#endif
