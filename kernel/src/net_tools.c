#include "net_tools.h"
#include "net.h"
#include "vfs.h"
#include "pit.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

extern volatile uint16_t last_tcp_dst_port;
extern volatile uint8_t last_tcp_flags;
extern volatile uint32_t tcp_rx_seq;

/* ---------- sniff_save ---------- */
static struct vfs_node *sniff_save_file = 0;
static size_t sniff_save_pos = 0;

static void sniff_save_cb(const char *t) {
    if (!sniff_save_file || !t) return;
    const char *p = t;
    while (*p) {
        char c = *p++;
        vfs_file_write(sniff_save_file, &c, 1, &sniff_save_pos);
    }
    char nl = '\n';
    vfs_file_write(sniff_save_file, &nl, 1, &sniff_save_pos);
}

int sniff_save(const char *path) {
    if (!path || !*path) return -1;
    struct vfs_node *f = vfs_ensure_file(path);
    if (!f) return -1;
    /* truncate */
    f->size = 0;
    sniff_save_pos = 0;
    sniff_save_file = f;
    sniff_dump_text(sniff_save_cb);
    sniff_save_file = 0;
    return 0;
}

/* ---------- http_get ---------- */
int http_get(uint32_t ip, uint16_t port, const char *path, char *resp, size_t respsz, int *rtt_ticks, int full) {
    if (!net_present()) return -1;
    tcp_resp_clear();
    uint64_t t0 = pit_ticks();
    uint16_t sp = 50001;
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

    /* build request */
    char req[256];
    int ri = 0;
    const char *g = "GET ";
    while (*g && ri < 240) req[ri++] = *g++;
    const char *pp = (path && *path) ? path : "/";
    while (*pp && ri < 240) req[ri++] = *pp++;
    const char *h = " HTTP/1.0\r\nHost: x\r\n\r\n";
    const char *hh = h;
    while (*hh && ri < 255) req[ri++] = *hh++;

    uint32_t c1 = tcp_rx_seq;
    (void)c1;
    tcp_send_seg(ip, port, sp, 3001, 0x18, req, (size_t)ri);

    /* wait for response payload */
    for (int spin = 0; spin < 400000; spin++) {
        net_poll();
        if (tcp_resp_ready) break;
        __asm__ volatile("pause");
    }
    if (!tcp_resp_ready) return -2;

    if (resp && respsz > 0) {
        size_t n = (size_t)tcp_resp_len;
        if (n >= respsz) n = respsz - 1;
        size_t end = n;
        for (size_t i = 0; i < n; i++) {
            resp[i] = (char)tcp_resp_buf[i];
            if (!full && end == n && (tcp_resp_buf[i] == '\r' || tcp_resp_buf[i] == '\n')) end = i;
        }
        resp[end] = '\0';
    }
    return 0;
}

/* ---------- arp_table_print ---------- */
void arp_table_print(void (*out)(const char*)) {
    if (!out) return;
    out("arp table:");
    int n = arp_cache_count();
    for (int i = 0; i < n; i++) {
        uint32_t ip = 0; uint8_t mac[6];
        if (arp_cache_get_entry(i, &ip, mac) != 0) continue;
        char buf[128];
        int bi = 0;
        for (int k = 0; k < 4; k++) {
            char nb[4]; int ni = 0;
            uint8_t vv = (uint8_t)((ip >> (k * 8)) & 0xFF);
            if (vv == 0) nb[ni++] = '0';
            while (vv > 0) { nb[ni++] = '0' + (vv % 10); vv /= 10; }
            nb[ni] = '\0';
            for (int a = 0, b = ni - 1; a < b; a++, b--) { char x = nb[a]; nb[a] = nb[b]; nb[b] = x; }
            for (int z = 0; nb[z]; z++) buf[bi++] = nb[z];
            if (k < 3) buf[bi++] = '.';
        }
        buf[bi++] = ' '; buf[bi++] = '-'; buf[bi++] = '>'; buf[bi++] = ' ';
        static const char *hx = "0123456789abcdef";
        for (int m = 0; m < 6; m++) {
            buf[bi++] = hx[(mac[m] >> 4) & 0xF];
            buf[bi++] = hx[mac[m] & 0xF];
            if (m < 5) buf[bi++] = ':';
        }
        buf[bi] = '\0';
        out(buf);
    }
    if (n == 0) out("(empty)");
}
