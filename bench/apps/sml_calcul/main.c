/* Calculs en virgule fixe : fix16_div() et fix16_sdiv() arrondis au plus proche quels que soient les signes, somme bornée de deux
 * nombres très négatifs, fract32_create(n, d) égal à n / d. Durée des divisions et des fonctions qui s'en servent. */
#include "bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sml/fixmath.h>
#include <sml/graphics.h>
#include <sml/sound.h>
#include <sml/sprite.h>
#include <sml/timer.h>
typedef unsigned long long u64;
#define N 1024
static char line[160];
static fix16_t a[N], b[N];
static volatile int32_t sink;

static void check(const char* name, int32_t got, int32_t want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)want);
	out(2, line);
}

/* n / d, arrondi au plus proche */
static int64_t nearest(int64_t n, int64_t d) {
	if(d < 0) {
		n = -n;
		d = -d;
	}
	return n < 0 ? -((d / 2 - n) / d) : (n + d / 2) / d;
}
static int32_t bounded(int64_t v) { return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : v; }

/* Tirages de toutes les tailles. signs : 0 = deux nombres du même signe, 1 = de signes opposés */
static void draw(int signs) {
	int i;
	for(i = 0; i < N; i++) {
		a[i] = (rnd() >> 1) >> (rnd() & 15);
		b[i] = ((rnd() >> 1) >> (rnd() & 15)) | 1;
		if(rnd() & 1) {
			a[i] = -a[i];
			b[i] = -b[i];
		}
		if(signs)
			a[i] = -a[i];
	}
}

static void divisions(void) {
	static const char* const names[2][2] = {{"fix16_div(), 4096 tirages de meme signe, nombre de faux",
	                                         "fix16_sdiv(), 4096 tirages de meme signe, nombre de faux"},
	                                        {"fix16_div(), 4096 tirages de signes opposes, nombre de faux",
	                                         "fix16_sdiv(), 4096 tirages de signes opposes, nombre de faux"}};
	int signs, i, k;
	for(signs = 0; signs < 2; signs++) {
		u32 bad = 0, bads = 0;
		for(k = 0; k < 4; k++) {
			draw(signs);
			for(i = 0; i < N; i++) {
				int64_t q = nearest((int64_t)a[i] * 65536, b[i]);
				bad += fix16_div(a[i], b[i]) != (int32_t)q;
				bads += fix16_sdiv(a[i], b[i]) != bounded(q);
			}
		}
		check(names[signs][0], bad, 0);
		check(names[signs][1], bads, 0);
	}
}

static void saturation(void) {
	u32 bad = 0;
	int i;
	check("fix16_sadd(fix16_MIN, fix16_MIN)", fix16_sadd(fix16_MIN, fix16_MIN), fix16_MIN);
	check("fix16_sadd(fix16_MAX, fix16_MAX)", fix16_sadd(fix16_MAX, fix16_MAX), fix16_MAX);
	for(i = 0; i < 4096; i++) {
		fix16_t x = rnd(), y = rnd();
		bad += fix16_sadd(x, y) != bounded((int64_t)x + y);
	}
	check("fix16_sadd(), 4096 tirages, nombre de faux", bad, 0);
}

static void fractions(void) {
	static const u32 t[][2] = {{1, 2}, {1, 4}, {1, 3}, {127, 128}, {50, 100}, {999999, 1000000}, {1, 0xFFFFFFFF}};
	u32 bad = 0;
	int i;
	for(i = 0; i < (int)(sizeof t / sizeof *t); i++) {
		char name[40];
		sprintf(name, "fract32_create(%u, %u)", (unsigned)t[i][0], (unsigned)t[i][1]);
		check(name, fract32_create(t[i][0], t[i][1]), nearest((int64_t)t[i][0] << 32, t[i][1]));
	}
	check("fract32_create(3, 3), le plus grand nombre possible", fract32_create(3, 3), 0xFFFFFFFF);
	for(i = 0; i < 4096; i++) {
		u32 d = (rnd() >> 1 >> (rnd() & 15)) + 2, n = rnd() % d;
		bad += fract32_create(n, d) != (u32)nearest((int64_t)n << 32, d);
	}
	check("fract32_create(), 4096 tirages, nombre de faux", bad, 0);
	check("fract32_usmul(1000, fract32_create(3, 4))", fract32_usmul(1000, fract32_create(3, 4)), 750);
}

