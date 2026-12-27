#include <time.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/time.h>
#ifdef MPU_JZ4740
#include <dingoo/jz4740.h>



// Timer of the processor which makes the ticks: it interrupts the processor 100 times per second.
static struct {
	bool               searched;
	volatile uint16_t* count;    // Its counter, NULL without this timer
	uint32_t           last;     // Last value of the counter, before it starts again from 0
	uint32_t           scale;    // 2^32 divided by the length of a tick
	uint32_t           flag;     // Set at the end of a tick, until the system has counted this tick
	uint32_t           ticks;    // Last results of _ticks_get(), which never goes back
	uint32_t           fraction;
} _timer = { .searched = false, .count = NULL };

static __attribute__((noinline)) void _timer_find() {
	uintptr_t i;
	for(i = 0; (i < 8) && !(REG_CPM_CLKGR & CPM_CLKGR_TCU); i++) {
		uint32_t tempFlag = (1 << i);
		uint32_t tempIRQ  = (i == 0 ? IRQ_TCU0 : (i == 1 ? IRQ_TCU1 : IRQ_TCU2));
		if(!(REG_TCU_TER & tempFlag) || (REG_TCU_TMR & tempFlag) || (REG_INTC_IMR & (1 << tempIRQ)))
			continue;

		uint32_t tempControl = REG_TCU_TCSR(i);
		uint32_t tempFreq    = JZ_EXTAL;
		if(tempControl & TCU_TCSR_PCK_EN)
			tempFreq = __cpm_get_pclk();
		else if(tempControl & TCU_TCSR_RTC_EN)
			tempFreq = JZ_EXTAL2;
		tempFreq >>= (2 * ((tempControl & TCU_TCSR_PRESCALE_MASK) >> TCU_TCSR_PRESCALE_BIT));

		uint32_t tempLength = (REG_TCU_TDFR(i) + 1);
		int32_t  tempError  = ((tempLength * OS_TICKS_PER_SEC) - tempFreq);
		if((tempError < 0 ? -tempError : tempError) > (int32_t)(tempFreq >> 6))
			continue;

		_timer.count = &REG_TCU_TCNT(i);
		_timer.last  = (tempLength - 1);
		_timer.scale = (0xFFFFFFFF / tempLength);
		_timer.flag  = tempFlag;
		break;
	}
	_timer.searched = true;
}

uint32_t _ticks_get(uint32_t* outFraction) {
	if(!_timer.searched)
		_timer_find();

	uint32_t tempStatus = OSCPUSaveSR();
	uint32_t tempCount  = 0;
	if(_timer.count != NULL) {
		// The manual doesn't say if the interrupt comes when the counter gets to its last value or when it leaves this value.
		// Waiting for the latter, 30 us at most, makes them the same.
		uintptr_t tempTries = 10000;
		while(((tempCount = *_timer.count) >= _timer.last) && (--tempTries != 0));
		if(tempTries == 0)
			_timer.count = NULL; // It has stopped.
	}
	uint32_t tempTicks = OSTimeGet();
	if((_timer.count != NULL) && (REG_TCU_TFR & _timer.flag)) {
		// The tick is over, but the system can't count it as long as the interrupts are off.
		tempTicks++;
		tempCount = *_timer.count;
	}

	uint32_t tempFraction = (tempCount < _timer.last ? (tempCount * _timer.scale) : 0);
	if((tempTicks == _timer.ticks) && (tempFraction < _timer.fraction))
		tempFraction = _timer.fraction;
	_timer.ticks    = tempTicks;
	_timer.fraction = tempFraction;
	OSCPURestoreSR(tempStatus);

	*outFraction = tempFraction;
	return tempTicks;
}
#else
uint32_t _ticks_get(uint32_t* outFraction) {
	*outFraction = 0;
	return OSTimeGet();
}
#endif

// There are inUnits in a tick.
static uint32_t _ticks_convert(uint32_t inUnits) {
	uint32_t tempFraction;
	uint32_t tempTicks = _ticks_get(&tempFraction);
	return ((tempTicks * inUnits) + (uint32_t)(((uint64_t)tempFraction * inUnits) >> 32));
}

clock_t clock() {
	return (clock_t)_ticks_convert(CLOCKS_PER_SEC / OS_TICKS_PER_SEC);
}

