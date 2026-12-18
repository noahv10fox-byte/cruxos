#include "recon.h"
#include "net.h"
#include "pit.h"
#include <stdint.h>
#include <stddef.h>

static void put_u64(char *buf, int *bi, uint64_t v) {
    char tmp[24]; int ti = 0;
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = 0;
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    for (int k = 0; tmp[k] && *bi < 120; k++) buf[(*bi)++] = tmp[k];
}

static void put_ip(char *buf, int *bi, uint32_t ip) {
    for (int k = 0; k < 4; k++) {
        uint8_t vv = (uint8_t)((ip >> (k * 8)) & 0xFF);
        char nb[4]; int ni = 0;
        if (vv == 0) nb[ni++] = '0';
        while (vv > 0) { nb[ni++] = '0' + (vv % 10); vv /= 10; }
        nb[ni] = 0;
        for (int a = 0, b = ni - 1; a < b; a++, b--) { char x = nb[a]; nb[a] = nb[b]; nb[b] = x; }
        for (int z = 0; nb[z] && *bi < 120; z++) buf[(*bi)++] = nb[z];
        if (k < 3 && *bi < 120) buf[(*bi)++] = '.';
    }
}

static void put_mac(char *buf, int *bi, const uint8_t mac[6]) {
    static const char *hx = "0123456789abcdef";
    for (int m = 0; m < 6; m++) {
        if (*bi < 120) buf[(*bi)++] = hx[(mac[m] >> 4) & 0xF];
        if (*bi < 120) buf[(*bi)++] = hx[mac[m] & 0xF];
        if (m < 5 && *bi < 120) buf[(*bi)++] = ':';
    }
}

void recon_run(uint32_t ip, void (*out)(const char*)) {
    if (!out) return;
    if (!net_present()) { out("recon: no NIC found"); return; }

    char buf[128]; int bi = 0;
    const char *p = "recon: target ";
    while (*p && bi < 120) buf[bi++] = *p++;
    put_ip(buf, &bi, ip);
    buf[bi] = 0;
    out(buf);

    /* ping */
    int rtt = 0;
    int pr = net_ping(ip, &rtt);
    bi = 0; p = "recon: ping ";
    while (*p && bi < 120) buf[bi++] = *p++;
    if (pr == 0) {
        const char *ok = "reply rtt="; while (*ok && bi < 120) buf[bi++] = *ok++;
        put_u64(buf, &bi, (uint64_t)rtt);
        const char *tk = " ticks"; while (*tk && bi < 120) buf[bi++] = *tk++;
    } else if (pr == -2) {
        const char *m = "send failed"; while (*m && bi < 120) buf[bi++] = *m++;
    } else {
        const char *m = "timeout"; while (*m && bi < 120) buf[bi++] = *m++;
    }
    buf[bi] = 0;
    out(buf);

    /* arp cache lookup */
    bi = 0; p = "recon: arp ";
    while (*p && bi < 120) buf[bi++] = *p++;
    int found_mac = 0;
    uint8_t mac[6];
    int narp = arp_cache_count();
    for (int i = 0; i < narp; i++) {
        uint32_t eip = 0; uint8_t emac[6];
        if (arp_cache_get_entry(i, &eip, emac) == 0 && eip == ip) {
            for (int k = 0; k < 6; k++) mac[k] = emac[k];
            found_mac = 1;
            break;
        }
    }
    if (found_mac) { put_mac(buf, &bi, mac); }
    else {
        /* try a quick resolve */
        if (net_arp_resolve(ip, mac, 20) == 0) { put_mac(buf, &bi, mac); found_mac = 1; }
        else { const char *m = "not found"; while (*m && bi < 120) buf[bi++] = *m++; }
    }
    buf[bi] = 0;
    out(buf);

    /* scan 20 common ports (bounded) */
    static const uint16_t ports[20] = {21,22,23,25,53,80,110,123,135,139,143,443,445,465,587,993,995,3306,3389,8080};
    scan_result_t res[20];
    int nr = 0;
    for (int i = 0; i < 20; i++) {
        scan_result_t one[1];
        int r = scan_ports(ip, ports[i], ports[i], one, 1);
        if (r > 0) { res[nr++] = one[0]; }
    }
    int open_n = 0, closed_n = 0, filt_n = 0;
    for (int i = 0; i < nr; i++) {
        if (res[i].state == 0) {
            open_n++;
            bi = 0; p = "recon: open "; while (*p && bi < 120) buf[bi++] = *p++;
            put_u64(buf, &bi, res[i].port);
            const char *rt = " rtt="; while (*rt && bi < 120) buf[bi++] = *rt++;
            put_u64(buf, &bi, (uint64_t)res[i].rtt_ticks);
            buf[bi] = 0; out(buf);
            /* banner grab (bounded) for open ports */
            char banner[64]; banner[0] = 0;
            int brtt = 0;
            int br = banner_grab(ip, res[i].port, banner, sizeof(banner), &brtt);
            if (br == 0 && banner[0]) {
                bi = 0; p = "recon: banner "; while (*p && bi < 120) buf[bi++] = *p++;
                put_u64(buf, &bi, res[i].port);
                const char *sp = ": "; while (*sp && bi < 120) buf[bi++] = *sp++;
                const char *bb = banner; int cnt = 0; while (*bb && bi < 120 && cnt < 48) { buf[bi++] = *bb++; cnt++; }
                buf[bi] = 0; out(buf);
            }
        } else if (res[i].state == 1) closed_n++;
        else filt_n++;
    }

    /* summary */
    bi = 0; p = "recon: summary ports="; while (*p && bi < 120) buf[bi++] = *p++;
    put_u64(buf, &bi, (uint64_t)nr);
    p = " open="; while (*p && bi < 120) buf[bi++] = *p++;
    put_u64(buf, &bi, (uint64_t)open_n);
    p = " closed="; while (*p && bi < 120) buf[bi++] = *p++;
    put_u64(buf, &bi, (uint64_t)closed_n);
    p = " filtered="; while (*p && bi < 120) buf[bi++] = *p++;
    put_u64(buf, &bi, (uint64_t)filt_n);
    buf[bi] = 0;
    out(buf);
}
