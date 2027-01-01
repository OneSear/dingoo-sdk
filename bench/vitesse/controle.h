/* Ce que partagent les programmes d'essai qui se jugent eux-mêmes (divers.c, endurance.c, frequence.c) : des lignes « ok » et
 * « FAUX » dans le rapport, des nombres au hasard, et les trous du son. */
#include "rapport.h"
#include <dingoo/audio.h>

static int good, bad;
static bool check(bool right, const char* format, ...) {
	char s[160];
	va_list list;
	va_start(list, format);
	vsnprintf(s, sizeof s, format, list);
	va_end(list);
	if(right)
		good++;
	else
		bad++;
	say("%s %s", right ? "ok  " : "FAUX", s);
	return right;
}
/* x divisé par y, en centièmes, pour écrire « %u,%02u » */
#define HUNDREDTHS(x, y) (unsigned)((uint64_t)(x) * 100 / (y) / 100), (unsigned)((uint64_t)(x) * 100 / (y) % 100)

static uint32_t seed = 12345;
static uint32_t rnd(void) {
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

/* ---- Ce que le firmware reçoit comme son : l'éditeur de liens fait passer les appels par ici (--wrap) ---- */
static volatile uint32_t rate, channels, ends, holes, silence, buffers, samples, opened;
/* Remet les comptes à zéro, mais pas le suivi des buffers, qui part de l'ouverture : au milieu d'un son, l'un d'eux attend déjà */
static void listen(void) { holes = silence = samples = opened = 0; }
extern waveout_inst* __real_waveout_open(waveout_args* args);
waveout_inst* __wrap_waveout_open(waveout_args* args) {
	rate = args->sample_rate;
	channels = args->channel;
	buffers = 0;
	opened++;
	return __real_waveout_open(args);
}
extern int __real_waveout_write(waveout_inst* inst, char* buffer, int count);
int __wrap_waveout_write(waveout_inst* inst, char* buffer, int count) {
	int done = __real_waveout_write(inst, buffer, count);
	uint32_t now = GetTickCount(), frames = (uint32_t)count / (2 * channels), length = frames * 40000u / (rate / 25);
	if(buffers++ && (int32_t)(now - ends) > 0) {
		holes++;
		silence += now - ends;
	}
	ends = (buffers > 1 && (int32_t)(ends - now) > 0 ? ends : now) + length;
	if((int32_t)(ends - now - 2 * length) > 0) /* le firmware n'a que deux buffers, et son horloge retarde un peu sur le son */
		ends = now + 2 * length;
	samples += frames;
	return done;
}
