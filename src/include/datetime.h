/* src/include/datetime.h - calendar arithmetic (Day 32). Pure functions. */
#ifndef PAULOS_DATETIME_H
#define PAULOS_DATETIME_H

int is_leap_year(int year);
int days_in_month(int year, int month);          /* month 1-12          */
int day_of_week(int year, int month, int day);   /* 0 = Sunday          */
const char *month_name(int month);               /* "January"           */
const char *weekday_name(int wday);              /* "Sunday"            */

#endif
