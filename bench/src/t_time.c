/* Heure et date : clock(), gettimeofday(), time() avec une horloge simulée, puis chaque jour de 1902 à 2037
 * (partie 6). */
#include "bench.h"
#include "time.c" /* pour remettre son horloge à zéro */
#include <sys/time.h>
#define CLKGR (*(volatile u32*)0xB0000020) /* bit 1 : horloge des compteurs du JZ4740 arrêtée */
extern u32 ticks;
void delay_ms(u32 ms) {}
/* L'horloge du SDK ne revient jamais en arrière : pour changer d'heure, elle doit repartir de son état initial */
static void set(u32 t) {
#ifndef ORIGINAL
	volatile u8* p = (volatile u8*)&_timer; /* sans memset(), que ce test n'a pas */
	u32 i;
	for(i = 0; i < sizeof _timer; i++)
		p[i] = 0;
#endif
	ticks = t;
}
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
#ifdef ORIGINAL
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
#else
	/* Sans le compteur fin (voir t_clock.c), l'heure vient des pas du système : 328 périodes de 32 768 Hz chacun, soit
	 * 1 025 / 1 024 centièmes de seconde. Les heures croissent : l'horloge ne revient jamais en arrière. */
	CLKGR = 2;
	for(i = 0, ticks = 0; i < 1000; i++) {
		struct timeval tv;
		unsigned long long us;
		u32 before;
		ticks += rnd() >> (i % 13 + 9);
		us = (unsigned long long)ticks * 10250000 / 1024;
		before = clock();
		gettimeofday(&tv, 0);
		/* à 6 microsecondes près : l'heure est comptée par quarts de pas du compteur fin */
		bad += tv.tv_sec != (u32)(us / 1000000) || us % 1000000 - tv.tv_usec > 6;
		ticks += 1024;
		bad_mk += clock() - before != 1025 * (CLOCKS_PER_SEC / 100);
		bad_mk += time(0) != (time_t)((us + 10250000) / 1000000);
	}
#endif
	line("gettimeofday()        : ", bad, 1000);
	line("clock() et time(), 1 024 pas du systeme plus tard : ", bad_mk, 2000);
	for(set(429496); ticks < 429498; ticks++) {
		out(1, "clock() au tick ");
		outu(1, ticks, 0);
		out(1, " : ");
		outu(1, clock(), 0);
		out(1, "\n");
	}
	for(set(1), i = clock(); clock() >= i; ticks += 360000)
		i = clock();
	out(1, "clock() ne repart pas de 0 pendant ");
	outu(1, ticks / 360000 - 1, 0);
	out(1, " h\n");
	/* La console n'a pas de calendrier : time() compte les secondes depuis l'allumage */
	set(360000);
	day = time(0);
	out(1, "time() une heure apres l'allumage (360 000 pas de 10,01 ms) : ");
	outu(1, (u32)day, 0);
	out(1, time(&day) == 3603 && day == 3603 ? ", pareil par son argument\n" : ", different par son argument\n");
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
