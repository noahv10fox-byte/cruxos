void kmain(void) {
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) { for (;;) __asm__ volatile ("hlt"); }
    uint64_t hhdm_offset = 0;
    if (hhdm_request.response != NULL) hhdm_offset = hhdm_request.response->offset;

    fb_info_t fbinfo;
    fbinfo.address = 0;
    if (fb_request.response != NULL && fb_request.response->framebuffer_count > 0) {
        struct limine_framebuffer *lfb = fb_request.response->framebuffers[0];
        uint64_t addr = (uint64_t)lfb->address;
        if (addr < 0xffff800000000000ULL && hhdm_offset != 0) addr += hhdm_offset;
        fbinfo.address = (void *)addr;
        fbinfo.width = lfb->width;
        fbinfo.height = lfb->height;
        fbinfo.pitch = lfb->pitch;
        fbinfo.bpp = lfb->bpp;
        fbinfo.red_shift = lfb->red_mask_shift;
        fbinfo.green_shift = lfb->green_mask_shift;
        fbinfo.blue_shift = lfb->blue_mask_shift;
    }

    serial_init();
    serial_puts("CruxOS v0.22.0\n");
    serial_puts("hhdm=");
    {
        char hx[19]; int i=0; hx[i++]='0'; hx[i++]='x';
        for (int b=60;b>=0;b-=4){ int d=(hhdm_offset>>b)&0xF; hx[i++]= (d<10)?'0'+d:'a'+d-10; }
        hx[i]='\0';
        serial_puts(hx);
        serial_puts("\n");
    }

    struct limine_memmap_response *mm = 0;
    if (memmap_request.response != NULL) mm = memmap_request.response;
    pmm_init(mm, hhdm_offset);
    heap_init();
    vm_init();
    vfs_init();
    /* create /linux dir and hello binary in VFS */
    vfs_mkdir("/linux");
    {
        vfs_create("/linux/hello");
        struct vfs_node *n = vfs_resolve("/linux/hello");
        if (n) {
            size_t pos = 0;
            vfs_file_write(n, linux_hello_blob, linux_hello_blob_len, &pos);
        }
    }
    /* expose busybox in VFS if provided as a Limine module */
    vfs_mkdir("/bin");
    if (module_request.response != NULL) {
        struct limine_module_response *mr = module_request.response;
        for (uint64_t mi = 0; mi < mr->module_count; mi++) {
            struct limine_file *mf = mr->modules[mi];
            if (!mf || !mf->address || mf->size == 0) continue;
            const char *pp = mf->path;
            int is_busy = 0;
            if (pp) {
                size_t pl = 0;
                while (pp[pl]) pl++;
                if (pl >= 7 && pp[pl-7]=='b' && pp[pl-6]=='u' && pp[pl-5]=='s' && pp[pl-4]=='y' && pp[pl-3]=='b' && pp[pl-2]=='o' && pp[pl-1]=='x') is_busy = 1;
            }
            if (!is_busy) continue;
            uint64_t addr = (uint64_t)mf->address;
            if (addr < 0xffff800000000000ULL && hhdm_offset != 0) addr += hhdm_offset;
            vfs_create("/bin/busybox");
            struct vfs_node *bnb = vfs_resolve("/bin/busybox");
            if (bnb) {
                size_t pos = 0;
                vfs_file_write(bnb, (const void *)addr, mf->size, &pos);
            }
            break;
        }
    }
    gdt_init();
    telemetry_init();
    task_init();

    pic_init();
    for (int i = 1; i < 16; i++) pic_set_mask(i);
    idt_init();
    __asm__ volatile ("sti");
    pit_init(100);
    syscall_init();
    linux_syscall_init();
    net_init();
    if (net_present() && e1000_irq_line() >= 0) pic_clear_mask((uint8_t)e1000_irq_line());

    serial_puts("Type 'help' for commands.\n\n");
    vga_init(&fbinfo);
    if (fbinfo.address) vm_uncache_range((uint64_t)fbinfo.address, fbinfo.width * fbinfo.height * 4);

    /* enable timer/interrupts early so splash can animate by ticks */
    pic_clear_mask(0);
    __asm__ volatile ("sti");
    desktop_boot_splash(1, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    keyboard_init();
    mouse_init();
    desktop_boot_splash(2, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    pic_clear_mask(1);
    pic_clear_mask(12);
    desktop_boot_splash(3, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(4, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_init();
    desktop_boot_splash(5, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(6, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_set_active(1);
    prompt();

