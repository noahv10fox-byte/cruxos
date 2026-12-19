int desktop_wallpaper(void) { return current_wp; }

void desktop_shutdown(void) { __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604)); for (;;) __asm__ volatile ("hlt"); }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
int desktop_get_theme(void) { return desktop_theme; }
void desktop_draw(void) { desktop_render(); }
