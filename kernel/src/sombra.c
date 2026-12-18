#include "sombra.h"
#include "net.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

void sombra_status_print(void (*out)(const char*)) {
    if (!out) return;
    char buf[128];
    int bi = 0;
    const char *p = "sombra: shadow=";
    while (*p && bi < 120) buf[bi++] = *p++;
    if (shadow_get()) { buf[bi++] = 'o'; buf[bi++] = 'n'; }
    else { buf[bi++] = 'o'; buf[bi++] = 'f'; buf[bi++] = 'f'; }
    /* sniff */
    const char *s = " sniff=";
    while (*s && bi < 120) buf[bi++] = *s++;
    if (sniff_enabled()) { buf[bi++] = 'o'; buf[bi++] = 'n'; }
    else { buf[bi++] = 'o'; buf[bi++] = 'f'; buf[bi++] = 'f'; }
    /* packets */
    s = " packets=";
    while (*s && bi < 120) buf[bi++] = *s++;
    char tmp[24]; int ti = 0; uint64_t v = sniff_count();
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    for (int k = 0; tmp[k] && bi < 120; k++) buf[bi++] = tmp[k];
    /* arp */
    s = " arp=";
    while (*s && bi < 120) buf[bi++] = *s++;
    ti = 0; v = (uint64_t)scan_last_arp_count();
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    for (int k = 0; tmp[k] && bi < 120; k++) buf[bi++] = tmp[k];
    /* ports */
    s = " ports=";
    while (*s && bi < 120) buf[bi++] = *s++;
    ti = 0; v = (uint64_t)scan_last_port_count();
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    for (int k = 0; tmp[k] && bi < 120; k++) buf[bi++] = tmp[k];
    buf[bi] = '\0';
    out(buf);
}
