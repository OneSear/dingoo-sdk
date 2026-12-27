/* Heure et date : clock(), gettimeofday(), time() avec une horloge simulée, puis chaque jour de 1902 à 2037
 * (partie 6). */
#include "bench.h"
#include <sys/time.h>
#include <time.h>
#define RTC (*(volatile u32*)0xB0003004) /* secondes comptées par l'horloge du JZ4740 */
extern u32 ticks;
#ifdef ORIGINAL
#define gmtime localtime /* absente de l'ancien SDK */
#endif
static void line(const char* s, u32 bad, u32 n) {
	out(1, s);
	outu(1, bad, 0);
	out(1, " erreurs sur ");
	outu(1, n, 0);
	out(1, "\n");
}
static bool is(const struct tm* t, int y, int m, int d, int s, int wday, int yday) {
	return t->tm_year == y - 1900 && t->tm_mon == m && t->tm_mday == d && t->tm_wday == wday && t->tm_yday == yday &&
	       t->tm_hour == s / 3600 && t->tm_min == s / 60 % 60 && t->tm_sec == s % 60;
}
int main(void) {
	static const int length[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	u32 i, bad = 0, bad_mk = 0, days = 0;
	int y, m, d, wday = 3, yday; /* le 1er janvier 1902 était un mercredi */
	time_t day = -24837 * 86400;
	/* le compteur du système avance 100 fois par seconde */
	for(i = 0; i < 1000; i++) {
		struct timeval tv;
		u32 before;
		ticks = rnd() >> (i % 20 + 1);
		before = clock();
		gettimeofday(&tv, 0);
		bad += tv.tv_sec != ticks / 100 || tv.tv_usec != ticks % 100 * 10000;
		ticks += 100;
		bad_mk += clock() - before != CLOCKS_PER_SEC;
	}
	line("gettimeofday()        : ", bad, 1000);
	line("clock(), une seconde  : ", bad_mk, 1000);
	for(ticks = 429496; ticks < 429498; ticks++) {
		out(1, "clock() au tick ");
		outu(1, ticks, 0);
		out(1, " : ");
		outu(1, clock(), 0);
		out(1, "\n");
	}
	for(ticks = 1, i = clock(); clock() >= i; ticks += 360000)
		i = clock();
	out(1, "clock() ne repart pas de 0 pendant ");
	outu(1, ticks / 360000 - 1, 0);
	out(1, " h\n");
	RTC = 1234567890;
	day = time(0);
	out(1, day == 1234567890 && time(&day) == 1234567890 && day == 1234567890 ? "time() : juste\n" : "time() : faux\n");
	bad = bad_mk = 0;
	day = -24837 * 86400;
	for(y = 1902; y < 2038; y++)
		for(m = yday = 0; m < 12; m++)
			for(d = 1; d <= length[m] + (m == 1 && y % 4 == 0 && y != 1900); d++, yday++, days++, day += 86400) {
				int s = rnd() % 86400, k = rnd() % 5 - 2;
				time_t t = day + s;
				struct tm in = {0}, *got = localtime(&t);
				bad += !got || !is(got, y, m, d, s, wday, yday);
				got = gmtime(&t);
				bad += !got || !is(got, y, m, d, s, wday, yday);
				/* mktime() doit accepter des valeurs hors limites, et les corriger */
				in.tm_year = y - 1900 - k;
				in.tm_mon = m + 12 * k;
				in.tm_mday = d - k;
				in.tm_hour = s / 3600 + 24 * k;
				in.tm_min = s / 60 % 60 - 60 * k;
				in.tm_sec = s % 60 + 3600 * k;
				if(k && m == 1 && d == 29) /* le 29 février n'existe pas toutes les années */
					in.tm_year = y - 1900, in.tm_mon = m;
				bad_mk += mktime(&in) != t || !is(&in, y, m, d, s, wday, yday);
				wday = (wday + 1) % 7;
			}
	line("localtime() et gmtime() : ", bad, 2 * days);
	line("mktime()                : ", bad_mk, days);
	return 0;
}
