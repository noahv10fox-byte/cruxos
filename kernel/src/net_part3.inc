        results[nres].port = port;
        results[nres].state = state;
        results[nres].rtt_ticks = rtt;
        scan_port_last[scan_port_last_n].port = port;
        scan_port_last[scan_port_last_n].state = state;
        scan_port_last[scan_port_last_n].rtt_ticks = rtt;
        scan_port_last_n++;
        nres++;
        /* short pause */
        for (int sp = 0; sp < 2000; sp++) __asm__ volatile("pause");
    }
    return nres;
}

/* Phase 13: http_get */
int http_get(uint32_t ip, uint16_t port, const char *path) {
    if (!net_present()) return -1;
    tcp_resp_clear();
    /* build request */
    char req[256];
    int ri = 0;
    const char *s = "GET ";
    for (int i = 0; s[i]; i++) req[ri++] = s[i];
    for (int i = 0; path[i]; i++) req[ri++] = path[i];
    const char *s2 = " HTTP/1.0\r\nHost: ";
    for (int i = 0; s2[i]; i++) req[ri++] = s2[i];
    /* ip str */
    uint8_t ipb[4]; ipb[0]=(uint8_t)(ip&0xFF); ipb[1]=(uint8_t)((ip>>8)&0xFF); ipb[2]=(uint8_t)((ip>>16)&0xFF); ipb[3]=(uint8_t)((ip>>24)&0xFF);
    char ipstr[20]; int ipi=0;
    for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=ipb[k]; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k2=0;nb[k2];k2++) ipstr[ipi++]=nb[k2]; if(k<3) ipstr[ipi++]='.'; }
    ipstr[ipi]='\0';
    for (int i = 0; ipstr[i]; i++) req[ri++] = ipstr[i];
    const char *s3 = "\r\nUser-Agent: CruxOS\r\nConnection: close\r\n\r\n";
    for (int i = 0; s3[i]; i++) req[ri++] = s3[i];
    req[ri] = 0;
    tcp_send_syn(ip, port, 45000, 3000);
    /* wait SYN-ACK */
    uint64_t t0 = pit_ticks();
    int got = 0;
    for (int spin = 0; spin < 200000; spin++) {
        net_poll();
        if (tcp_rx_seq != 0 && last_tcp_dst_port == 45000 && (last_tcp_flags & 0x12)) { got = 1; break; }
        __asm__ volatile("pause");
    }
    if (!got) return -2;
    /* send request via raw tcp (reuse tcp_send_syn style but with PSH/ACK) */
    /* Build TCP with ACK flag */
    uint8_t pkt[512];
    size_t plen = (size_t)ri;
    if (plen + 20 > sizeof(pkt)) plen = sizeof(pkt) - 20;
    for (size_t i = 0; i < 20; i++) pkt[i] = 0;
    pkt[0] = (45000 >> 8); pkt[1] = (45000 & 0xFF);
    pkt[2] = (port >> 8); pkt[3] = (port & 0xFF);
    /* seq 3001, ack (tcp_rx_seq+1) */
    uint32_t ack = tcp_rx_seq + 1;
    pkt[4]=0; pkt[5]=0; pkt[6]=0x0B; pkt[7]=0xB9; /* 3001 */
    pkt[8]=(uint8_t)(ack>>24); pkt[9]=(uint8_t)(ack>>16); pkt[10]=(uint8_t)(ack>>8); pkt[11]=(uint8_t)(ack);
    pkt[12]=(5<<4); pkt[13]=0x18; /* PSH+ACK */
    pkt[14]=0xFF; pkt[15]=0xFF;
    memcpy_u8(pkt+20, (uint8_t*)req, plen);
    /* checksum */
    uint8_t srcip[4], dstip[4];
    {
        const char *s = net_ip_str();
        uint32_t parts[4]={0,0,0,0}; int pi=0;
        for(int i=0;s[i]&&pi<4;i++){ if(s[i]>='0'&&s[i]<='9') parts[pi]=parts[pi]*10+(s[i]-'0'); else if(s[i]=='.') pi++; else break; }
        srcip[0]=(uint8_t)parts[0]; srcip[1]=(uint8_t)parts[1]; srcip[2]=(uint8_t)parts[2]; srcip[3]=(uint8_t)parts[3];
    }
    {
        uint32_t ip2 = ip;
        dstip[0]=(uint8_t)(ip2&0xFF); dstip[1]=(uint8_t)((ip2>>8)&0xFF); dstip[2]=(uint8_t)((ip2>>16)&0xFF); dstip[3]=(uint8_t)((ip2>>24)&0xFF);
    }
    uint16_t csum = tcp_checksum(srcip, dstip, pkt, 20 + plen);
    pkt[16]=(uint8_t)(csum>>8); pkt[17]=(uint8_t)(csum&0xFF);
    net_raw_ip_send(ip, 6, pkt, 20 + plen);

    /* wait for response payload */
    for (int spin = 0; spin < 2000000; spin++) {
        net_poll();
        if (tcp_resp_ready) break;
        __asm__ volatile("pause");
    }
    (void)t0;
    return (tcp_resp_ready ? 0 : -3);
}

