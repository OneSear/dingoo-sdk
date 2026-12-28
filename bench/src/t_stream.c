/* mtaudio_stream.c : ce que le firmware reçoit doit être la conversion de tout ce que l'application a donné, quels que soient les
 * fréquences, la taille des morceaux et le moment où la tâche du son passe (partie 3.21). La tâche du son est imitée ici : step()
 * fait ce que fait un tour de sa boucle. */
#include "bench.h"
#include <sml/mtaudio.h>
#include <dingoo/ucos2.h>
#include <dingoo/audio.h>
#include <string.h>

/* ---- mtaudio.c et le firmware ---- */
volatile bool _audio_pause;
bool _audio_short;
static void (*callback)(void);
static const int16_t* given;
static u32 given_bytes, given_rate, given_channels, given_volume, wrong_given;
static bool stopped; /* la tâche du son ne tourne plus */
static u32 waits, events, closed;
#define MOST 60000
static int16_t heard[MOST * 2], source[MOST * 2], wanted[MOST * 2];
static u32 heard_values, blocks, shortest, longest;

bool mtaudio_init(void* function, uint32_t rate) {
	callback = (void (*)(void))function;
	given_rate = rate;
	given = 0;
	return true;
}
void mtaudio_term(void) {
	callback = 0;
	closed++;
}
void mtaudio_buffer_set(void* buffer, uintptr_t size, uint8_t channels, uint8_t volume, uint32_t rate) {
	wrong_given += callback && rate != given_rate;
	given = buffer;
	given_bytes = size;
	given_channels = channels;
	given_volume = volume;
}
/* waveout_write() copie le bloc au dernier moment : il ne doit pas avoir changé depuis que mtaudio_buffer_set() l'a reçu */
static void step(void) {
	if(!callback || stopped || _audio_pause)
		return;
	if(given) {
		u32 values = given_bytes / 2, count = values / given_channels;
		if(heard_values + values <= MOST * 2)
			memcpy(heard + heard_values, given, given_bytes);
		heard_values += values;
		if(!blocks++ || count < shortest)
			shortest = count;
		if(count > longest)
			longest = count;
	}
	_audio_short = false;
	callback();
	wrong_given += given && !_audio_short;
}
OS_EVENT* OSSemCreate(uint16_t count) {
	(void)count;
	events++;
	return (OS_EVENT*)&events;
}
OS_EVENT* OSSemDel(OS_EVENT* event, uint8_t option, uint8_t* error) {
	(void)event;
	(void)option;
	*error = 0;
	events--;
	return 0;
}
void OSSemPend(OS_EVENT* event, uint16_t timeout, uint8_t* error) {
	(void)event;
	(void)timeout;
	*error = 0;
	waits++;
	step();
}
uint8_t OSSemPost(OS_EVENT* event) {
	(void)event;
	return 0;
}
int atexit(void (*function)(void)) {
	(void)function;
	return 0;
}
static u32 blocks_out;
static u8 heap[80000] __attribute__((aligned(32)));
void* _malloc(size_t n) {
	u32 i;
	blocks_out++;
	for(i = 0; i < sizeof heap; i++)
		heap[i] = 0xA5;
	return n + 64 <= sizeof heap ? heap + 32 : 0;
}
void _free(void* p) { blocks_out -= p != 0; }

static void say(const char* what, u32 good) {
	out(1, what);
	out(1, good ? " : ok\n" : " : FAUX\n");
}
static void line(const char* what, u32 n) {
	out(1, what);
	outu(1, n, 0);
	out(1, "\n");
}

/* Le modèle : positions sur 64 bits, à partir du tout premier échantillon. Rend le nombre d'échantillons. */
static u32 model(u32 count, u32 channels, u32 rate, u32 output) {
	u32 step_ = (u32)((((unsigned long long)rate << 16) + output / 2) / output), n = 0, c;
	unsigned long long at = 0;
	if(step_ == 65536) {
		memcpy(wanted, source, count * channels * 2);
		return count;
	}
	for(; at < (unsigned long long)(count - 1) << 16 && n < MOST; at += step_, n++)
		for(c = 0; c < channels; c++) {
			const int16_t* a = source + (u32)(at >> 16) * channels + c;
			int part = (u32)at % 65536 / 2;
			long long d = (long long)(a[channels] - a[0]) * part;
			wanted[n * channels + c] = a[0] + (int)(d >> 15);
		}
	return n;
}

