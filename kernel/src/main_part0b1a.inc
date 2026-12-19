static void cmd_help(void) {
    outs("Commands:\n");
    outs("  help   - list commands\n");
    outs("  about  - CruxOS info\n");
    outs("  clear  - clear screen\n");
    outs("  echo   - print text\n");
    outs("  mem    - show PMM memory usage\n");
    outs("  fps    - current render fps\n");
    outs("  perf   - performance snapshot (fps, frame, input latency, ram, heap)\n");
    outs("  bench  - render benchmark (30 frames)\n");
    outs("  ticks  - show PIT tick count\n");
    outs("  time/date - show RTC date and time\n");
    outs("  rand   - show random number\n");
    outs("  tasks  - list tasks (ps)\n");
    outs("  spawn <name> - create a demo task\n");
    outs("  vm     - show virtual memory status\n");
    outs("  vtest  - test VM map/unmap and #PF\n");
    outs("  screen - show framebuffer status\n");
    outs("  ls [path] - list directory\n");
    outs("  cat <file> - print file\n");
    outs("  write <file> <text> - write text to a file\n");
    outs("  mkdir <path> - create directory\n");
    outs("  rm <path> - remove file or empty dir\n");
    outs("  tree - show whole filesystem\n");
    outs("  user   - run user-space demo program\n");
    outs("  linux <path> - run Linux ELF64 static binary\n");
    outs("  net    - show network status\n");
    outs("  arp    - resolve gateway and show ARP cache\n");
    outs("  ping <ip> - send ICMP echo\n");
    outs("  udp <ip> <port> <text> - send UDP datagram\n");
    outs("  events - show recent telemetry events\n");
    outs("  trace <pid> - show events for a process\n");
    outs("  log level <n> - set telemetry detail level 0..3\n");
    outs("  log save <path> - dump telemetry to ramfs file\n");
    outs("  theme [light|dark] - switch desktop theme\n");
    outs("  sniff <on|off|dump|clear|save|filter> - packet capture\n");
    outs("  sniff save <path> - save capture to file\n");
    outs("  http get <ip> <port> <path> - HTTP GET\n");
    outs("  recon <ip> - ping, arp and common-port scan (banner grab)\n");
    outs("  dns <ip> [name] / nslookup <name> - DNS query\n");
    outs("  sniff stats - protocol counters\n");
    outs("  crack <hash> [words...] - sha256 wordlist demo\n");
    outs("  arp table - show ARP cache\n");
    outs("  sombra status - Sombra summary\n");
    outs("  scan arp [baseip] - ARP host scan\n");
    outs("  scan ports <ip> [start-end] - TCP SYN scan\n");
    outs("  tcp <ip> <port> <text> - TCP connect and send\n");
    outs("  spoof arp <target> <spoofed> <count> - ARP poison (shadow)\n");
    outs("  synflood <ip> <port> <count> - SYN flood (shadow)\n");
    outs("  traceroute <ip> - 5 hops max, bounded\n");
    outs("  ports <ip> [start-end] - small port scan summary\n");
    outs("  banner <ip> <port> - read first service bytes\n");
    outs("  banner show - show last banner\n");
    outs("  sniff save <path> - save captured packets to VFS\n");
    outs("  sniff clear - clear packets and counters\n");
    outs("  sha256 <text> - SHA-256 hash\n");
    outs("  crc32 <text> - CRC32 hash\n");
    outs("  crypt <enc|dec> <path> <key> - RC4 file encrypt/decrypt\n");
    outs("  shadow <on|off> - toggle shadow mode\n");
    outs("  aes    - AES-128 self-test\n");
    outs("  crux/pacman/store <list|search|install|remove|update> - package manager\n");
    outs("  update - apply pending rolling update (rollback on failure)\n");
    outs("  fw <on|off|add allow|block <port>|list|clear> - firewall\n");
    outs("  useradd <name> - add user\n");
    outs("  login <name> - log in as user\n");
    outs("  disk        - show ATA disk info\n");
    outs("  disk save   - save VFS to ATA disk\n");
    outs("  disk load   - load VFS from ATA disk\n");
    outs("  halt   - power off\n");
}

static void cmd_about(void) {
        outs("CruxOS v0.35.0\n");
     outs("Freestanding x86_64 kernel, Limine boot, QEMU.\n");
     outs("Phase 30: real performance and stability, measured inside the OS.\n");
}

static void cmd_clear(void) {
    vga_clear();
    serial_puts("\033[2J\033[H");
}

static void cmd_echo(const char *arg) {
    outs(arg);
    outs("\n");
}
