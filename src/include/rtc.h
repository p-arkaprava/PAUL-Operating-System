/* src/include/rtc.h - read the date and time from the CMOS real-time clock. */
#ifndef PAULOS_RTC_H
#define PAULOS_RTC_H

#include <stdint.h>

struct rtc_time {
    uint16_t year;
    uint8_t  month, day;
    uint8_t  hour, minute, second;
};

void rtc_read(struct rtc_time *t);

#endif
