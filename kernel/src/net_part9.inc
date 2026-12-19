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
