/* src/drivers/rtc.c - CMOS real-time clock (Motorola MC146818 and clones).
 *
 * The RTC is a battery-backed chip that keeps counting while the PC is
 * off. Its registers live behind another INDEX/DATA port pair:
 *     outb(0x70, register);   value = inb(0x71);
 *
 * Two traps the code below handles:
 *   1. The chip updates its registers once a second. Reading during an
 *      update can give a torn value (e.g. 12:59:59 -> 12:00:00), so we
 *      read until two consecutive reads agree.
 *   2. Values are often stored as BCD (0x59 means 59, not 89) and the
 *      hour may be 12-hour with a PM flag. Status register B says which.
 */
#include "rtc.h"
#include "io.h"

#define CMOS_INDEX 0x70
#define CMOS_DATA  0x71

#define RTC_SECONDS  0x00
#define RTC_MINUTES  0x02
#define RTC_HOURS    0x04
#define RTC_DAY      0x07
#define RTC_MONTH    0x08
#define RTC_YEAR     0x09
#define RTC_STATUS_A 0x0A    /* bit 7: update in progress           */
#define RTC_STATUS_B 0x0B    /* bit 1: 24-hour mode, bit 2: binary  */

static uint8_t cmos_read(uint8_t reg)
{
    outb(CMOS_INDEX, reg);   /* bit 7 of this port also masks NMI; we leave it 0 */
    io_wait();
    return inb(CMOS_DATA);
}

static int update_in_progress(void)
{
    return cmos_read(RTC_STATUS_A) & 0x80;
}

static void read_raw(struct rtc_time *t)
{
    while (update_in_progress())
        ;
    t->second = cmos_read(RTC_SECONDS);
    t->minute = cmos_read(RTC_MINUTES);
    t->hour   = cmos_read(RTC_HOURS);
    t->day    = cmos_read(RTC_DAY);
    t->month  = cmos_read(RTC_MONTH);
    t->year   = cmos_read(RTC_YEAR);
}

static uint8_t bcd_to_bin(uint8_t v)
{
    return (uint8_t)((v & 0x0F) + (v >> 4) * 10);
}

void rtc_read(struct rtc_time *t)
{
    struct rtc_time last;

    read_raw(t);
    do {                              /* repeat until two reads agree */
        last = *t;
        read_raw(t);
    } while (last.second != t->second || last.minute != t->minute ||
             last.hour != t->hour || last.day != t->day ||
             last.month != t->month || last.year != t->year);

    uint8_t status_b = cmos_read(RTC_STATUS_B);
    int pm = t->hour & 0x80;          /* PM flag (12-hour mode only) */
    t->hour &= 0x7F;

    if (!(status_b & 0x04)) {         /* BCD mode: convert */
        t->second = bcd_to_bin(t->second);
        t->minute = bcd_to_bin(t->minute);
        t->hour   = bcd_to_bin(t->hour);
        t->day    = bcd_to_bin(t->day);
        t->month  = bcd_to_bin(t->month);
        t->year   = bcd_to_bin((uint8_t)t->year);
    }
    if (!(status_b & 0x02))           /* 12-hour mode: 12 AM -> 0, 1 PM -> 13, 12 PM -> 12 */
        t->hour = (uint8_t)(t->hour % 12 + (pm ? 12 : 0));

    t->year += 2000;                  /* RTC stores only 2 digits */
}