unsigned int _tick_count_get() {
	return _ticks_convert(GetTickCount_Resolution / OS_TICKS_PER_SEC);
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

__attribute__((weak)) double difftime(time_t time1, time_t time0) {
	return ((double)time1 - (double)time0);
}



static const char _day_names[7][10] = {
	"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};
static const char _month_names[12][10] = {
	"January", "February", "March", "April", "May", "June",
	"July", "August", "September", "October", "November", "December"
};

__attribute__((weak)) char* asctime(const struct tm* tm) {
	static char tempText[32];
	snprintf(tempText, sizeof(tempText), "%.3s %.3s%3d %.2d:%.2d:%.2d %d\n", _day_names[tm->tm_wday],
		_month_names[tm->tm_mon], tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, (tm->tm_year + 1900));
	return tempText;
}

__attribute__((weak)) char* ctime(const time_t* timer) {
	return asctime(localtime(timer));
}

// The names are in English, as in the "C" locale. There is no time zone: %Z writes nothing.
__attribute__((weak)) size_t strftime(char* s, size_t max, const char* format, const struct tm* tm) {
	size_t tempLen = 0;
	for(; *format != '\0'; format++) {
		char        tempText[32];
		const char* tempFormat = NULL; // For the conversions made of several others.
		int         tempValue  = 0;
		int         tempDigits = 0;

		tempText[0] = *format;
		tempText[1] = '\0';
		if(*format == '%') {
			format++;
			tempText[0] = '\0';
			switch(*format) {
				case 'a': snprintf(tempText, sizeof(tempText), "%.3s", _day_names[tm->tm_wday]); break;
				case 'A': strcpy(tempText, _day_names[tm->tm_wday]); break;
				case 'b':
				case 'h': snprintf(tempText, sizeof(tempText), "%.3s", _month_names[tm->tm_mon]); break;
				case 'B': strcpy(tempText, _month_names[tm->tm_mon]); break;
				case 'p': strcpy(tempText, (tm->tm_hour < 12 ? "AM" : "PM")); break;
				case 'e': snprintf(tempText, sizeof(tempText), "%2d", tm->tm_mday); break;
				case 'n': strcpy(tempText, "\n"); break;
				case 't': strcpy(tempText, "\t"); break;
				case '%': strcpy(tempText, "%"); break;

				case 'd': tempDigits = 2; tempValue = tm->tm_mday; break;
				case 'H': tempDigits = 2; tempValue = tm->tm_hour; break;
				case 'I': tempDigits = 2; tempValue = (((tm->tm_hour + 11) % 12) + 1); break;
				case 'j': tempDigits = 3; tempValue = (tm->tm_yday + 1); break;
				case 'm': tempDigits = 2; tempValue = (tm->tm_mon + 1); break;
				case 'M': tempDigits = 2; tempValue = tm->tm_min; break;
				case 'S': tempDigits = 2; tempValue = tm->tm_sec; break;
				case 'U': tempDigits = 2; tempValue = ((tm->tm_yday + 7 - tm->tm_wday) / 7); break;
				case 'w': tempDigits = 1; tempValue = tm->tm_wday; break;
				case 'W': tempDigits = 2; tempValue = ((tm->tm_yday + 7 - ((tm->tm_wday + 6) % 7)) / 7); break;
				case 'y': tempDigits = 2; tempValue = (tm->tm_year % 100); break;
				case 'Y': tempDigits = 4; tempValue = (tm->tm_year + 1900); break;

				case 'c': tempFormat = "%a %b %e %H:%M:%S %Y"; break;
				case 'x':
				case 'D': tempFormat = "%m/%d/%y"; break;
				case 'F': tempFormat = "%Y-%m-%d"; break;
				case 'R': tempFormat = "%H:%M"; break;
				case 'X':
				case 'T': tempFormat = "%H:%M:%S"; break;
				case '\0': format--; break;
			}
			if(tempDigits != 0)
				snprintf(tempText, sizeof(tempText), "%.*d", tempDigits, tempValue);
			if(tempFormat != NULL)
				strftime(tempText, sizeof(tempText), tempFormat, tm);
		}

		size_t tempAdd = strlen(tempText);
		if((tempLen + tempAdd) >= max)
			return 0;
		memcpy(&s[tempLen], tempText, tempAdd);
		tempLen += tempAdd;
	}
	if(max == 0)
		return 0;
	s[tempLen] = '\0';
	return tempLen;
}
