#include "ata.h"
#include <stddef.h>

static inline uint8_t inb(uint16_t p){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline void outb(uint16_t p, uint8_t v){ __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline uint16_t inw(uint16_t p){ uint16_t r; __asm__ volatile("inw %1,%0":"=a"(r):"Nd"(p)); return r; }
static inline void outw(uint16_t p, uint16_t v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }

#define ATA_DATA 0x1F0
#define ATA_ERR  0x1F1
#define ATA_SEC  0x1F2
#define ATA_LO   0x1F3
#define ATA_MID  0x1F4
#define ATA_HI   0x1F5
#define ATA_DRV  0x1F6
#define ATA_CMD  0x1F7
#define ATA_CTL  0x3F6
#define ATA_STAT_BSY 0x80
#define ATA_STAT_DRQ 0x08
#define ATA_STAT_ERR 0x01
#define ATA_CMD_IDENTIFY 0xEC
#define ATA_CMD_READ  0x20
#define ATA_CMD_WRITE 0x30

static int ata_ok = 0;
static char ata_model_str[41];

static void delay400ns(void){ for (volatile int i=0;i<4;i++) inb(ATA_CTL); }

static int wait_bsy_clear(int timeout){ 
    while (timeout-- > 0) { if (!(inb(ATA_CMD) & ATA_STAT_BSY)) return 0; }
    return -1;
}
static int wait_drq(int timeout){
    while (timeout-- > 0) {
        uint8_t st = inb(ATA_CMD);
        if (st & ATA_STAT_ERR) return -1;
        if (st & ATA_STAT_DRQ) return 0;
    }
    return -1;
}

void ata_init(void) {
    ata_ok = 0;
    for (int i=0;i<41;i++) ata_model_str[i]=0;
    outb(ATA_DRV, 0xA0);
    delay400ns();
    outb(ATA_SEC, 0);
    outb(ATA_LO, 0);
    outb(ATA_MID, 0);
    outb(ATA_HI, 0);
    outb(ATA_CMD, ATA_CMD_IDENTIFY);
    delay400ns();
    uint8_t st = inb(ATA_CMD);
    if (st == 0) { return; }
    if (wait_bsy_clear(100000) != 0) return;
    if (wait_drq(100000) != 0) return;
    uint16_t buf[256];
    for (int i=0;i<256;i++) buf[i] = inw(ATA_DATA);
    int mi = 0;
    for (int w=27; w<27+20; w++) {
        uint16_t v = buf[w];
        char hi = (char)(v >> 8);
        char lo = (char)(v & 0xFF);
        if (mi < 40) ata_model_str[mi++] = hi;
        if (mi < 40) ata_model_str[mi++] = lo;
    }
    while (mi > 0 && ata_model_str[mi-1] == ' ') { ata_model_str[mi-1]=0; mi--; }
    ata_ok = 1;
}

int ata_present(void) { return ata_ok; }

void ata_model(char *out) {
    if (!out) return;
    int i=0;
    while (i<40 && ata_model_str[i]) { out[i]=ata_model_str[i]; i++; }
    out[i]=0;
}

int ata_read_sector(uint32_t lba, uint8_t *buf) {
    if (!ata_ok || !buf) return -1;
    if (wait_bsy_clear(100000) != 0) return -1;
    outb(ATA_DRV, 0xE0 | ((lba >> 24) & 0x0F));
    delay400ns();
    outb(ATA_SEC, 1);
    outb(ATA_LO, (uint8_t)(lba & 0xFF));
    outb(ATA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_HI, (uint8_t)((lba >> 16) & 0xFF));
    outb(ATA_CMD, ATA_CMD_READ);
    delay400ns();
    if (wait_bsy_clear(100000) != 0) return -1;
    if (wait_drq(100000) != 0) return -1;
    for (int i=0;i<256;i++) {
        uint16_t w = inw(ATA_DATA);
        buf[i*2] = (uint8_t)(w & 0xFF);
        buf[i*2+1] = (uint8_t)(w >> 8);
    }
    return 0;
}

int ata_write_sector(uint32_t lba, const uint8_t *buf) {
    if (!ata_ok || !buf) return -1;
    if (wait_bsy_clear(100000) != 0) return -1;
    outb(ATA_DRV, 0xE0 | ((lba >> 24) & 0x0F));
    delay400ns();
    outb(ATA_SEC, 1);
    outb(ATA_LO, (uint8_t)(lba & 0xFF));
    outb(ATA_MID, (uint8_t)((lba >> 8) & 0xFF));
    outb(ATA_HI, (uint8_t)((lba >> 16) & 0xFF));
    outb(ATA_CMD, ATA_CMD_WRITE);
    delay400ns();
    if (wait_bsy_clear(100000) != 0) return -1;
    if (wait_drq(100000) != 0) return -1;
    for (int i=0;i<256;i++) {
        uint16_t w = (uint16_t)buf[i*2] | ((uint16_t)buf[i*2+1] << 8);
        outw(ATA_DATA, w);
    }
    outb(ATA_CMD, 0xE7);
    delay400ns();
    wait_bsy_clear(100000);
    return 0;
}