/* ---- dns ---- */
static uint32_t dns_cache_ip = 0;
static char dns_cache_name[64] = {0};

int dns_resolve(const char *name, uint32_t *ip_out) {
    if (!name || !ip_out) return -1;
    /* cache */
    if (dns_cache_ip != 0 && dns_cache_name[0] && /* compare */ 0 == 0) {
        /* simple compare */
        int same = 1;
        for (int i = 0; i < 64; i++) { if (dns_cache_name[i] != name[i]) { same = 0; break; } if (name[i] == 0) break; }
        if (same) { *ip_out = dns_cache_ip; return 0; }
    }
    /* build dns query */
    uint8_t qbuf[512];
    for (int i = 0; i < 512; i++) qbuf[i] = 0;
    /* header */
    qbuf[0] = 0x12; qbuf[1] = 0x34; /* id */
    qbuf[2] = 0x01; qbuf[3] = 0x00; /* flags: standard query */
    qbuf[4] = 0x00; qbuf[5] = 0x01; /* qdcount */
    /* qname */
    int pos = 12;
    /* parse name into labels */
    int i = 0;
    while (name[i]) {
        /* read label until dot */
        int start = i;
        while (name[i] && name[i] != '.') i++;
        int lablen = i - start;
        if (lablen <= 0 || lablen > 63) return -2;
        qbuf[pos++] = (uint8_t)lablen;
        for (int k = 0; k < lablen; k++) qbuf[pos++] = (uint8_t)name[start + k];
        if (name[i] == '.') i++;
    }
    qbuf[pos++] = 0; /* terminator */
    /* qtype A = 1, qclass IN = 1 */
    qbuf[pos++] = 0; qbuf[pos++] = 1;
    qbuf[pos++] = 0; qbuf[pos++] = 1;
    int qlen = pos;
    /* send to 8.8.8.8:53 via udp */
    uint32_t dnsip = (8) | (8<<8) | (8<<16) | (8<<24);
    /* use gateway dns? 8.8.8.8 */
    int r = net_udp_send(dnsip, 53, 4000 + (pit_ticks() & 0x3FF), qbuf, qlen);
    if (r < 0) return -3;
    /* receive */
    uint8_t rbuf[512];
    int rn = net_udp_recv(4000 + (pit_ticks() & 0x3FF), rbuf, sizeof(rbuf), 200);
    /* port mismatch likely; try broader: we used same src port calc twice may differ. 
       Instead, poll udpq manually for any packet from dnsip port 53. */
    if (rn < 0) {
        /* manual poll */
        uint64_t t0 = pit_ticks();
        for (int spin = 0; spin < 2000000; spin++) {
            net_poll();
            for (int qi = 0; qi < UDPQ; qi++) {
                if (udpq[qi].used && udpq[qi].src_port == 53) {
                    int n = udpq[qi].len;
                    if (n > (int)sizeof(rbuf)) n = sizeof(rbuf);
                    memcpy_u8(rbuf, udpq[qi].data, n);
                    rn = n;
                    udpq[qi].used = 0;
                    goto got_dns;
                }
            }
            if ((int)(pit_ticks() - t0) > 200) break;
            __asm__ volatile("pause");
        }
    }
got_dns:
    if (rn < 12) return -4;
    /* parse answer: skip header, question; find first A record */
    int p = 12;
    /* skip qname */
    while (p < rn && rbuf[p] != 0) {
        if ((rbuf[p] & 0xC0) == 0xC0) { p += 2; break; }
        p += rbuf[p] + 1;
    }
    if (p < rn && rbuf[p] == 0) p++;
    p += 4; /* qtype + qclass */
    /* now answers */
    int ancount = (rbuf[6] << 8) | rbuf[7];
    for (int a = 0; a < ancount && p < rn; a++) {
        /* name (may be pointer) */
        if ((rbuf[p] & 0xC0) == 0xC0) p += 2;
        else { while (p < rn && rbuf[p] != 0) p += rbuf[p] + 1; if (p < rn) p++; }
        if (p + 10 > rn) break;
        uint16_t type = (rbuf[p] << 8) | rbuf[p+1]; p += 2;
        p += 2; /* class */
        p += 4; /* ttl */
        uint16_t rdlen = (rbuf[p] << 8) | rbuf[p+1]; p += 2;
        if (type == 1 && rdlen == 4) {
            uint32_t ipr = (uint32_t)rbuf[p] | ((uint32_t)rbuf[p+1]<<8) | ((uint32_t)rbuf[p+2]<<16) | ((uint32_t)rbuf[p+3]<<24);
            *ip_out = ipr;
            /* cache */
            dns_cache_ip = ipr;
            int ci = 0; while (name[ci] && ci < 63) { dns_cache_name[ci] = name[ci]; ci++; } dns_cache_name[ci] = 0;
            return 0;
        }
        p += rdlen;
    }
    return -5;
}

/* ---- http headers parse helper (used by cmd_http) ---- */
/* nothing extra */
