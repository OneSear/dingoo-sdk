/* Du son joué par sound_play() à la sortie audio, avec les deux tâches de la SML (parties 4 et 6).
 * Un petit ordonnanceur remplace µC/OS-II : chaque tâche a sa pile, et ne rend la main que dans OSTimeDly(). */
#include "bench.h"
#include <string.h>
#include <sml/mtaudio.h>
#include <sml/sound.h>
#include "adpcm.h"
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)

/* ---- Ordonnanceur ---- */
#define LIMIT 3000 /* 30 secondes simulées */
static struct {
	u32* sp;
	void (*run)(void*);
	u32 wake;
	u8 prio;
	bool used;
} task[4] = {{0, 0, 0, 60, true}}; /* la première est le programme de test */
static u32 now, current;
extern void switch_to(u32** save, u32* sp);
asm(".text\n.set noreorder\n.globl switch_to\n.ent switch_to\nswitch_to:\n"
    "addiu $29,$29,-40\n sw $16,0($29)\n sw $17,4($29)\n sw $18,8($29)\n sw $19,12($29)\n sw $20,16($29)\n"
    "sw $21,20($29)\n sw $22,24($29)\n sw $23,28($29)\n sw $30,32($29)\n sw $31,36($29)\n sw $29,0($4)\n"
    "move $29,$5\n lw $16,0($29)\n lw $17,4($29)\n lw $18,8($29)\n lw $19,12($29)\n lw $20,16($29)\n"
    "lw $21,20($29)\n lw $22,24($29)\n lw $23,28($29)\n lw $30,32($29)\n lw $31,36($29)\n"
    "jr $31\n addiu $29,$29,40\n.end switch_to\n.set reorder\n");
/* Passe à la tâche prête de plus haute priorité. S'il n'y en a pas, le temps avance. */
static void schedule(void) {
	u32 i, best = 4, old = current;
	for(; best == 4; now += best == 4)
		for(i = 0; i < 4; i++)
			if(task[i].used && task[i].wake <= now && (best == 4 || task[i].prio < task[best].prio))
				best = i;
	if(now > LIMIT) {
		P("BLOQUE\n");
		sc(4001, 0, 0, 0);
	}
	current = best;
	if(best != old)
		switch_to(&task[old].sp, task[best].sp);
}
static void start_task(void) { task[current].run(0); }
void OSTimeDly(u16 ticks) {
	task[current].wake = now + ticks;
	schedule();
}
u8 OSTaskCreate(void (*run)(void*), void* data, u32* stack, u8 prio) {
	u32 i, k = 4;
	(void)data;
	for(i = 0; i < 4; i++)
		if(!task[i].used)
			k = i;
		else if(task[i].prio == prio)
			return 40; /* OS_PRIO_EXIST */
	task[k].sp = (u32*)((u32)(stack - 32) & ~7);
	task[k].sp[9] = (u32)start_task;
	task[k].run = run;
	task[k].wake = now;
	task[k].prio = prio;
	task[k].used = true;
	return 0;
}
u8 OSTaskDel(u8 prio) {
	u32 i;
	for(i = 0; i < 4; i++)
		if(task[i].prio == prio)
			task[i].used = false;
	schedule();
	return 0;
}
static u32 sem;
void* OSSemCreate(u16 count) {
	sem = count;
	return &sem;
}
void OSSemPend(void* event, u16 timeout, u8* error) {
	(void)event;
	(void)timeout;
	while(!sem)
		OSTimeDly(1);
	sem--;
	*error = 0;
}
u8 OSSemPost(void* event) {
	(void)event;
	sem++;
	return 0;
}
void* OSSemDel(void* event, u8 option, u8* error) {
	(void)event;
	(void)option;
	if(error)
		*error = 0;
	return 0;
}

/* ---- Sortie audio : garde ce qui est joué ---- */
#define PLAYED 48000 /* paires gauche-droite */
static int16_t played[PLAYED][2];
static u32 n_played, volume;
void* waveout_open(u8* args) {
	volume = args[7];
	return &volume;
}
int waveout_close(void* inst) { return inst == 0; }
int waveout_can_write(void) { return 1; }
int waveout_set_volume(u32 v) {
	volume = v;
	return 0;
}
int waveout_write(void* inst, const void* data, int bytes) {
	u32 n = bytes / 4;
	(void)inst;
	if(n > PLAYED - n_played)
		n = PLAYED - n_played;
	memcpy(played[n_played], data, n * 4);
	n_played += n;
	OSTimeDly(bytes / 4 / 480); /* un tick = 480 paires à 48 kHz */
	return bytes;
}
int atexit(void* f) { return f == 0; }

