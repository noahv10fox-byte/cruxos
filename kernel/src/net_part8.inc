/* ---- Phase 15: DNS query ---- */
int dns_query(uint32_t server_ip, const char *name, char *out, size_t outsz, int *rtt_ticks) {
    if (!net_present()) return -1;
    if (!name || !*name) return -1;
    uint64_t t0 = pit_ticks();
    /* build query */
    uint8_t qbuf[256]; int qi = 0;
    uint16_t id = 0x1234;
    qbuf[qi++] = (uint8_t)(id >> 8); qbuf[qi++] = (uint8_t)(id & 0xFF);
    qbuf[qi++] = 0x01; qbuf[qi++] = 0x00; /* flags: recursion desired */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01; /* qdcount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* ancount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* nscount */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x00; /* arcount */
    /* encode name */
    /* handle single label or dotted name */
    /* We'll encode each dot-separated label */
    static char tmpname[256];
    int ti = 0; while (name[ti] && ti < 255) { tmpname[ti] = name[ti]; ti++; }
    tmpname[ti] = 0;
    int pos = 0;
    while (tmpname[pos]) {
        /* find next dot */
        int start = pos;
        while (tmpname[pos] && tmpname[pos] != '.') pos++;
        int lablen = pos - start;
        if (lablen > 63) lablen = 63;
        if (lablen > 0 && qi + 1 + lablen < 250) {
            qbuf[qi++] = (uint8_t)lablen;
            for (int k = 0; k < lablen; k++) qbuf[qi++] = (uint8_t)tmpname[start + k];
        }
        if (tmpname[pos] == '.') pos++;
    }
    qbuf[qi++] = 0; /* root */
    /* type A */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01;
    /* class IN */
    qbuf[qi++] = 0x00; qbuf[qi++] = 0x01;

    /* send via UDP to port 53 */
    int sr = net_udp_send(server_ip, 53, 53000, qbuf, (size_t)qi);
    if (sr < 0) { if (rtt_ticks) *rtt_ticks = (int)(pit_ticks()-t0); return -1; }

    /* wait for response */
    uint8_t rbuf[512];
    int n = net_udp_recv(53000, rbuf, sizeof(rbuf), 2000);
    if (rtt_ticks) *rtt_ticks = (int)(pit_ticks()-t0);
    if (n < 12) return -2; /* timeout/no response */

    /* parse response header */
    uint16_t rid = ((uint16_t)rbuf[0] << 8) | rbuf[1];
    (void)rid;
    uint16_t flags = ((uint16_t)rbuf[2] << 8) | rbuf[3];
    uint16_t qd = ((uint16_t)rbuf[4] << 8) | rbuf[5];
    uint16_t an = ((uint16_t)rbuf[6] << 8) | rbuf[7];
    if ((flags & 0x8000) == 0) return -2; /* not a response */
    if (an == 0) {
        /* NXDOMAIN or no answer */
        if (out && outsz > 0) {
            const char *m = "dns: no answer";
            size_t i = 0; while (m[i] && i < outsz-1) { out[i]=m[i]; i++; } out[i]=0;
        }
        return -3;
    }
    /* skip question section */
    int pos2 = 12;
    /* skip qd questions */
    for (int qi2 = 0; qi2 < qd && pos2 < n; qi2++) {
        /* skip name */
        while (pos2 < n && rbuf[pos2] != 0) {
            if ((rbuf[pos2] & 0xC0) == 0xC0) { pos2 += 2; break; }
            pos2 += rbuf[pos2] + 1;
        }
        if (pos2 < n && rbuf[pos2] == 0) pos2++;
        pos2 += 4; /* type + class */
    }
    /* parse answers */
    for (int ai = 0; ai < an && pos2 < n; ai++) {
        /* skip name (may be pointer) */
        if ((rbuf[pos2] & 0xC0) == 0xC0) pos2 += 2;
        else {
            while (pos2 < n && rbuf[pos2] != 0) pos2 += rbuf[pos2] + 1;
            if (pos2 < n) pos2++;
        }
        if (pos2 + 10 > n) break;
        uint16_t atype = ((uint16_t)rbuf[pos2] << 8) | rbuf[pos2+1];
        uint16_t aclass = ((uint16_t)rbuf[pos2+2] << 8) | rbuf[pos2+3];
        /* uint32_t ttl = ... */
        uint16_t rdlen = ((uint16_t)rbuf[pos2+8] << 8) | rbuf[pos2+9];
        pos2 += 10;
        if (atype == 1 && aclass == 1 && rdlen == 4 && pos2 + 4 <= n) {
            /* A record */
            uint8_t a = rbuf[pos2], b = rbuf[pos2+1], c = rbuf[pos2+2], d = rbuf[pos2+3];
            if (out && outsz > 0) {
                /* build "dns: name -> a.b.c.d" */
                char buf[128]; int bi = 0;
                const char *pr = "dns: "; while (*pr && bi < 120) buf[bi++] = *pr++;
                const char *nn = name; while (*nn && bi < 120) buf[bi++] = *nn++;
                const char *ar = " -> "; while (*ar && bi < 120) buf[bi++] = *ar++;
                /* print ip */
                uint8_t ipb[4] = {a,b,c,d};
                for (int k = 0; k < 4; k++) {
                    char nb[4]; int ni = 0; uint8_t vv = ipb[k];
                    if (vv == 0) nb[ni++] = '0';
                    while (vv > 0) { nb[ni++] = '0' + (vv % 10); vv /= 10; }
                    nb[ni] = 0;
                    for (int x = 0, y = ni - 1; x < y; x++, y--) { char t = nb[x]; nb[x] = nb[y]; nb[y] = t; }
                    for (int z = 0; nb[z] && bi < 120; z++) buf[bi++] = nb[z];
                    if (k < 3 && bi < 120) buf[bi++] = '.';
                }
                buf[bi] = 0;
                size_t i = 0; while (buf[i] && i < outsz - 1) { out[i] = buf[i]; i++; } out[i] = 0;
            }
            return 0;
        }
        pos2 += rdlen;
    }
    if (out && outsz > 0) {
        const char *m = "dns: no A record";
        size_t i = 0; while (m[i] && i < outsz-1) { out[i]=m[i]; i++; } out[i]=0;
    }
    return -3;
}

