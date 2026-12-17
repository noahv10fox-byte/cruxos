#include "e1000.h"
#include "pci.h"
#include "pmm.h"
#include "vm.h"
#include "serial.h"
#include "heap.h"
#include "pic.h"
#include <stdint.h>
#include <stddef.h>

#define E1000_CTRL    0x0000
#define E1000_STATUS  0x0008
#define E1000_EERD    0x0014
#define E1000_ICR     0x00C0
#define E1000_IMS     0x00D0
#define E1000_RCTL   0x0100
#define E1000_TCTL   0x0400
#define E1000_RDBAL  0x2800
#define E1000_RDBAH  0x2804
#define E1000_RDLEN  0x2808
#define E1000_RDH    0x2810
#define E1000_RDT    0x2818
#define E1000_TDBAL  0x3800
#define E1000_TDBAH  0x3804
#define E1000_TDLEN  0x3808
#define E1000_TDH    0x3810
#define E1000_TDT    0x3818
#define E1000_RAL0   0x5400
#define E1000_RAH0   0x5404

#define RCTL_EN      (1u<<1)
#define RCTL_SBP     (1u<<2)
#define RCTL_UPE     (1u<<3)
#define RCTL_MPE     (1u<<4)
#define RCTL_LBM_NO  (0u<<6)
#define RCTL_BAM     (1u<<15)
#define RCTL_SECRC   (1u<<26)
#define TCTL_EN      (1u<<1)
#define TCTL_PSP     (1u<<3)
#define CTRL_RST     (1u<<26)

#define NUM_RX 32
#define NUM_TX 32
#define BUF_SIZE 2048

struct rx_desc {
    uint64_t addr;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
} __attribute__((packed));

struct tx_desc {
    uint64_t addr;
    uint16_t length;
    uint8_t cso;
    uint8_t cmd;
    uint8_t status;
    uint8_t css;
    uint16_t special;
} __attribute__((packed));

static volatile uint32_t *mmio = 0;
static int present = 0;
static int irq_line = -1;
static uint8_t mac[6] = {0};
static struct rx_desc *rx_descs = 0;
static struct tx_desc *tx_descs = 0;
static uint8_t *rx_buffers[NUM_RX];
static uint8_t *tx_buffers[NUM_TX];
static uint64_t tx_count = 0;
static uint64_t rx_count = 0;

static uint64_t hhdm = 0;

static void mmio_write32(uint32_t off, uint32_t val) {
    mmio[off / 4] = val;
}
static uint32_t mmio_read32(uint32_t off) {
    return mmio[off / 4];
}

static void *map_bar(uint64_t phys, size_t size) {
    if (size == 0) size = 0x20000;
    size_t pages = (size + 4095) / 4096;
    uint64_t base_va = 0xFFFF900000000000ULL;
    for (size_t i = 0; i < pages; i++) {
        vm_map(base_va + i * 4096, phys + i * 4096,
               VM_PRESENT | VM_WRITE | VM_UNCACHED);
    }
    return (void *)base_va;
}

static uint64_t v2p(void *v) {
    return (uint64_t)v - hhdm;
}

static void delay(void) {
    for (volatile int i = 0; i < 1000000; i++) {}
}

