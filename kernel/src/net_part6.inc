int tcp_send_syn(uint32_t dst_ip, uint16_t dst_port, uint16_t src_port, uint32_t seq) {
    uint8_t pkt[60];
    for (int i = 0; i < 60; i++) pkt[i] = 0;
    /* tcp header */
    pkt[0] = (uint8_t)(src_port >> 8); pkt[1] = (uint8_t)(src_port & 0xFF);
    pkt[2] = (uint8_t)(dst_port >> 8); pkt[3] = (uint8_t)(dst_port & 0xFF);
    /* seq */
    pkt[4]=(uint8_t)(seq>>24); pkt[5]=(uint8_t)(seq>>16); pkt[6]=(uint8_t)(seq>>8); pkt[7]=(uint8_t)(seq);
    /* ack 0 */
    /* data offset 5 (20 bytes), flags SYN */
    pkt[12] = (5 << 4);
    pkt[13] = 0x02; /* SYN */
    /* window */
    pkt[14] = 0xFF; pkt[15] = 0xFF;
    /* checksum placeholder */
    uint8_t srcip[4], dstip[4];
    uint32_t ipu = net_parse_ip(net_ip_str());
    /* my_ip */
    /* need my_ip; reconstruct from net_ip_str? simpler: use static */
    /* We'll fetch via net_ip_str parse */
    /* Actually net_parse_ip returns u32 little-endian packed; convert */
    /* Use a helper: parse into array */
    /* Re-parse string */
    {
        const char *s = net_ip_str();
        uint32_t parts[4]={0,0,0,0}; int pi=0;
        for(int i=0;s[i]&&pi<4;i++){ if(s[i]>='0'&&s[i]<='9') parts[pi]=parts[pi]*10+(s[i]-'0'); else if(s[i]=='.') pi++; else break; }
        srcip[0]=(uint8_t)parts[0]; srcip[1]=(uint8_t)parts[1]; srcip[2]=(uint8_t)parts[2]; srcip[3]=(uint8_t)parts[3];
    }
    {
        uint32_t ip = dst_ip;
        dstip[0]=(uint8_t)(ip&0xFF); dstip[1]=(uint8_t)((ip>>8)&0xFF); dstip[2]=(uint8_t)((ip>>16)&0xFF); dstip[3]=(uint8_t)((ip>>24)&0xFF);
    }
    uint16_t csum = tcp_checksum(srcip, dstip, pkt, 20);
    pkt[16]=(uint8_t)(csum>>8); pkt[17]=(uint8_t)(csum&0xFF);
    return net_raw_ip_send(dst_ip, 6, pkt, 20);
}

/* TCP response tracker globals (set in handle_ip for TCP) */
volatile uint16_t last_tcp_dst_port = 0;
volatile uint8_t last_tcp_flags = 0;
volatile uint32_t last_tcp_src_ip = 0;
volatile uint32_t tcp_rx_seq = 0;

/* Phase 13: captured TCP response payload */
volatile int tcp_resp_ready = 0;
volatile int tcp_resp_len = 0;
uint8_t tcp_resp_buf[512];

/* Phase 12: scan state for the Sombra desktop window */
#define SCAN_ARP_MAX 32
static struct { uint32_t ip; uint8_t mac[6]; } scan_arp_last[SCAN_ARP_MAX];
static int scan_arp_last_n = 0;
void scan_reset_arp(void) { scan_arp_last_n = 0; }
void scan_record_arp(uint32_t ip, const uint8_t mac[6]) {
    if (scan_arp_last_n >= SCAN_ARP_MAX) return;
    scan_arp_last[scan_arp_last_n].ip = ip;
    for (int i = 0; i < 6; i++) scan_arp_last[scan_arp_last_n].mac[i] = mac[i];
    scan_arp_last_n++;
}
int scan_last_arp_count(void) { return scan_arp_last_n; }
void scan_last_arp_get(int idx, uint32_t *ip, uint8_t mac[6]) {
    if (idx < 0 || idx >= scan_arp_last_n) {
        if (ip) *ip = 0;
        if (mac) for (int i = 0; i < 6; i++) mac[i] = 0;
        return;
    }
    if (ip) *ip = scan_arp_last[idx].ip;
    if (mac) for (int i = 0; i < 6; i++) mac[i] = scan_arp_last[idx].mac[i];
}