static void make(u32 kind, u32 values) {
	u32 i;
	for(i = 0; i < values; i++)
		source[i] = kind == 0 ? (int)rnd() >> 16 : kind == 1 ? (rnd() & 1 ? 32767 : -32768) : (int)(i * 64 % 65536) - 32768;
}

/* Une émission complète, morceaux et passages de la tâche au hasard. Rend le nombre de valeurs fausses. */
static u32 once(u32 rate, u32 channels, u32 ahead, u32 most, u32 output) {
	u32 count = (12000 + rnd() % 8000) / (rate < 4000 ? 4 : 1), done = 0, n, i, wrong = 0, late = 0;
	make(rnd() % 3, count * channels);
	heard_values = blocks = longest = 0;
	if(!mtaudio_stream_init(rate, channels, ahead) || given_rate != output || given_channels != channels)
		return 1000000;
	while(done < count) {
		n = 1 + rnd() % most;
		if(n > count - done)
			n = count - done;
		mtaudio_stream_write(source + done * channels, n);
		late += mtaudio_stream_left() >= ahead;
		done += n;
		for(i = rnd() % 4; i; i--)
			step();
	}
	for(i = 0; i < 64; i++)
		step();
	n = model(count, channels, rate, output);
	/* ce qui reste dans un bloc de moins de 10 ms attend la suite */
	wrong += heard_values > n * channels || heard_values + output / 100 * channels < n * channels;
	for(i = 0; i < heard_values && i < n * channels; i++)
		wrong += heard[i] != wanted[i];
	wrong += longest > output / 45 || shortest < output / 100 || late;
	for(i = 0; i < 32; i++)
		wrong += heap[i] != 0xA5 || heap[32 + ahead * (output / 45) * channels * 2 + i] != 0xA5;
	mtaudio_stream_term();
	return wrong;
}

