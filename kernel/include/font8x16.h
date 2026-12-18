#ifndef FONT8X16_H
#define FONT8X16_H
#include <stdint.h>
#include "font8x8.h"

static inline const uint8_t *font8x16_glyph(char c) {
    static uint8_t buf[16];
    int gi = (unsigned char)c;
    if (gi < 32 || gi > 126) gi = 32;
    for (int i = 0; i < 8; i++) {
        buf[i*2] = (uint8_t)font8x8_basic[gi][i];
        buf[i*2+1] = (uint8_t)font8x8_basic[gi][i];
    }
    return buf;
}
#endif
