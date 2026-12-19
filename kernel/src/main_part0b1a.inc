static void cmd_echo(const char *arg) {
    if (!arg) { outs("\n"); return; }
    while (*arg == ' ' || *arg == '\t') arg++;
    outs(arg);
    outs("\n");
}

static void cmd_ver(void) {
    outs("CruxOS v0.28.0 (x86_64)  (c) Ciberespai\n");
}

static void cmd_curl(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { print_err("usage: curl <url>\n"); return; }
    http_fetch(arg);
}

static void cmd_wget(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { print_err("usage: wget <url>\n"); return; }
    http_fetch(arg);
}

static void cmd_mkdir(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { print_err("usage: mkdir <path>\n"); return; }
    char path[256];
    make_path(path, sizeof(path), arg);
    if (vfs_mkdir(path) != 0) { print_err("mkdir: failed\n"); }
}

static void cmd_help(void) {
    outs("CruxOS v0.28.0 (x86_64)  (c) Ciberespai\n");
    outs("  help  - this message\n");
    outs("  about - about CruxOS\n");
    outs("  ver   - version\n");
    outs("  uname - system name\n");
    outs("  whoami - current user\n");
    outs("  date  - current RTC date\n");
    outs("  time  - current RTC time\n");
    outs("  datetime - date and time\n");
    outs("  uptime - ticks since boot\n");
    outs("  mem   - physical memory\n");
    outs("  vmem  - memory view\n");
    outs("  free  - memory summary\n");
    outs("  tasks - task list\n");
    outs("  ps    - process list\n");
    outs("  kill <pid> - end process\n");
    outs("  ls [path]  - list files\n");
    outs("  cat <file> - print file\n");
    outs("  touch <file> - create file\n");
    outs("  echo <text> - print text\n");
    outs("  write <file> <text> - write file\n");
    outs("  append <file> <text> - append file\n");
    outs("  mkdir <path> - make directory\n");
    outs("  rm <path> - remove file\n");
    outs("  rmdir <path> - remove dir\n");
    outs("  cp <src> <dst> - copy\n");
    outs("  mv <src> <dst> - move\n");
    outs("  pwd - print cwd\n");
    outs("  cd <path> - change dir\n");
    outs("  stat <path> - node info\n");
    outs("  tree [path] - tree view\n");
    outs("  fs   - fs info\n");
    outs("  hexdump <file> - hex dump\n");
    outs("  strings <file> - printable strings\n");
    outs("  head <file> [n] - first lines\n");
    outs("  tail <file> [n] - last lines\n");
    outs("  wc <file> - line/word/byte count\n");
    outs("  grep <pat> <file> - search text\n");
    outs("  find <path> <name> - find by name\n");
    outs("  edit <file> - simple line editor\n");
    outs("  net / ifconfig / ping / arp / dhcp / dns / http / wget / curl / tcp / udp\n");
    outs("  ping6 / ip6 / tcp6 / udp6 - IPv6 basics\n");
    outs("  trace <ip> - traceroute\n");
    outs("  scan <ip> <p1> <p2> - port scan\n");
    outs("  sniff start|stop|dump - packet capture\n");
    outs("  sombra - shadow mode\n");
    outs("  crack <hash> - hash lab\n");
    outs("  aes - AES-128 self test\n");
    outs("  crux/pacman/store <list|search|install|remove|update> - package manager\n");
    outs("  update - rolling update with rollback\n");
    outs("  fw <on|off|list|add|clear> - firewall rules\n");
    outs("  useradd <name> <pass> - add user\n");
    outs("  login <name> <pass> - login\n");
    outs("  linux [path] - run linux ELF\n");
    outs("  gui  - open desktop\n");
    outs("  exit / shutdown / halt / reboot\n");
}