/* Les autres fonctions, comparées au même calcul fait en 64 bits ou en double précision */
static void others(void) {
	static const double reals[] = {0, 1, -1, 0.5, -0.5, 1234.5678, -1234.5678, 32767.99, -32768, 1.0 / 65536, -1.0 / 65536, 0.1};
	u32 mul = 0, smul = 0, lerp = 0, usmul = 0, signedmul = 0, invert = 0, real = 0, integer = 0, logs = 0;
	int i, k, worst = 0;
	for(i = 0; i < 4096; i++) {
		fix16_t x = (int32_t)rnd() >> (rnd() & 15), y = (int32_t)rnd() >> (rnd() & 15);
		u32 u = rnd() >> (rnd() & 15), f = rnd();
		int64_t p = ((int64_t)x * y + 0x8000) >> 16;
		mul += fix16_mul(x, y) != (int32_t)p;
		smul += fix16_smul(x, y) != bounded(p);
		lerp += fix16_lerp16(x, y, f) != (int32_t)(((int64_t)x * (65536 - (f & 0xFFFF)) + (int64_t)y * (f & 0xFFFF)) >> 16);
		usmul += fract32_usmul(u, f) != (u32)(((u64)u * f) >> 32);
		signedmul += fract32_smul(x, f) != (x < 0 ? -(int32_t)(((u64) - (int64_t)x * f) >> 32) : (int32_t)(((u64)x * f) >> 32));
		invert += fract32_invert(f) != ~f;
		integer += fix16_to_int(x) != (int32_t)(((int64_t)x + 0x8000) >> 16) && x < 0x7FFF8000;
		integer += fix16_from_int((int16_t)f) != (int16_t)f * 65536;
	}
	check("fix16_mul(), 4096 tirages, nombre de faux", mul, 0);
	check("fix16_smul(), 4096 tirages, nombre de faux", smul, 0);
	check("fix16_smul(200, -200)", fix16_smul(200 * 65536, -200 * 65536), fix16_MIN);
	check("fix16_lerp16(), 4096 tirages, nombre de faux", lerp, 0);
	check("fract32_usmul(), 4096 tirages, nombre de faux", usmul, 0);
	check("fract32_smul(), 4096 tirages, nombre de faux", signedmul, 0);
	check("fract32_invert(), 4096 tirages, nombre de faux", invert, 0);
	check("fix16_from_int(), fix16_to_int(), nombre de faux", integer, 0);
	for(i = 0; i < (int)(sizeof reals / sizeof *reals); i++) {
		fix16_t x = fix16_from_dbl(reals[i]);
		real += x != (int32_t)(reals[i] * 65536) || fix16_from_float((float)reals[i]) != (int32_t)((float)reals[i] * 65536);
		real += fix16_to_dbl(x) * 65536 != x || fix16_to_float(x >> 8) * 65536 != x >> 8;
	}
	check("fix16_from_dbl(), fix16_to_dbl(), float, nombre de faux", real, 0);
	for(i = 0; i < 32; i++)
		logs += uint32_log2(1u << i) != (u32)i || uint32_log2((2u << i) - 1) != (u32)i;
	check("uint32_log2(), nombre de faux", logs + uint32_log2(0), 0);
	for(i = -300; i <= 300; i++) { /* jusqu'à 1,5 radian */
		k = fix16_tan(i * 328) - (int)(tan(i * 328 / 65536.0) * 65536);
		k = (k < 0 ? -k : k) / (1 + abs((int)(tan(i * 328 / 65536.0) * tan(i * 328 / 65536.0))));
		worst = k > worst ? k : worst;
	}
	check("fix16_tan(), ecart d'au plus 4/65536 fois 1 + tan2", worst <= 4, 1);
	check("fix16_tan(pi / 2), borne", fix16_tan(102944) == fix16_MAX || fix16_tan(102944) > 1000 * 65536, 1);
}

