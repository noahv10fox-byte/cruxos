    uint64_t last_render = 0;
    for (;;) {
        if (desktop_active()) {
            desktop_handle_mouse();
            uint64_t now = pit_ticks();
            if (desktop_needs_render() || (now - last_render >= 3)) {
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
