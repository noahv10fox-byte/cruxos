#ifndef NET_TOOLS_H
#define NET_TOOLS_H

#include <stdint.h>
#include <stddef.h>

/* Phase 13: network tools */

/* Save sniff dump to a VFS file. Returns 0 on success. */
int sniff_save(const char *path);

/* HTTP GET: send request, capture response (first line unless full). Returns 0 on response, -1 on failure/timeout. */
int http_get(uint32_t ip, uint16_t port, const char *path, char *resp, size_t respsz, int *rtt_ticks, int full);

/* Print ARP cache table via out callback. */
void arp_table_print(void (*out)(const char*));

#endif
