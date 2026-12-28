/* mtaudio_stream_*() comme un émulateur s'en sert, avec les tâches et l'horloge du mini-firmware : images régulières, son sans trou
 * malgré des images trop longues, images laissées de côté quand l'émulateur est en retard (partie 3.21). udelay() tient lieu de
 * calcul. L'éditeur de liens fait passer les appels de waveout_write() par ici, pour noter quand le son commence et finit. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <dingoo/ucos2.h>
#include <dingoo/audio.h>
#include <dingoo/time.h>
#include <sml/mtaudio.h>

static char line[200];
static void check(const char* name, int32_t got, int32_t good) {
	if(got == good)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)good);
	out(2, line);
}
static void between(const char* name, u32 got, u32 least, u32 most) {
	if(got >= least && got <= most)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %u, attendu de %u a %u)\n", name, (unsigned)got, (unsigned)least, (unsigned)most);
	out(2, line);
}
/* Quand les interruptions arrivent n'importe quand (sml_flux_interrompu), l'heure saute : seul le contenu du son est contrôlé */
static bool timed;
static void check_time(const char* name, int32_t got, int32_t good) {
	if(timed)
		check(name, got, good);
}
static void between_time(const char* name, u32 got, u32 least, u32 most) {
	if(timed)
		between(name, got, least, most);
}

/* ---- Ce que le firmware reçoit ---- */
static u32 rate, channels, ends, holes, silence, buffers, samples, breaks;
static bool converted;
static int16_t last;
extern int __real_waveout_write(waveout_inst* inst, char* buffer, int count);
int __wrap_waveout_write(waveout_inst* inst, char* buffer, int count) {
	int done = __real_waveout_write(inst, buffer, count);
	u32 now = GetTickCount(), length = (u32)count / (2 * channels) * 40000u / (rate / 25);
	if(buffers++ && now > ends) {
		holes++;
		silence += now - ends;
	}
	ends = (buffers > 1 && ends > now ? ends : now) + length;
	samples += (u32)count / (2 * channels);
	/* sans conversion, chaque valeur suit la précédente : un bloc perdu, joué deux fois ou écrasé se voit */
	{
		const int16_t* p = (const int16_t*)buffer;
		int i;
		for(i = 0; converted == 0 && i < count / 2; i++) {
			breaks += (uint16_t)(p[i] - last) != 37;
			last = p[i];
		}
	}
	return done;
}

/* ---- L'émulateur ---- */
static int16_t sound[4096];
static u32 phase;
static u32 fill(u32 count) { /* un son qui ne se répète pas : tout bloc perdu ou joué deux fois change le résultat */
	u32 i;
	for(i = 0; i < count * channels; i++)
		sound[i] = (int16_t)(++phase * 37);
	return count;
}
static u32 when[1024], shown, skipped, most_skipped;
/* « images » images de « usual » µs, et de « slow » µs une fois sur « every ». drawing : part de ce temps qui sert au dessin, que
 * l'émulateur laisse de côté quand il est en retard. */
static void play(u32 input, u32 inChannels, u32 ahead, u32 images, u32 usual, u32 slow, u32 every, u32 drawing) {
	u32 i, run = 0, left = 0;
	rate = waveout_nearest_rate(input);
	converted = rate != input;
	last = phase * 37;
	channels = inChannels;
	holes = silence = buffers = samples = shown = skipped = most_skipped = 0;
	mtaudio_stream_init(input, channels, ahead);
	for(i = 0; i < images; i++) {
		u32 cost = i % every == every - 1 ? slow : usual;
		bool draw = !drawing || mtaudio_stream_left() >= 2 || run == 3; /* comme dans mtaudio.h */
		if(draw)
			run = 0, shown++;
		else {
			cost -= drawing;
			skipped++;
			if(++run > most_skipped)
				most_skipped = run;
		}
		udelay(cost);
		left += input;
		mtaudio_stream_write(sound, fill(left / 60));
		left %= 60;
		when[i] = GetTickCount();
	}
	mtaudio_stream_term();
}
/* Images dont l'écart avec la précédente n'est pas de 1/60 s, à 1 ms près */
static u32 uneven(u32 from, u32 to) {
	u32 i, n = 0;
	for(i = from; i < to; i++) {
		u32 d = when[i] - when[i - 1];
		n += d < 15600 || d > 17700;
	}
	return n;
}