/* ---- Essais ---- */
static u8 data[60000];
static int16_t plain[30000]; /* data[] lu comme de l'ADPCM */
static int value(int bits, u32 i) { return bits == 4 ? plain[i] : bits == 8 ? (data[i] - 128) * 256 : ((int16_t*)data)[i]; }
/* Joue un son, puis compare la sortie avec le résultat attendu : interpolation linéaire, à 1 près */
static void play(const char* name, u32 rate, int bits, int channels, u32 frames, bool loop) {
	sound_t s = {(int16_t*)data, frames, rate, bits, channels};
	u32 step = (rate * 512 + 187) / 375, pos = 0, fract = 0, i, k, wrong = 0, wanted, id;
	n_played = 0;
	memset(played, 0, sizeof played);
#ifndef ORIGINAL
	if(bits == 4) {
		s.block_size = channels * 36 + 8;
		ima_blocks(plain, data, 12000, s.block_size, channels);
	}
#endif
	id = sound_play(s, loop);
	P(name);
	if(!id) {
		P("refuse\n");
		return;
	}
	wanted = loop ? 20000 : (frames * 480 + rate / 100 - 1) / (rate / 100);
	OSTimeDly(wanted / 480 + 20);
	sound_stop(id);
	for(i = 0; i < wanted && pos < frames; i++) {
		for(k = 0; k < 2; k++) {
			u32 c = channels == 2 ? k : 0, next = pos + 1 < frames ? pos + 1 : loop ? 0 : pos;
			int a = value(bits, pos * channels + c), b = value(bits, next * channels + c);
			int d = played[i][k] - (a + ((b - a) * (int)(fract >> 1) >> 15));
			wrong += d < -1 || d > 1;
		}
		fract += step;
		pos += fract >> 16;
		fract &= 0xFFFF;
		if(loop)
			pos %= frames;
	}
	N(wrong);
	P(" valeurs fausses sur ");
	N(i * 2);
	P("\n");
	OSTimeDly(20);
}
static void show_volume(const char* name) {
	OSTimeDly(20);
	P(name);
	N(volume);
	P(" sur 30\n");
}
int main(void) {
	u32 i, start;
	sound_t noise = {(int16_t*)data, 15000, 48000, 16, 2};
	for(i = 0; i < sizeof data; i++)
		data[i] = rnd() >> 8;
	P(sound_init() ? "" : "sound_init a echoue\n");
	play("16 bits, 48 000 Hz, stereo      : ", 48000, 16, 2, 5001, false);
	play("16 bits, 48 000 Hz, mono, boucle: ", 48000, 16, 1, 777, true);
	play("16 bits, 44 100 Hz, stereo      : ", 44100, 16, 2, 5000, false);
	play("16 bits, 22 050 Hz, mono, boucle: ", 22050, 16, 1, 1234, true);
	play("16 bits, 96 000 Hz, stereo      : ", 96000, 16, 2, 9000, false);
	play(" 8 bits, 48 000 Hz, mono        : ", 48000, 8, 1, 5000, false);
	play(" 8 bits, 11 025 Hz, stereo      : ", 11025, 8, 2, 3000, false);
	play(" 8 bits,  8 000 Hz, mono, boucle: ", 8000, 8, 1, 3, true);
#ifndef ORIGINAL
	play("ADPCM,   48 000 Hz, stereo      : ", 48000, 4, 2, 5001, false);
	play("ADPCM,   22 050 Hz, mono        : ", 22050, 4, 1, 5001, false);
	play("ADPCM,   44 100 Hz, stereo, boucle: ", 44100, 4, 2, 777, true);
	play("ADPCM,    8 000 Hz, mono, boucle: ", 8000, 4, 1, 3, true);
	{ /* blocs impossibles */
		static const u16 size[] = {0, 3, 4, 7, 12, 20};
		u32 played = 0;
		for(i = 0; i < 12; i++) {
			sound_t s = {(int16_t*)data, 100, 22050, 4, 1 + i / 6, size[i % 6]};
			u32 id = sound_play(s, false);
			played += (id != 0) << i;
			sound_stop(id);
		}
		P("ADPCM, blocs de 0, 3, 4, 7, 12 et 20 octets, mono puis stereo : ");
		for(i = 0; i < 12; i++)
			P(played >> i & 1 ? "joue " : "refuse ");
		P("\n");
	}
#endif
	sound_volume_set(50);
	sound_play(noise, false);
	show_volume("volume 50 % pendant un son  : ");
	OSTimeDly(40);
	show_volume("volume 50 % pendant le silence : ");
	sound_volume_set(20);
	sound_play(noise, false);
	show_volume("volume 20 % pendant un son  : ");
	start = now;
	sound_term();
	P(now - start < 20 ? "sound_term pendant un son : rapide\n" : "sound_term pendant un son : lent\n");
	P(sound_init() ? "" : "sound_init a echoue\n");
	play("apres une nouvelle ouverture    : ", 48000, 16, 2, 5001, false);
#ifndef ORIGINAL
	N(sound_buffer_size_set(1));
	play(" paires par buffer               : ", 48000, 16, 2, 5001, false);
#endif
	sound_play(noise, true);
	OSTimeDly(20);
	mtaudio_pause(true);
	OSTimeDly(20);
	P("sound_term pendant une pause    : ");
	sound_term();
	P("termine\n");
	return 0;
}
