    else if (strncmp(line, "ls", 2) == 0) { const char *a = line + 2; while (*a == ' ') a++; cmd_ls(a); }
    else if (strncmp(line, "cat", 3) == 0) { const char *a = line + 3; while (*a == ' ') a++; cmd_cat(a); }
    else if (strncmp(line, "write ", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_write(a); }
    else if (strncmp(line, "mkdir", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_mkdir(a); }
    else if (strncmp(line, "rm", 2) == 0) { const char *a = line + 2; while (*a == ' ') a++; cmd_rm(a); }
    else if (strcmp(line, "tree") == 0) cmd_tree();
    else if (strcmp(line, "net") == 0) cmd_net();
    else if (strcmp(line, "arp") == 0) cmd_arp();
    else if (strcmp(line, "arp table") == 0) cmd_arp_table();
    else if (strncmp(line, "http", 4) == 0) { const char *a = line + 4; while (*a == ' ') a++; cmd_http(a); }
    else if (strncmp(line, "recon ", 6) == 0) {
        const char *a = line + 6; while (*a == ' ') a++;
        if (!*a) { print_err("usage: recon <ip>\n"); }
        else { void cb(const char *t){ outs(t); outs("\n"); } recon_run(net_parse_ip(a), cb); }
    }
    else if (strncmp(line, "dns ", 4) == 0) { const char *a = line + 4; while (*a == ' ') a++; cmd_dns(a); }
    else if (strcmp(line, "dns") == 0) cmd_dns("");
    else if (strncmp(line, "nslookup ", 9) == 0) { const char *a = line + 9; while (*a == ' ') a++; cmd_dns(a); }
    else if (strcmp(line, "nslookup") == 0) cmd_dns("");
    else if (strncmp(line, "crack ", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_crack(a); }
    else if (strcmp(line, "crack") == 0) cmd_crack("");
    else if (strcmp(line, "sombra status") == 0 || strcmp(line, "shadow status") == 0) cmd_sombra_status();
    else if (strncmp(line, "ping ", 5) == 0) cmd_ping(line + 5);
    else if (strncmp(line, "udp ", 4) == 0) cmd_udp(line + 4);
    else if (strcmp(line, "events") == 0) cmd_events();
    else if (strncmp(line, "trace ", 6) == 0) cmd_trace(line + 6);
    else if (strcmp(line, "trace") == 0) cmd_trace("");
    else if (strncmp(line, "log ", 4) == 0) cmd_log(line + 4);
    else if (strcmp(line, "log") == 0) cmd_log("");
    else if (strcmp(line, "halt") == 0) cmd_halt();
    else if (strncmp(line, "sniff", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_sniff(a); }
    else if (strncmp(line, "scan", 4) == 0) { const char *a = line + 4; while (*a == ' ') a++; cmd_scan(a); }
    else if (strncmp(line, "tcp", 3) == 0) { const char *a = line + 3; while (*a == ' ') a++; cmd_tcp(a); }
    else if (strncmp(line, "spoof", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_spoof(a); }
    else if (strncmp(line, "synflood", 8) == 0) { const char *a = line + 8; while (*a == ' ') a++; cmd_synflood(a); }
    else if (strncmp(line, "traceroute", 10) == 0) { const char *a = line + 10; while (*a == ' ') a++; cmd_traceroute(a); }
    else if (strncmp(line, "ports", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_ports(a); }
    else if (strncmp(line, "banner", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_banner(a); }
    else if (strncmp(line, "sha256", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_sha256(a); }
    else if (strncmp(line, "crc32", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_crc32(a); }
    else if (strncmp(line, "crypt", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_crypt(a); }
    else if (strncmp(line, "shadow", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_shadow(a); }
    else if (strncmp(line, "wallpaper", 9) == 0) { const char *a = line + 9; while (*a == ' ') a++; cmd_wallpaper(a); }
    else if (strncmp(line, "linux ", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_linux(a); }
    else if (strcmp(line, "linux") == 0) cmd_linux("");
    else {
        print_err("unknown command: ");
        outs(line);
        outs("\n");
    }
    prompt();
}