#define SCAN_PORT_MAX 256
static scan_result_t scan_port_last[SCAN_PORT_MAX];
static int scan_port_last_n = 0;
int scan_last_port_count(void) { return scan_port_last_n; }

/* Phase 13: tcp response clear */
void tcp_resp_clear(void) { tcp_resp_ready = 0; tcp_resp_len = 0; }

/* Phase 13: arp cache dump helpers */
int arp_cache_count(void) {
    int n = 0;
    for (int i = 0; i < ARP_CACHE; i++) if (arp_cache[i].used) n++;
    return n;
}
int arp_cache_get_entry(int idx, uint32_t *ip, uint8_t mac[6]) {
    int cur = 0;
    for (int i = 0; i < ARP_CACHE; i++) {
        if (!arp_cache[i].used) continue;
        if (cur == idx) {
            if (ip) *ip = (uint32_t)arp_cache[i].ip[0] | ((uint32_t)arp_cache[i].ip[1] << 8) | ((uint32_t)arp_cache[i].ip[2] << 16) | ((uint32_t)arp_cache[i].ip[3] << 24);
            if (mac) for (int k = 0; k < 6; k++) mac[k] = arp_cache[i].mac[k];
            return 0;
        }
        cur++;
    }
    return -1;
}
int scan_last_port_get(int idx, uint16_t *port, int *state, int *rtt) {
    if (idx < 0 || idx >= scan_port_last_n) return -1;
    if (port) *port = scan_port_last[idx].port;
    if (state) *state = scan_port_last[idx].state;
    if (rtt) *rtt = scan_port_last[idx].rtt_ticks;
    return 0;
}

/* scan ports */
int scan_ports(uint32_t ip, uint16_t start, uint16_t end, scan_result_t *results, int maxres) {
    if (!net_present()) return -1;
    if (maxres <= 0 || !results) return -1;
    int nres = 0;
    uint16_t seqbase = 1000;
    int wide = ((int)end - (int)start) > 32;
    int spin_budget = wide ? 5000 : 16000;
    scan_port_last_n = 0;
    uint64_t scan_start = pit_ticks();
    for (uint16_t port = start; port <= end && nres < maxres; port++) {
        if ((int)(pit_ticks() - scan_start) > 6000) break;
        if (port == 0) continue;
        uint64_t t0 = pit_ticks();
        uint32_t c0 = tcp_rx_seq;
        tcp_send_syn(ip, port, 40000 + (port % 1000), seqbase + port);
        /* wait for response (bounded poll budget, no reliance on timer IRQs) */
        int state = 2; /* 2 = filtered/timeout */
        for (int spin = 0; spin < spin_budget; spin++) {
            net_poll();
            if (tcp_rx_seq != c0 && last_tcp_dst_port == (40000 + (port % 1000))) {
                /* response received */
                if (last_tcp_flags & 0x12) { state = 0; } /* SYN-ACK => open */
                else if (last_tcp_flags & 0x04) { state = 1; } /* RST => closed */
                break;
            }
            __asm__ volatile("pause");
        }
        int rtt = (int)(pit_ticks() - t0);
        results[nres].port = port;
        results[nres].state = state;
        results[nres].rtt_ticks = rtt;
        if (scan_port_last_n < SCAN_PORT_MAX) {
            scan_port_last[scan_port_last_n].port = port;
            scan_port_last[scan_port_last_n].state = state;
            scan_port_last[scan_port_last_n].rtt_ticks = rtt;
            scan_port_last_n++;
        }
        nres++;
        /* small delay */
    }
    return nres;
}

