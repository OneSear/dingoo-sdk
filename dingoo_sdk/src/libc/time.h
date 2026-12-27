#ifndef __libc_time_h__
#define __libc_time_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <dingoo/ucos2.h>

typedef unsigned long int clock_t;
typedef long int time_t;

struct tm
{
  int tm_sec;
  int tm_min;
  int tm_hour;
  int tm_mday;
  int tm_mon;
  int tm_year;
  int tm_wday;
  int tm_yday;
  int tm_isdst;
};

// This unit lets the clock run for almost 12 hours before it starts again from 0. See _ticks_get() in dingoo/time.h for its
// precision: about 30 us on the A320, or else 10 ms.
#define CLOCKS_PER_SEC (OS_TICKS_PER_SEC * 1000)

extern clock_t clock();

extern time_t time(time_t* timer);
extern struct tm* localtime(const time_t* timer);
extern struct tm* gmtime(const time_t* timer);
extern time_t mktime(struct tm *tm);
extern double difftime(time_t time1, time_t time0);

extern char*  asctime(const struct tm* tm);
extern char*  ctime(const time_t* timer);
extern char*  ctime_r(const time_t* timer, char* buf);
extern size_t strftime(char* s, size_t max, const char* format, const struct tm* tm);

#ifdef __cplusplus
}
#endif

#endif