int main(void) {
	u32 i, k, wrong;
	GetTickCount(); /* règle l'horloge */
	rate = 32000, channels = 2;
	mtaudio_stream_init(32000, 2, 3);
	i = GetTickCount();
	for(k = 0; k < 200000; k++)
		asm volatile("nop");
	timed = GetTickCount() - i < 2000;
	mtaudio_stream_term();

	play(32000, 2, 3, 300, 9000, 9000, 1000, 0);
	check_time("9 ms par image : trous dans le son", holes, 0);
	check("valeurs qui ne se suivent pas", breaks, 0);
	check_time("images irregulieres", uneven(20, 300), 0);
	between_time("duree de 280 images", (when[299] - when[19]) / 1000, 4665, 4668);
	between("echantillons joues", samples, 300 * 533 - 3 * 540, 300 * 534);

	play(65536, 2, 3, 300, 15000, 45000, 50, 0);
	check_time("65 536 Hz, 15 ms par image, et 45 ms une fois sur 50 : trous", holes, 0);
	between_time("duree de 280 images", (when[299] - when[19]) / 1000, 4660, 4700);
	play(65536, 2, 2, 300, 15000, 65000, 50, 0);
	between_time("65 ms, deux blocs d'avance : trous", holes, 1, 6);
	play(65536, 2, 6, 300, 15000, 65000, 50, 0);
	check_time("65 ms, six blocs d'avance : trous", holes, 0);

	/* l'émulateur ne suit pas : 21 ms par image, dont 12 pour le dessin. Il peut dessiner (16,67 - 9) / 12 des images. */
	play(32768, 2, 4, 600, 21000, 21000, 1000, 0);
	between_time("21 ms par image, toutes dessinees : trous", holes, 50, 600);
	play(32768, 2, 4, 600, 21000, 21000, 1000, 12000);
	check_time("avec des images laissees de cote : trous", holes, 0);
	between_time("duree de 580 images", (when[599] - when[19]) / 1000, 9630, 9730);
	between_time("images dessinees sur 600", shown, 370, 390);
	between_time("images laissees de cote a la suite, au plus", most_skipped, 1, 3);
	/* 14 ms, et 30 ms une fois sur 20 : l'avance suffit, presque tout est dessiné */
	play(32768, 2, 4, 600, 14000, 30000, 20, 8000);
	check_time("14 ms, et 30 ms une fois sur 20 : trous", holes, 0);
	between_time("images dessinees sur 600", shown, 590, 600);

	/* 50 images par seconde en mono, et deux appels par image */
	rate = 22050, channels = 1, holes = buffers = samples = breaks = 0;
	converted = false;
	last = phase * 37;
	mtaudio_stream_init(22050, 1, 3);
	for(i = 0; i < 100; i++) {
		udelay(8000);
		mtaudio_stream_write(sound, fill(220));
		mtaudio_stream_write(sound, fill(221));
	}
	check_time("22 050 Hz, mono, deux appels par image : trous", holes, 0);
	between("blocs", buffers, 90, 200);
	check("valeurs qui ne se suivent pas", breaks, 0);
	mtaudio_stream_term();

	/* pause, puis reprise */
	rate = 32000, channels = 2, buffers = breaks = 0;
	last = phase * 37;
	mtaudio_stream_init(32000, 2, 4);
	for(i = 0; i < 30; i++)
		mtaudio_stream_write(sound, fill(533));
	mtaudio_pause(true);
	OSTimeDly(20);
	k = buffers;
	for(i = 0; i < 100; i++) /* aucune attente */
		mtaudio_stream_write(sound, fill(533));
	OSTimeDly(20);
	check("pause : blocs joues", buffers - k, 0);
	mtaudio_pause(false);
	for(i = 0; i < 30; i++)
		mtaudio_stream_write(sound, fill(533));
	between("reprise : blocs joues", buffers - k, 26, 34);
	check("valeurs qui ne se suivent pas : rupture a la pause seulement", breaks, 1);
	converted = true;

	/* fermé et rouvert sans cesse : ni mémoire, ni sémaphore, ni tâche perdus (voir la fin) */
	for(i = wrong = 0; i < 40; i++) {
		wrong += !mtaudio_stream_init(i & 1 ? 44100 : 65536, 1 + (i >> 1 & 1), 2 + i % 15);
		channels = 1 + (i >> 1 & 1);
		rate = i & 1 ? 44100 : 48000;
		for(k = 0; k < i % 5; k++)
			mtaudio_stream_write(sound, fill(700));
	}
	check("ouvert 40 fois : echecs", wrong, 0);
	/* le programme se termine sans mtaudio_stream_term() */
	return 0;
}
