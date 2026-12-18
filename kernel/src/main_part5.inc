static void process_line(void) {
    outs("\n");
    while (linelen > 0 && (line[linelen-1] == ' ' || line[linelen-1] == '\t')) linelen--;
    line[linelen] = '\0';

    if (linelen == 0) { prompt(); return; }

    if (hist_count < HIST) {
        strcpy(history[hist_count], line);
        hist_count++;
    } else {
        for (int i = 1; i < HIST; i++) strcpy(history[i-1], history[i]);
        strcpy(history[HIST-1], line);
    }
    hist_pos = hist_count;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_CMD, 2, pid, 0, 0, 0, line);
    }

    if (strcmp(line, "help") == 0) cmd_help();
    else if (strcmp(line, "about") == 0) cmd_about();
    else if (strcmp(line, "theme") == 0) { desktop_set_theme(0); outs("theme: dark\n"); }
    else if (strncmp(line, "theme ", 6) == 0) {
        const char *a = line + 6; while (*a == ' ') a++;
        if (strcmp(a, "light") == 0) { desktop_set_theme(1); outs("theme: light\n"); }
        else if (strcmp(a, "dark") == 0) { desktop_set_theme(0); outs("theme: dark\n"); }
        else print_err("usage: theme [light|dark]\n");
    }
    else if (strcmp(line, "clear") == 0) cmd_clear();
    else if (strncmp(line, "echo ", 5) == 0) cmd_echo(line + 5);
    else if (strcmp(line, "echo") == 0) outs("\n");
    else if (strcmp(line, "mem") == 0) cmd_mem();
    else if (strcmp(line, "fps") == 0) cmd_fps();
    else if (strcmp(line, "ticks") == 0 || strcmp(line, "uptime") == 0) cmd_ticks();
    else if (strcmp(line, "tasks") == 0 || strcmp(line, "ps") == 0) cmd_tasks();
    else if (strncmp(line, "spawn ", 6) == 0) cmd_spawn(line + 6);
    else if (strcmp(line, "vm") == 0) cmd_vm();
    else if (strcmp(line, "screen") == 0) cmd_screen();
    else if (strcmp(line, "vtest") == 0) cmd_vtest();
    else if (strcmp(line, "user") == 0) cmd_user();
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
    else {
        print_err("unknown command: ");
        outs(line);
        outs("\n");
    }
    prompt();
}
