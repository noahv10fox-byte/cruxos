static void cmd_spawn(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { print_err("usage: spawn <name>\n"); return; }
    char name[32]; int i=0;
    while (arg[i] && arg[i] != ' ' && i < 31) { name[i]=arg[i]; i++; }
    name[i]='\0';
    task_spawn_demo(name);
    outs("spawned "); outs(name); outs("\n");
}

static void cmd_screen(void) {
    outs("framebuffer=ok\n");
}

static void cmd_vm(void) {
    char tmp[32];
    outs("VM: CR3=");
    uint64_t c = vm_cr3();
    outs("0x");
    for (int b = 60; b >= 0; b -= 4) { int d = (c >> b) & 0xF; outc((d < 10) ? '0' + d : 'a' + d - 10); }
    outs("\n");
    outs("tables=");
    uint64_t t = vm_table_count();
    int ti = 0; if (t == 0) tmp[ti++] = '0'; while (t > 0) { tmp[ti++] = '0' + (t % 10); t /= 10; } tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp); outs("\n");
    outs("mapped_pages=");
    uint64_t p = vm_mapped_pages();
    ti = 0; if (p == 0) tmp[ti++] = '0'; while (p > 0) { tmp[ti++] = '0' + (p % 10); p /= 10; } tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp); outs("\n");
}

static void cmd_vtest(void) {
    uint64_t va = 0x500000000000ULL;
    void *fr = pmm_alloc_frame();
    if (!fr) { print_err("vtest: no frame\n"); return; }
    uint64_t pa = (uint64_t)fr - pmm_hhdm_offset();
    vm_map(va, pa, VM_PRESENT | VM_WRITE);
    volatile uint64_t *ptr = (volatile uint64_t *)va;
    *ptr = 0x123456789abcdef0ULL;
    if (*ptr != 0x123456789abcdef0ULL) { print_err("vtest: data mismatch\n"); }
    else { outs("vtest: map/write/read OK\n"); }
    vm_unmap(va);
    pmm_free_frame(fr);

    void *fr2 = pmm_alloc_frame();
    if (!fr2) { print_err("vtest: no frame2\n"); return; }
    uint64_t pa2 = (uint64_t)fr2 - pmm_hhdm_offset();
    vm_map(va, pa2, VM_PRESENT);
    pf_test_mode = 1;
    pf_test_recovered = 0;
    pf_test_skip = 3;
    __asm__ volatile ("movb $0, (%0)" : : "a"((char *)va) : "memory", "cc");
    pf_test_mode = 0;
    if (pf_test_recovered) outs("vtest: read-only #PF handled OK\n");
    else print_err("vtest: #PF not triggered\n");
    vm_unmap(va);
    pmm_free_frame(fr2);
}

static void cmd_user(void) {
    outs("user: loading ELF...\n");
    uint64_t entry = 0;
    if (elf_load(user_hello, user_hello_len, &entry) != 0) {
        print_err("user: elf load failed\n");
        return;
    }
    uint64_t stack_top = 0x00007f0000000000ULL;
    uint64_t stack_base = stack_top - 4 * 0x1000ULL;
    for (uint64_t va = stack_base; va < stack_top; va += 0x1000ULL) {
        void *fr = pmm_alloc_frame();
        if (!fr) { print_err("user: no stack frame\n"); return; }
        for (int i = 0; i < 4096; i++) ((unsigned char *)fr)[i] = 0;
        vm_map(va, (uint64_t)fr - pmm_hhdm_offset(), VM_PRESENT | VM_WRITE | VM_USER);
    }
    void *kstack = pmm_alloc_contiguous(4);
    if (kstack) tss_set_rsp0((uint64_t)kstack + 4 * 0x1000ULL);

    user_mode_active = 1;
    user_exit_code = 0;
    serial_puts("user: entering ring 3\n");
    user_enter(entry, stack_top);
    serial_puts("user: returned to kernel\n");
    outs("user: done\n");
}

static void cmd_ls(const char *arg) {
    const char *path = (arg && *arg) ? arg : "/";
    struct vfs_node *n = vfs_resolve(path);
    if (!n) { print_err("ls: not found\n"); return; }
    if (n->type != 1) { print_err("ls: not a directory\n"); return; }
    for (struct vfs_node *c = n->child; c; c = c->next) {
        outs(c->name);
        if (c->type == 1) outs("/");
        outs("  ");
    }
    outs("\n");
}

static void cmd_cat(const char *arg) {
    if (!arg || !*arg) { print_err("cat: missing file\n"); return; }
    struct vfs_node *n = vfs_resolve(arg);
    if (!n) { print_err("cat: not found\n"); return; }
    if (n->type != 0) { print_err("cat: not a file\n"); return; }
    size_t pos = 0;
    char buf[256];
    for (;;) {
        int r = vfs_file_read(n, buf, sizeof(buf) - 1, &pos);
        if (r < 0) { print_err("cat: read error\n"); return; }
        if (r == 0) break;
        buf[r] = '\0';
        outs(buf);
    }
}


static void cmd_services(void) {
    int n = init_service_count();
    outs("services: ");
    char tmp[8]; int ti=0; if (n==0) tmp[ti++]='0'; int v=n; while (v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs(tmp); outs("\n");
    for (int i=0;i<n;i++) {
        service_t *sv = init_service_at(i);
        if (!sv) continue;
        outs("  "); outs(sv->name); outs("  stage="); outs(init_stage_name(sv->stage)); outs("  state=");
        switch (sv->state){case SVC_RUNNING: outs("running");break;case SVC_FAILED: outs("failed");break;default: outs("stopped");break;}
        outs("  restarts="); ti=0; v=sv->restarts; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        outs(tmp); outs("\n");
    }
}

static void cmd_uname(void) { outs("CruxOS 0.29.0 x86_64\n"); }
static void cmd_whoami(void) { outs("root\n"); }
static void cmd_pwd(void) { outs("/\n"); }