int main(void) {
	static const struct {
		u16 out_;
		u32 in;
	} rates[] = {{32000, 32000}, {44100, 44100}, {48000, 48000}, {48000, 65536}, {32000, 31602}, {32000, 32768}, {48000, 55555},
	             {48000, 53267}, {8000, 1000}, {48000, 200000}, {22050, 22255}, {44100, 44099}, {11025, 11025}, {48000, 131072}};
	u32 i, k, c, wrong, total = 0;
	for(i = 0; i < sizeof rates / sizeof *rates; i++) {
		wrong = 0;
		for(k = 0; k < 6; k++)
			for(c = 1; c <= 2; c++)
				wrong += once(rates[i].in, c, 2 + rnd() % 5, k < 2 ? 40 : k < 4 ? 900 : 5000, rates[i].out_);
		outu(1, rates[i].in, 6);
		out(1, " Hz joues a ");
		outu(1, rates[i].out_, 5);
		line(" Hz, valeurs fausses : ", wrong);
		total += wrong;
	}
	line("appels de mtaudio_buffer_set() faux : ", wrong_given);
	say("tampons et semaphore rendus", !blocks_out && !events);
	say("la file d'attente a servi", waits > 100);

	say("parametres refuses", !mtaudio_stream_init(999, 2, 3) && !mtaudio_stream_init(200001, 2, 3) && !mtaudio_stream_init(32000, 0, 3) &&
		!mtaudio_stream_init(32000, 3, 3) && !mtaudio_stream_init(32000, 2, 1) && !mtaudio_stream_init(32000, 2, 17) && !blocks_out && !events);
	heard_values = 0;
	mtaudio_stream_write(source, 1000);
	say("ferme : sans effet", !heard_values && !mtaudio_stream_left());

	/* le son ne passe plus : une attente de 1 s au plus, puis plus aucune */
	mtaudio_stream_init(32000, 2, 3);
	stopped = true;
	waits = 0;
	for(i = 0; i < 20; i++)
		mtaudio_stream_write(source, 533);
	say("tache du son arretee : 10 attentes, puis aucune", waits == 10 && mtaudio_stream_left() == 3);
	stopped = false;
	for(i = 0; i < 10; i++)
		step();
	mtaudio_stream_write(source, 533);
	say("elle repart : le son aussi", mtaudio_stream_left() == 1);
	_audio_pause = true;
	waits = 0;
	for(i = 0; i < 20; i++)
		mtaudio_stream_write(source, 533);
	say("pause : aucune attente, rien n'est garde", !waits && mtaudio_stream_left() == 1);
	_audio_pause = false;

	/* Reprise après un silence : deux blocs, ou un seul au bout de 50 ms */
	for(i = 0; i < 20; i++)
		step();
	given = 0;
	mtaudio_stream_write(source, 533);
	for(i = 0; i < 8 && !given; i++)
		step();
	say("un bloc seul est joue au sixieme tour", i == 6);
	for(i = 0; i < 20; i++)
		step();
	mtaudio_stream_write(source, 533);
	step();
	step();
	c = given != 0;
	mtaudio_stream_write(source, 533);
	step();
	say("deux blocs : au tour suivant", !c && given);
	/* il en reste au firmware : un seul bloc suffit */
	step();
	step();
	c = given != 0;
	mtaudio_stream_write(source, 533);
	step();
	say("le firmware joue encore : un seul bloc suffit", !c && given);

	mtaudio_stream_volume(12);
	mtaudio_stream_write(source, 533);
	for(i = 0; i < 4; i++) {
		step();
		c = given ? given_volume : c;
	}
	say("volume", c == 12);
	mtaudio_stream_volume(99);
	mtaudio_stream_write(source, 533);
	for(i = 0; i < 4; i++) {
		step();
		c = given ? given_volume : c;
	}
	say("volume trop fort : 30", c == 30);
	mtaudio_stream_init(32000, 1, 16);
	mtaudio_stream_term();
	mtaudio_stream_term();
	say("ouvert deux fois, ferme deux fois", !blocks_out && !events);

	/* changement de fréquence en route : une rampe reste une rampe */
	mtaudio_stream_init(32000, 1, 4);
	make(2, 40000);
	for(i = 0; i < 40000; i++)
		source[i] = (int)(i * 3 / 4) - 15000;
	heard_values = 0;
	for(i = 0; i < 40; i++) {
		static const u32 change[4] = {32000, 31500, 32768, 48000};
		if(i % 5 == 0)
			mtaudio_stream_rate(change[i / 5 % 4]);
		mtaudio_stream_write(source + i * 600, 600);
		step();
	}
	for(i = 0; i < 20; i++)
		step();
	for(i = 1, wrong = 0; i < heard_values; i++)
		wrong += heard[i] - heard[i - 1] < 0 || heard[i] - heard[i - 1] > 2;
	line("frequence changee en route, ruptures : ", wrong);
	line("total des valeurs fausses : ", total);

	/* durées */
	for(c = 1; c <= 2; c++) {
		static const u32 in[3] = {32000, 32768, 65536};
		for(k = 0; k < 3; k++) {
			u32 n = in[k] * 100 / 5992, took;
			mtaudio_stream_init(in[k], c, 3);
			for(i = 0; i < 3; i++) {
				mtaudio_stream_write(source, n);
				step();
				step();
			}
			took = CYC();
			mtaudio_stream_write(source, n);
			took = CYC() - took;
			mtaudio_stream_term();
			out(2, "ROW|");
			outu(2, in[k], 0);
			out(2, c == 1 ? " Hz, mono, une image|" : " Hz, stereo, une image|");
			outu(2, took, 0);
			out(2, "\n");
		}
	}
	return total != 0;
}
