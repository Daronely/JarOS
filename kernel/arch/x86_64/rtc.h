/*
 * JarOS 0.4.0 - Real Time Clock (CMOS).
 */
#ifndef JAROS_ARCH_RTC_H
#define JAROS_ARCH_RTC_H

#include <stdint.h>

struct rtc_time {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
};

/* Read the RTC; returns 1 when the values look trustworthy. */
int rtc_read(struct rtc_time *t);
/* Returns 1 when the RTC reads back sane (the `date` command only
 * reports time when this is true). */
int rtc_available(void);

#endif /* JAROS_ARCH_RTC_H */