static void divers(void) {
	static u8 tga[18 + 2 * 3 * 2] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 3, 0, 16, 32};
	timer* t = timer_create();
	sprite* s;
	int i, bad = 0;
	u32 total, delta;
	for(i = 0; i < 1000; i++) {
		gfx_color c = gfx_color_rand(200, 0, 255);
		bad += c >> 11 < 200 >> 3 || (c & 31) != 31;
	}
	check("gfx_color_rand(), nombre de faux", bad, 0);
	usleep(30000);
	delta = timer_delta(t);
	usleep(20000);
	total = timer_total(t);
	check("timer_total()", delta >= 30 * (CLOCKS_PER_SEC / 1000) && total >= 50 * (CLOCKS_PER_SEC / 1000) && total < 90 * (CLOCKS_PER_SEC / 1000), 1);
	timer_delete(t);
	check("sound_buffer_size_set(), bornes", sound_buffer_size_set(1) == 1024 && sound_buffer_size_set(1500) == 1496 && sound_buffer_size_set(9999) == 2048, 1);
	for(i = 18; i < (int)sizeof tga; i++)
		tga[i] = i < 22 ? 0x55 : i;
	s = sprite_load_from_tga_buffer(tga, sizeof tga, 0x5555);
	check("sprite_load_from_tga_buffer()", s != NULL && s->width == 2 && s->height == 3 && s->frame_count == 1, 1);
	if(s)
		sprite_delete(s);
	check("sprite_load_from_tga_buffer(), fichier coupe", sprite_load_from_tga_buffer(tga, 10, 0) == NULL, 1);
}

#define TIME(name, code)              \
	do {                              \
		u32 c;                        \
		int i;                        \
		WARMRUN(c, {                  \
			for(i = 0; i < N; i++)    \
				sink = code;          \
		});                           \
		row(name, c);                 \
	} while(0)
static void durations(void) {
	draw(0);
	TIME("fix16_div x1024, meme signe", fix16_div(a[i], b[i]));
	TIME("fix16_sdiv x1024, meme signe", fix16_sdiv(a[i], b[i]));
	draw(1);
	TIME("fix16_div x1024, signes opposes", fix16_div(a[i], b[i]));
	TIME("fix16_sdiv x1024, signes opposes", fix16_sdiv(a[i], b[i]));
	TIME("fix16_atan2 x1024", fix16_atan2(a[i], b[i]));
	TIME("fract32_create x1024", fract32_create(i, 1024 + i));
	TIME("fix16_tan x1024", fix16_tan(a[i]));
	TIME("uint32_log2 x1024", uint32_log2(a[i]));
}

int main(void) {
	check("fix16_div(-10, 2)", fix16_div(-10 * 65536, 2 * 65536), -5 * 65536);
	check("fix16_div(10, -2)", fix16_div(10 * 65536, -2 * 65536), -5 * 65536);
	check("fix16_sdiv(-10, 2)", fix16_sdiv(-10 * 65536, 2 * 65536), -5 * 65536);
	check("fix16_sdiv(-32768, 1/65536)", fix16_sdiv(fix16_MIN, 1), fix16_MIN);
	check("fix16_asin(-1/2) + fix16_asin(1/2)", fix16_asin(-32768) + fix16_asin(32768), 0);
	divisions();
	saturation();
	fractions();
	others();
	divers();
	durations();
	check("fract32_create(0, 1)", fract32_create(0, 1), 0); /* divisait par zéro */
	return 0;
}
