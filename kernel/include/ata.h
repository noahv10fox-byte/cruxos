#pragma once
#include <stdint.h>

void ata_init(void);
int ata_present(void);
/* model string (40 chars, space-padded) into out (>=41 bytes) */
void ata_model(char *out);
/* read/write one 512-byte sector at LBA (LBA28). Returns 0 on success. */
int ata_read_sector(uint32_t lba, uint8_t *buf);
int ata_write_sector(uint32_t lba, const uint8_t *buf);