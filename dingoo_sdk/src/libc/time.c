#include <time.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dingoo/time.h>
#ifdef MPU_JZ4740
#include <dingoo/jz4740.h>



// The ticks of the firmware come from the real-time clock: one every 328 periods of its 32 768 Hz crystal, that is 10.01 ms,
// and nothing tells where the current one is. The SDK therefore starts a timer of its own, which nothing else uses: it counts
// 46 875 times per second from the 12 MHz crystal, whatever the clock of the processor, and never interrupts it. Its 16 bits
// start again from 0 every 1.4 s: the ticks tell how many times it did so between two readings.
#define _TIMER_CHANNEL 5
#define _TIMER_FLAGS   ((1 << _TIMER_CHANNEL) | (1 << (_TIMER_CHANNEL + 16)))

enum { _TIMER_NONE, _TIMER_STARTED, _TIMER_STILL, _TIMER_RUNS, _TIMER_LOST };

static struct {
	uint8_t  state;
	uint8_t  still;    // Readings in a row where it had not moved although it should have
	uint16_t last;     // Last value of the timer
	uint32_t os;       // Tick of the last reading
	uint32_t check;    // Tick when it was first found still
	uint32_t ticks;    // Time: hundredths of a second, each being 1875 quarters of a step of the timer
	uint32_t quarters;
	uint32_t offset;   // Hundredths to add to the time of the ticks, once the timer is lost
	uint32_t given;    // Last results of _ticks_get(), which never goes back
	uint32_t given_fraction;
} _timer = { .state = _TIMER_NONE };

static __attribute__((noinline)) void _timer_start(uint32_t inTicks) {
	_timer.state = _TIMER_LOST;
	if(REG_CPM_CLKGR & CPM_CLKGR_TCU)
		return;
	REG_TCU_TSCR = (1 << _TIMER_CHANNEL); // Its clock runs.
	REG_TCU_TECR = (1 << _TIMER_CHANNEL);
	REG_TCU_TMSR = _TIMER_FLAGS;          // No interrupt: the firmware restarts the console when it gets one it doesn't know.
	REG_TCU_TCSR(_TIMER_CHANNEL) = (TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE256);
	REG_TCU_TDFR(_TIMER_CHANNEL) = 0xFFFF;
	REG_TCU_TDHR(_TIMER_CHANNEL) = 0xFFFF;
	REG_TCU_TCNT(_TIMER_CHANNEL) = 0;
	REG_TCU_TFCR = _TIMER_FLAGS;
	REG_TCU_TESR = (1 << _TIMER_CHANNEL);
	_timer.state    = _TIMER_STARTED;
	_timer.last     = 0;
	_timer.os       = inTicks;
	_timer.ticks    = (inTicks + (inTicks >> 10)); // The time of the ticks alone, see below.
	_timer.quarters = (((inTicks & 1023) * 1875) >> 10);
}

