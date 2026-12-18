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
    serial_puts("CruxOS v0.20.0\n");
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
    gdt_init();
    telemetry_init();
    task_init();

    pic_init();
    for (int i = 1; i < 16; i++) pic_set_mask(i);
    idt_init();
    __asm__ volatile ("sti");
    pit_init(100);
    syscall_init();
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

    uint64_t last_render = 0;
    for (;;) {
        if (desktop_active()) {
            desktop_handle_mouse();
            uint64_t now = pit_ticks();
            if (now - last_render >= 3) {
                desktop_render();
                last_render = now;
            }
        } else {
            vga_tick();
        }
        if (!keyboard_has_char()) {
            for (int poll = 0; poll < 2000 && !keyboard_has_char(); poll++) {
                uint8_t st;
                __asm__ volatile("inb $0x64, %0" : "=a"(st));
                if (st & 0x01) {
                    uint8_t b;
                    __asm__ volatile("inb $0x60, %0" : "=a"(b));
                    if (st & 0x20) mouse_on_byte(b);
                    else keyboard_on_scancode(b);
                } else {
                    pit_tick_soft();
                }
                __asm__ volatile("pause");
            }
            if (!keyboard_has_char()) { yield(); __asm__ volatile("pause"); }
            continue;
        }
        int c = keyboard_getc();
        if (desktop_active()) desktop_handle_key(c);
        if (c == KEY_ENTER) {
            process_line();
            linelen = 0;
            continue;
        }
        if (c == KEY_BACKSPACE) {
            if (linelen > 0) {
                linelen--;
                line[linelen] = '\0';
                if (!desktop_active()) {
                    vga_backspace();
                    serial_puts("\b \b");
                }
            }
            continue;
        }
        if (c == KEY_UP) {
            if (hist_count > 0 && hist_pos > 0) {
                hist_pos--;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]);
                linelen = strlen(line);
                if (!desktop_active()) outs(line);
            }
            continue;
        }
        if (c == KEY_DOWN) {
            if (hist_pos < hist_count - 1) {
                hist_pos++;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]);
                linelen = strlen(line);
                if (!desktop_active()) outs(line);
            } else {
                hist_pos = hist_count;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                linelen = 0;
                line[0] = '\0';
            }
            continue;
        }
        if (c == KEY_TAB) {
            for (int i = 0; i < 4 && linelen < LINE - 1; i++) {
                line[linelen++] = ' ';
                outc(' ');
            }
            continue;
        }
        if (c == KEY_ESC) {
            while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
            linelen = 0;
            line[0] = '\0';
            continue;
        }
        if (c >= 32 && c < 127 && linelen < LINE - 1) {
            line[linelen++] = (char)c;
            line[linelen] = '\0';
            if (!desktop_active()) outc((char)c);
        }
    }
}
