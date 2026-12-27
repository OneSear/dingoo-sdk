#include <time.h>

// For a <time.h> that would not declare it.
extern char* ctime_r(const time_t* timer, char* buf);

static const char    _names[] = "SunMonTueWedThuFriSatJanFebMarAprMayJunJulAugSepOctNovDec";
static const uint8_t _month_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static int _year_days(int inYear) {
	return ((((inYear % 4) == 0) && ((inYear % 100) != 0)) || ((inYear % 400) == 0) ? 366 : 365);
}

static void _two_digits(char* outText, int inValue, char inPad) {
	outText[0] = (inValue < 10 ? inPad : (char)('0' + (inValue / 10)));
	outText[1] = (char)('0' + (inValue % 10));
}

// ctime() without the memory that localtime() and asctime() share between all the tasks: the date is computed here, as
// localtime() does it. The text is the same one, which takes 26 bytes of buf: "Thu Jan  1 00:00:00 1970\n" and its end.
char* ctime_r(const time_t* timer, char* buf) {
	long int tempDays    = (*timer / 86400);
	long int tempSeconds = (*timer % 86400);
	if(tempSeconds < 0) {
		tempSeconds += 86400;
		tempDays--;
	}
	int tempWeekDay = (int)((tempDays + 25000 * 7 + 4) % 7); // 1970 began on a Thursday.

	int tempYear = 1970;
	while(tempDays < 0)
		tempDays += _year_days(--tempYear);
	while(tempDays >= _year_days(tempYear))
		tempDays -= _year_days(tempYear++);

	int tempMonth, tempLength;
	for(tempMonth = 0;; tempMonth++) {
		tempLength = _month_days[tempMonth];
		if((tempMonth == 1) && (_year_days(tempYear) == 366))
			tempLength++;
		if(tempDays < tempLength)
			break;
		tempDays -= tempLength;
	}

	int i;
	for(i = 0; i < 3; i++) {
		buf[i]     = _names[(tempWeekDay * 3) + i];
		buf[4 + i] = _names[21 + (tempMonth * 3) + i];
	}
	buf[3] = buf[7] = buf[10] = buf[19] = ' ';
	buf[13] = buf[16] = ':';
	_two_digits(&buf[8], (int)(tempDays + 1), ' ');
	_two_digits(&buf[11], (int)(tempSeconds / 3600), '0');
	_two_digits(&buf[14], (int)((tempSeconds / 60) % 60), '0');
	_two_digits(&buf[17], (int)(tempSeconds % 60), '0');
	_two_digits(&buf[20], (tempYear / 100), '0');
	_two_digits(&buf[22], (tempYear % 100), '0');
	buf[24] = '\n';
	buf[25] = '\0';
	return buf;
}
