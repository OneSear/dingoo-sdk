#include <time.h>
#include <stdint.h>
#ifdef MPU_JZ4740
#include <dingoo/jz4740.h>
#endif

clock_t clock() {
	return (clock_t)(OSTimeGet() * (CLOCKS_PER_SEC / OS_TICKS_PER_SEC));
}

// Number of seconds since 1970 according to the real-time clock, if the firmware has set it.
time_t time(time_t* timer) {
	time_t tempTime = -1;
#ifdef MPU_JZ4740
	// The manual asks to read the counter until it gives the same value twice.
	uint32_t tempSeconds;
	do {
		tempSeconds = REG_RTC_RSR;
	} while(tempSeconds != REG_RTC_RSR);
	tempTime = tempSeconds;
#endif
	if(timer != NULL)
		*timer = tempTime;
	return tempTime;
}



static const uint8_t _month_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static struct tm tm_storage;

static int _year_days(int inYear) {
	return ((((inYear % 4) == 0) && ((inYear % 100) != 0)) || ((inYear % 400) == 0) ? 366 : 365);
}

// There is no time zone: the local time is the one of the clock.
struct tm* localtime(const time_t* timer)
{
	long int tempDays    = (*timer / 86400);
	long int tempSeconds = (*timer % 86400);
	if(tempSeconds < 0) {
		tempSeconds += 86400;
		tempDays--;
	}
	tm_storage.tm_hour = (tempSeconds / 3600);
	tm_storage.tm_min  = ((tempSeconds / 60) % 60);
	tm_storage.tm_sec  = (tempSeconds % 60);
	tm_storage.tm_wday = ((tempDays + 25000 * 7 + 4) % 7); // 1970 began on a Thursday.

	int tempYear = 1970;
	while(tempDays < 0)
		tempDays += _year_days(--tempYear);
	while(tempDays >= _year_days(tempYear))
		tempDays -= _year_days(tempYear++);
	tm_storage.tm_year = (tempYear - 1900);
	tm_storage.tm_yday = tempDays;

	int tempMonth, tempLength;
	for(tempMonth = 0;; tempMonth++) {
		tempLength = _month_days[tempMonth];
		if((tempMonth == 1) && (_year_days(tempYear) == 366))
			tempLength++;
		if(tempDays < tempLength)
			break;
		tempDays -= tempLength;
	}
	tm_storage.tm_mon   = tempMonth;
	tm_storage.tm_mday  = (tempDays + 1);
	tm_storage.tm_isdst = 0;

	return &tm_storage;
}

struct tm* gmtime(const time_t* timer)
{
	return localtime(timer);
}

// Also brings each field back into its range, as the C standard asks.
time_t mktime(struct tm *tm)
{
	int tempYear  = (tm->tm_year + 1900 + (tm->tm_mon / 12));
	int tempMonth = (tm->tm_mon % 12);
	if(tempMonth < 0) {
		tempMonth += 12;
		tempYear--;
	}
	if((tempYear < 1901) || (tempYear > 2038))
		return -1;

	int i;
	int64_t tempTime = (tm->tm_mday - 1);
	for(i = 1970; i < tempYear; i++)
		tempTime += _year_days(i);
	for(i = tempYear; i < 1970; i++)
		tempTime -= _year_days(i);
	for(i = 0; i < tempMonth; i++)
		tempTime += _month_days[i];
	if((tempMonth > 1) && (_year_days(tempYear) == 366))
		tempTime++;
	tempTime = ((((((tempTime * 24) + tm->tm_hour) * 60) + tm->tm_min) * 60) + tm->tm_sec);

	time_t tempOut = (time_t)tempTime;
	if(tempOut != tempTime)
		return -1;
	*tm = *localtime(&tempOut);
	return tempOut;
}
