static void cmd_dns(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: dns <name>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char nbuf[128]; int ni=0; while (arg[ni] && arg[ni]!=' ' && arg[ni]!='\t' && ni<127) { nbuf[ni]=arg[ni]; ni++; } nbuf[ni]=0;
    char resp[128]; resp[0]=0; int rtt=0;
    int r = dns_query(net_parse_ip("10.0.2.3"), nbuf, resp, sizeof(resp), &rtt);
    if (r==0) { outs(resp); outs("\n"); }
    else if (r==-2) outs("dns: timeout (no response)\n");
    else if (r==-3) { outs(resp); outs("\n"); }
    else outs("dns: query failed\n");
}
