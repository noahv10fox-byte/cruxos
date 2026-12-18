#include "rng.h"
#include "rtc.h"
#include "pit.h"
#include <stdint.h>

static uint64_t rng_state = 88172645463393265ULL;

static uint64_t rdtsc64(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

void rng_init(void) {
    rtc_time_t t;
    rtc_read(&t);
    uint64_t seed = rdtsc64() ^ pit_ticks();
    seed ^= ((uint64_t)t.second << 8) ^ ((uint64_t)t.minute << 16) ^ ((uint64_t)t.hour << 24);
    seed ^= ((uint64_t)t.day << 32) ^ ((uint64_t)t.month << 40) ^ ((uint64_t)t.year << 48);
    if (seed == 0) seed = 88172645463393265ULL;
    rng_state = seed;
}

uint64_t rng_next64(void) {
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    rng_state = x;
    return x;
}

uint32_t rng_next(void) { return (uint32_t)(rng_next64() >> 32); }
