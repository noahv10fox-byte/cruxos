#ifndef PIT_H
#define PIT_H
#include <stdint.h>
void pit_init(uint32_t hz);
uint32_t pit_hz(void);
uint64_t pit_ticks(void);
void pit_on_tick(void);
void pit_tick_soft(void);
#endif