uint32_t _ticks_get(uint32_t* outFraction) {
	uint32_t tempStatus = OSCPUSaveSR();
	uint32_t tempOS     = OSTimeGet();
	if(_timer.state == _TIMER_NONE)
		_timer_start(tempOS);

	uint32_t tempTicks, tempFraction;
	uint32_t tempCount = (_timer.state != _TIMER_LOST ? REG_TCU_TCNT(_TIMER_CHANNEL) : 0);
	uint32_t tempPast  = (tempOS - _timer.os);
	uint32_t tempSteps = ((tempCount - _timer.last) & 0xFFFF);
	// It should move in 3 ticks. But it also comes back to the same value every 1.4 s: it is only given up when two
	// readings in a row, 3 ticks apart or more, find it where it was.
	if(tempSteps != 0) {
		_timer.still = 0;
		if(_timer.state != _TIMER_LOST)
			_timer.state = _TIMER_RUNS;
	} else if(_timer.state == _TIMER_STARTED) {
		if(tempPast >= 3) {
			_timer.state = _TIMER_STILL;
			_timer.check = tempOS;
		}
	} else if(_timer.state == _TIMER_STILL) {
		if((tempOS - _timer.check) >= 3)
			_timer.state = _TIMER_LOST;
	} else if((_timer.state == _TIMER_RUNS) && (tempPast >= 3) && (++_timer.still >= 2)) {
		// The time goes on from the last reading, with the ticks.
		_timer.offset = (_timer.ticks - (_timer.os + (_timer.os >> 10)));
		_timer.state  = _TIMER_LOST;
	}

	if(_timer.state == _TIMER_RUNS) {
		if(tempPast > 100000) {
			// A quarter of an hour without any reading. The two crystals may differ by more than half a turn of the timer
			// after such a time: the ticks alone tell how long it was.
			_timer.ticks += (tempPast + (tempPast >> 10));
			tempSteps = 0;
		} else {
			// A tick lasts 15 375 000 / 32 768 steps: the turns of the timer are those which the reading doesn't show.
			uint32_t tempAll = (uint32_t)(((uint64_t)tempPast * 15375000) >> 15);
			if(tempAll > (tempSteps + 0x8000))
				tempSteps += ((tempAll - tempSteps + 0x8000) & ~0xFFFF);
		}
		_timer.quarters += (tempSteps << 2);
		_timer.ticks    += (_timer.quarters / 1875);
		_timer.quarters %= 1875;
		_timer.last      = tempCount;
		_timer.os        = tempOS;
		tempTicks        = _timer.ticks;
		tempFraction     = (_timer.quarters * 2290649); // 2^32 / 1875
	} else {
		// The ticks alone: each lasts 1025 / 1024 hundredths of a second.
		tempTicks    = (tempOS + (tempOS >> 10) + _timer.offset);
		tempFraction = ((((tempOS & 1023) * 1875) >> 10) * 2290649);
	}

	if(((int32_t)(tempTicks - _timer.given) < 0) || ((tempTicks == _timer.given) && (tempFraction < _timer.given_fraction))) {
		tempTicks    = _timer.given;
		tempFraction = _timer.given_fraction;
	}
	_timer.given          = tempTicks;
	_timer.given_fraction = tempFraction;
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

bool _ticks_fine(void) {
#ifdef MPU_JZ4740
	return ((_timer.state == _TIMER_RUNS) || (_timer.state == _TIMER_STARTED));
#else
	return false;
#endif
}

clock_t clock() {
	return (clock_t)_ticks_convert(CLOCKS_PER_SEC / OS_TICKS_PER_SEC);
}

unsigned int _tick_count_get() {
	return _ticks_convert(GetTickCount_Resolution / OS_TICKS_PER_SEC);
}

// The A320 has no calendar: the firmware uses its real-time clock to count the ticks. The time is therefore the number of
// seconds since the console was switched on.
time_t time(time_t* timer) {
	time_t tempTime = -1;
#ifdef MPU_JZ4740
	uint32_t tempFraction;
	tempTime = (time_t)(_ticks_get(&tempFraction) / OS_TICKS_PER_SEC);
#endif
	if(timer != NULL)
		*timer = tempTime;
	return tempTime;
}

// Waits for at least inMicroseconds: asleep as long as whole ticks remain, since the system can't wait for less, then awake.
int usleep(unsigned int inMicroseconds) {
	uint32_t tempFraction;
	uint32_t tempTicks = _ticks_get(&tempFraction);
	uint64_t tempStart = (((uint64_t)tempTicks * 10000) + (((uint64_t)tempFraction * 10000) >> 32));
	uint32_t tempLeft  = inMicroseconds;
	while(tempLeft != 0) {
		// OSTimeDly() ends with a tick, the first one being already on its way: it never lasts more than what it is given.
		uint32_t tempSleep = (tempLeft / 10010);
		bool     tempMore  = (tempSleep > 0xFFFE);
		if(tempMore)
			tempSleep = 0xFFFE;
#ifdef MPU_JZ4740
		if(!_ticks_fine() && !tempMore) {
			// Without the timer, the time only moves with the ticks, and nothing tells how much of the current one is left:
			// one more, so that the wait is never too short, then the loop of the firmware for the rest. A tick lasts
			// 10 250 000 / 1024 microseconds.
			if(tempSleep != 0)
				OSTimeDly(tempSleep + 1);
			tempLeft -= (uint32_t)(((uint64_t)tempSleep * 10250000) >> 10);
			if(tempLeft != 0)
				delay_ms((tempLeft + 999) / 1000);
			return 0;
		}
#endif
		if(tempSleep != 0)
			OSTimeDly(tempSleep);
		tempTicks = _ticks_get(&tempFraction);
		uint64_t tempPast = ((((uint64_t)tempTicks * 10000) + (((uint64_t)tempFraction * 10000) >> 32)) - tempStart);
		tempLeft = (tempPast >= inMicroseconds ? 0 : (inMicroseconds - (uint32_t)tempPast));
	}
	return 0;
}

unsigned int sleep(unsigned int inSeconds) {
	while(inSeconds > 4000) {
		usleep(4000000000u);
		inSeconds -= 4000;
	}
	usleep(inSeconds * 1000000);
	return 0;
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
