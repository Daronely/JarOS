/*
 * JarOS 0.2.0 - Real Time Clock (CMOS).
 *
 * The classic PC RTC behind ports 0x70/0x71. Handles the update-in-
 * progress flag, BCD and binary modes, and validates the result before
 * reporting time to the user (see the `date` command contract).
 */
#include "rtc.h"

static inline void outb(uint16_t port, uint8_t v)
{
    __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static inline uint8_t inb(uint16_t port)
{
    uint8_t v;
    __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port));
    return v;
}

#define RTC_ADDR 0x70
#define RTC_DATA 0x71

#define RTC_SEC   0x00
#define RTC_MIN   0x02
#define RTC_HOUR  0x04
#define RTC_DAY   0x07
#define RTC_MON   0x08
#define RTC_YEAR  0x09
#define RTC_REGA  0x0A
#define RTC_REGB  0x0B

static uint8_t cmos_read(uint8_t reg)
{
    outb(RTC_ADDR, reg);
    return inb(RTC_DATA);
}

static int rtc_updating(void)
{
    outb(RTC_ADDR, RTC_REGA);
    return (inb(RTC_DATA) & 0x80) != 0;
}

static int rtc_valid(const struct rtc_time *t)
{
    return t->year >= 2000 && t->year <= 2099 &&
           t->month >= 1 && t->month <= 12 &&
           t->day >= 1 && t->day <= 31 &&
           t->hour < 24 && t->minute < 60 && t->second < 60;
}

int rtc_read(struct rtc_time *t)
{
    /* wait for a safe window (max ~10 ms of spins) */
    for (int spin = 0; spin < 200000 && rtc_updating(); spin++)
        ;

    uint8_t sec = cmos_read(RTC_SEC);
    uint8_t min = cmos_read(RTC_MIN);
    uint8_t hour = cmos_read(RTC_HOUR);
    uint8_t day = cmos_read(RTC_DAY);
    uint8_t mon = cmos_read(RTC_MON);
    uint8_t year = cmos_read(RTC_YEAR);

    uint8_t regb = cmos_read(RTC_REGB);

    if (!(regb & 0x04)) {  /* BCD mode */
        sec = (uint8_t)((sec & 0x0F) + ((sec >> 4) * 10));
        min = (uint8_t)((min & 0x0F) + ((min >> 4) * 10));
        hour = (uint8_t)((hour & 0x0F) + ((hour >> 4) * 10));
        day = (uint8_t)((day & 0x0F) + ((day >> 4) * 10));
        mon = (uint8_t)((mon & 0x0F) + ((mon >> 4) * 10));
        year = (uint8_t)((year & 0x0F) + ((year >> 4) * 10));
    }

    t->second = sec;
    t->minute = min;
    t->hour = hour & 0x3F;           /* 24h format */
    t->day = day;
    t->month = mon;
    t->year = (uint16_t)(2000 + year); /* PCs shipped after 2000 */

    return rtc_valid(t);
}

int rtc_available(void)
{
    struct rtc_time t;
    return rtc_read(&t);
}
