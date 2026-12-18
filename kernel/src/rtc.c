#include "rtc.h"
#include <stdint.h>

#define CMOS_ADDR 0x70
#define CMOS_DATA 0x71

static uint8_t cmos_read(uint8_t reg) {
    __asm__ volatile ("outb %0, %1" : : "a"(reg), "Nd"((uint16_t)CMOS_ADDR));
    uint8_t v;
    __asm__ volatile ("inb %1, %0" : "=a"(v) : "Nd"((uint16_t)CMOS_DATA));
    return v;
}

static int bcd2bin(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }

void rtc_init(void) { }

void rtc_read(rtc_time_t *out) {
    if (!out) return;
    while (cmos_read(0x0A) & 0x80) { }
    uint8_t sec = cmos_read(0x00);
    uint8_t min = cmos_read(0x02);
    uint8_t hr  = cmos_read(0x04);
    uint8_t day = cmos_read(0x07);
    uint8_t mon = cmos_read(0x08);
    uint8_t yr  = cmos_read(0x09);
    uint8_t regB = cmos_read(0x0B);
    int bcd = !(regB & 0x04);
    if (bcd) {
        sec = (uint8_t)bcd2bin(sec);
        min = (uint8_t)bcd2bin(min);
        hr  = (uint8_t)bcd2bin(hr & 0x7F) | (hr & 0x80);
        day = (uint8_t)bcd2bin(day);
        mon = (uint8_t)bcd2bin(mon);
        yr  = (uint8_t)bcd2bin(yr);
    }
    if (!(regB & 0x02) && (hr & 0x80)) {
        hr = (uint8_t)(((hr & 0x7F) + 12) % 24);
    }
    out->second = sec;
    out->minute = min;
    out->hour = hr;
    out->day = day;
    out->month = mon;
    out->year = (uint16_t)(2000 + yr);
}

uint8_t rtc_second(void) { rtc_time_t t; rtc_read(&t); return t.second; }
uint8_t rtc_minute(void) { rtc_time_t t; rtc_read(&t); return t.minute; }
uint8_t rtc_hour(void)   { rtc_time_t t; rtc_read(&t); return t.hour; }