int e1000_init(void) {
    hhdm = pmm_hhdm_offset();
    pci_device_t dev;
    if (!pci_find_device(0x8086, 0x100E, &dev)) {
        serial_puts("e1000: not found\n");
        return -1;
    }
    serial_puts("e1000: found\n");
    pci_enable_bus_master(&dev);
    irq_line = dev.irq_line;

    uint32_t bar0 = dev.bar[0] & ~0xFu;
    uint32_t size = pci_bar_size(&dev, 0);
    if (size == 0) size = 0x20000;

    mmio = (volatile uint32_t *)map_bar(bar0, size);

    /* reset */
    uint32_t ctrl = mmio_read32(E1000_CTRL);
    mmio_write32(E1000_CTRL, ctrl | CTRL_RST);
    delay();
    while (mmio_read32(E1000_CTRL) & CTRL_RST) {}

    /* disable interrupts */
    mmio_write32(E1000_IMS, 0);
    (void)mmio_read32(E1000_ICR);

    /* read MAC */
    uint32_t ral = mmio_read32(E1000_RAL0);
    uint32_t rah = mmio_read32(E1000_RAH0);
    mac[0] = (uint8_t)(ral & 0xFF);
    mac[1] = (uint8_t)((ral >> 8) & 0xFF);
    mac[2] = (uint8_t)((ral >> 16) & 0xFF);
    mac[3] = (uint8_t)((ral >> 24) & 0xFF);
    mac[4] = (uint8_t)(rah & 0xFF);
    mac[5] = (uint8_t)((rah >> 8) & 0xFF);

    /* allocate RX ring */
    rx_descs = (struct rx_desc *)pmm_alloc_frame();
    if (!rx_descs) return -1;
    for (int i = 0; i < NUM_RX; i++) {
        rx_buffers[i] = (uint8_t *)pmm_alloc_frame();
        if (!rx_buffers[i]) return -1;
        rx_descs[i].addr = v2p(rx_buffers[i]);
        rx_descs[i].length = 0;
        rx_descs[i].checksum = 0;
        rx_descs[i].status = 0;
        rx_descs[i].errors = 0;
        rx_descs[i].special = 0;
    }

    /* allocate TX ring */
    tx_descs = (struct tx_desc *)pmm_alloc_frame();
    if (!tx_descs) return -1;
    for (int i = 0; i < NUM_TX; i++) {
        tx_buffers[i] = (uint8_t *)pmm_alloc_frame();
        if (!tx_buffers[i]) return -1;
        tx_descs[i].addr = v2p(tx_buffers[i]);
        tx_descs[i].length = 0;
        tx_descs[i].cso = 0;
        tx_descs[i].cmd = 0;
        tx_descs[i].status = 1; /* available */
        tx_descs[i].css = 0;
        tx_descs[i].special = 0;
    }

    /* program RX ring */
    mmio_write32(E1000_RDBAL, (uint32_t)(v2p(rx_descs) & 0xFFFFFFFF));
    mmio_write32(E1000_RDBAH, (uint32_t)((v2p(rx_descs) >> 32) & 0xFFFFFFFF));
    mmio_write32(E1000_RDLEN, NUM_RX * sizeof(struct rx_desc));
    mmio_write32(E1000_RDH, 0);
    mmio_write32(E1000_RDT, NUM_RX - 1);

    /* program TX ring */
    mmio_write32(E1000_TDBAL, (uint32_t)(v2p(tx_descs) & 0xFFFFFFFF));
    mmio_write32(E1000_TDBAH, (uint32_t)((v2p(tx_descs) >> 32) & 0xFFFFFFFF));
    mmio_write32(E1000_TDLEN, NUM_TX * sizeof(struct tx_desc));
    mmio_write32(E1000_TDH, 0);
    mmio_write32(E1000_TDT, 0);

    /* enable RX */
    mmio_write32(E1000_RCTL, RCTL_EN | RCTL_SBP | RCTL_UPE | RCTL_MPE | RCTL_LBM_NO | RCTL_BAM | RCTL_SECRC);
    /* enable TX */
    mmio_write32(E1000_TCTL, TCTL_EN | TCTL_PSP | (15u << 4) | (64u << 12));

    /* enable RX interrupt */
    (void)mmio_read32(E1000_ICR);
    mmio_write32(E1000_IMS, (1u << 7));

    present = 1;
    serial_puts("e1000: init done mac=");
    for (int i = 0; i < 6; i++) {
        char h[3]; int hi = 0;
        uint8_t v = mac[i];
        int d = v >> 4; h[hi++] = (d < 10) ? '0' + d : 'a' + d - 10;
        d = v & 0xF; h[hi++] = (d < 10) ? '0' + d : 'a' + d - 10;
        h[hi] = '\0';
        serial_puts(h);
        if (i < 5) serial_puts(":");
    }
    serial_puts("\n");
    return 0;
}

int e1000_present(void) { return present; }
int e1000_irq_line(void) { return irq_line; }

void e1000_ack_irq(void) {
    if (!present) return;
    (void)mmio_read32(E1000_ICR);
}

const uint8_t *e1000_mac(void) { return mac; }

int e1000_send(const void *data, size_t len) {
    if (!present || !data || len == 0 || len > BUF_SIZE) return -1;
    static int tx_cur = 0;
    int i = tx_cur;
    for (int w = 0; w < 200000; w++) {
        if (tx_descs[i].status & 0x01) break;
    }
    if (!(tx_descs[i].status & 0x01)) return -1;

    for (size_t j = 0; j < len; j++) tx_buffers[i][j] = ((const uint8_t *)data)[j];
    tx_descs[i].addr = v2p(tx_buffers[i]);
    tx_descs[i].length = (uint16_t)len;
    tx_descs[i].cso = 0;
    tx_descs[i].cmd = 0x0B; /* EOP | IFCS | RS */
    tx_descs[i].status = 0;
    tx_descs[i].css = 0;
    tx_descs[i].special = 0;

    tx_cur = (i + 1) % NUM_TX;
    mmio_write32(E1000_TDT, tx_cur);

    for (int w = 0; w < 200000; w++) {
        if (tx_descs[i].status & 0x01) break;
    }
    tx_count++;
    return 0;
}

int e1000_poll_rx(void *buf, size_t bufsize) {
    if (!present || !buf) return -1;
    static int rx_cur = 0;
    int i = rx_cur;
    if (!(rx_descs[i].status & 0x01)) return 0;
    uint16_t len = rx_descs[i].length;
    if (len == 0 || len > BUF_SIZE) {
        rx_descs[i].status = 0;
        uint16_t old = (uint16_t)i;
        rx_cur = (i + 1) % NUM_RX;
        mmio_write32(E1000_RDT, old);
        return 0;
    }
    if (len > bufsize) len = (uint16_t)bufsize;
    for (uint16_t j = 0; j < len; j++) ((uint8_t *)buf)[j] = rx_buffers[i][j];

    rx_descs[i].status = 0;
    uint16_t old = (uint16_t)i;
    rx_cur = (i + 1) % NUM_RX;
    mmio_write32(E1000_RDT, old);
    rx_count++;
    return (int)len;
}

uint64_t e1000_tx_count(void) { return tx_count; }
uint64_t e1000_rx_count(void) { return rx_count; }
