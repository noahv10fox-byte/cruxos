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
    else if (strcmp(line, "disk") == 0) cmd_disk("");
    else if (strncmp(line, "disk ", 5) == 0) cmd_disk(line + 5);
    else if (strcmp(line, "uname") == 0) cmd_uname();
    else if (strcmp(line, "whoami") == 0) cmd_whoami();
    else if (strcmp(line, "pwd") == 0) cmd_pwd();
    else if (strcmp(line, "services") == 0) cmd_services();
    else if (strcmp(line, "fps") == 0) cmd_fps();
    else if (strcmp(line, "perf") == 0) cmd_perf();
    else if (strcmp(line, "bench") == 0) cmd_bench();
    else if (strcmp(line, "ticks") == 0 || strcmp(line, "uptime") == 0) cmd_ticks();
    else if (strcmp(line, "time") == 0 || strcmp(line, "date") == 0) cmd_time();
    else if (strcmp(line, "rand") == 0) cmd_rand();
    else if (strcmp(line, "tasks") == 0 || strcmp(line, "ps") == 0) cmd_tasks();
    else if (strncmp(line, "spawn ", 6) == 0) cmd_spawn(line + 6);
    else if (strcmp(line, "vm") == 0) cmd_vm();
    else if (strcmp(line, "screen") == 0) cmd_screen();
    else if (strcmp(line, "vtest") == 0) cmd_vtest();
    else if (strcmp(line, "user") == 0) cmd_user();
    else if (strcmp(line, "aes") == 0) cmd_aes(0);
    else if (strcmp(line, "crux") == 0) cmd_crux("");
    else if (strncmp(line, "crux ", 5) == 0) cmd_crux(line + 5);
    else if (strcmp(line, "pacman") == 0) cmd_crux("");
    else if (strncmp(line, "pacman ", 7) == 0) cmd_crux(line + 7);
    else if (strcmp(line, "store") == 0) cmd_crux("");
    else if (strncmp(line, "store ", 6) == 0) cmd_crux(line + 6);
    else if (strcmp(line, "update") == 0) cmd_update("");
    else if (strcmp(line, "fw") == 0) cmd_fw("");
    else if (strncmp(line, "fw ", 3) == 0) cmd_fw(line + 3);
    else if (strcmp(line, "useradd") == 0) cmd_useradd("");
    else if (strncmp(line, "useradd ", 8) == 0) cmd_useradd(line + 8);
    else if (strcmp(line, "login") == 0) cmd_login("");
    else if (strncmp(line, "login ", 6) == 0) cmd_login(line + 6);
