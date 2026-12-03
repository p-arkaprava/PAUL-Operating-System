/* src/lib/datetime.c - calendar arithmetic (Day 32).
 *
 * The Gregorian rule: a leap year is divisible by 4, except centuries,
 * except centuries divisible by 400 (so 1900 was not, 2000 was).
 *
 * day_of_week is Tomohiko Sakamoto's method: treat January and February
 * as months 13 and 14 of the PREVIOUS year (so the leap day is at the
 * end of a "year"), then a small table of month offsets does the rest. */
#include "datetime.h"

int is_leap_year(int y)
{
    return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

int days_in_month(int y, int m)
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12)
        return 0;
    return days[m - 1] + (m == 2 && is_leap_year(y));
}

int day_of_week(int y, int m, int d)
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3)
        y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

const char *month_name(int m)
{
    static const char *const names[12] = {
        "January", "February", "March", "April", "May", "June", "July",
        "August", "September", "October", "November", "December" };
    return (m >= 1 && m <= 12) ? names[m - 1] : "?";
}

const char *weekday_name(int wd)
{
    static const char *const names[7] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    return (wd >= 0 && wd < 7) ? names[wd] : "?";
}
