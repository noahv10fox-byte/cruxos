#ifndef RECON_H
#define RECON_H

#include <stdint.h>

void recon_run(uint32_t ip, void (*out)(const char*));

#endif
