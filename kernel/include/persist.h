#pragma once
#include <stdint.h>

/* Save/load the in-memory VFS to/from an ATA disk. Returns 0 on success. */
int persist_save(void);
int persist_load(void);
