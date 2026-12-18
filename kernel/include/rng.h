#ifndef RNG_H
#define RNG_H
#include <stdint.h>

void rng_init(void);
uint32_t rng_next(void);
uint64_t rng_next64(void);

#endif
