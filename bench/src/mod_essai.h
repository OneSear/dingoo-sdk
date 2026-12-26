/* Outils des essais de musiques : petits modules MOD, S3M et XM écrits en mémoire à partir d'un texte, comme dans un tracker.
 * « | » sépare les lignes d'un motif, « / » ses voies et un saut de ligne les motifs. Une case contient, dans cet ordre et si
 * besoin, une note (C-4 : 8363 Hz, === : relâchée), un instrument (un chiffre), un volume (v20 : 32) et un effet :
 * "C-4 1 v20 A02".
 * Instruments : 1, son tenu ; 2, le même au volume 32 ; 3, 1024 échantillons sans boucle ; 4, son tenu à boucle de 6. */
#ifndef MOD_ESSAI_H
#define MOD_ESSAI_H
#include "bench.h"

enum { MOD, S3M, XM };
#define PATTERNS 4
#define ROWS     64
#define VOICES   16
#define NONE     255
/* Réglages du prochain module, remis à ces valeurs après chacun */
static int voices = 4, tempo = 125, restart = 0, global_volume = 64;
static const u8* orders; /* suite des motifs, 0 : tous, dans l'ordre */
static int order_count;

static struct cell {
	u8 note, instrument, volume, effect, operand;
} cells[PATTERNS][ROWS][VOICES];
static u8 file[80000];
static u32 file_size;

static inline int hexa(char c) {
	return c <= '9' ? c - '0' : c - 'A' + 10;
}
static inline void put16(u8* p, u32 v) {
	p[0] = v;
	p[1] = v >> 8;
}
static inline void put32(u8* p, u32 v) {
	put16(p, v);
	put16(p + 2, v >> 16);
}
static inline void put(u32 at, const char* text) {
	while(*text)
		file[at++] = *text++;
}
/* Lit le texte et rend le nombre de motifs */
static int read_text(const char* s, int format) {
	int p = 0, r = 0, v = 0, i, j, k;
	for(i = 0; i < PATTERNS; i++)
		for(j = 0; j < ROWS; j++)
			for(k = 0; k < VOICES; k++) {
				struct cell* c = &cells[i][j][k];
				c->note = c->volume = NONE;
				c->instrument = c->effect = c->operand = 0;
			}
	for(; *s; s++) {
		struct cell* c = &cells[p][r][v];
		if(*s == '/')
			v++;
		else if(*s == '|')
			r++, v = 0;
		else if(*s == '\n')
			p++, r = v = 0;
		else if(*s == '=')
			c->note = 254, s += 2;
		else if(*s == 'v')
			c->volume = hexa(s[1]) * 16 + hexa(s[2]), s += 2;
		else if(*s != ' ' && (s[1] == '-' || s[1] == '#')) {
			static const u8 semitone[7] = {9, 11, 0, 2, 4, 5, 7};
			c->note = (s[2] - '0') * 12 + semitone[*s - 'A'] + (s[1] == '#');
			s += 2;
		} else if(*s != ' ' && (s[1] == ' ' || s[1] == '|' || s[1] == '/' || s[1] == '\n' || !s[1]))
			c->instrument = *s - '0';
		else if(*s != ' ') {
			c->effect = format == S3M ? *s - 'A' + 1 : hexa(*s);
			c->operand = hexa(s[1]) * 16 + hexa(s[2]);
			s += 2;
		}
	}
	return p + 1;
}

/* Instruments */
static inline int length(int i) {
	return i == 3 ? 1024 : i == 4 ? 6 : 64;
}
static inline int sample(int i, int at) {
	return i == 3 ? (at * 37 & 127) - 64 : at % length(i) < length(i) / 2 ? 100 : -100;
}
static inline int volume(int i) {
	return i == 2 ? 32 : 64;
}

static u32 write_mod(int patterns) {
	static const u16 periods[12] = {428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226}; /* octave 4 */
	u32 n = 1084;
	int i, j, k;
	for(i = 1; i <= 4; i++) {
		u8* h = file + 20 + 30 * (i - 1);
		h[22] = length(i) / 2 >> 8, h[23] = length(i) / 2, h[25] = volume(i);
		h[29] = i == 3 ? 1 : length(i) / 2;
	}
	for(; i <= 31; i++)
		file[20 + 30 * (i - 1) + 29] = 1;
	file[950] = order_count, file[951] = restart;
	for(i = 0; i < order_count; i++)
		file[952 + i] = orders ? orders[i] : i;
	put(1080, voices == 4 ? "M.K." : "8CHN");
	for(i = 0; i < patterns; i++)
		for(j = 0; j < ROWS; j++)
			for(k = 0; k < voices; k++, n += 4) {
				struct cell* c = &cells[i][j][k];
				u32 period = c->note == NONE ? 0 : periods[c->note % 12] * 16 >> c->note / 12;
				file[n] = period >> 8, file[n + 1] = period, file[n + 2] = c->instrument << 4 | c->effect, file[n + 3] = c->operand;
			}
	for(i = 1; i <= 4; i++)
		for(j = 0; j < length(i); j++)
			file[n++] = sample(i, j);
	return n;
}

static u32 write_s3m(int patterns) {
	u32 n, instruments = 0x60 + (order_count + 1 & ~1), i, j, k;
	put(0, "ESSAI"), file[28] = 0x1A, file[29] = 16;
	put16(file + 32, order_count + 1 & ~1), put16(file + 34, 4), put16(file + 36, patterns);
	put16(file + 40, 0x1320), put16(file + 42, 2), put(44, "SCRM");
	file[48] = global_volume, file[49] = 6, file[50] = tempo, file[51] = 0x30;
	for(i = 0; i < 32; i++)
		file[64 + i] = i < voices ? i : NONE;
	file[0x60 + order_count] = NONE;
	for(i = 0; i < order_count; i++)
		file[0x60 + i] = orders ? orders[i] : i;
	n = instruments + 2 * (4 + patterns) + 15 & ~15;
	for(i = 1; i <= 4; i++, n += 80) {
		put16(file + instruments + 2 * (i - 1), n >> 4);
		file[n] = 1, put32(file + n + 16, length(i)), put32(file + n + 24, i == 3 ? 0 : length(i));
		file[n + 28] = volume(i), file[n + 31] = i != 3, put32(file + n + 32, 8363), put(n + 76, "SCRS");
	}
	for(i = 0; i < patterns; i++) {
		u32 start = n;
		put16(file + instruments + 2 * (4 + i), n >> 4);
		n += 2;
		for(j = 0; j < ROWS; j++) {
			for(k = 0; k < voices; k++) {
				struct cell* c = &cells[i][j][k];
				u8* what = &file[n];
				*what = k;
				n++;
				if(c->note != NONE || c->instrument) {
					*what |= 32;
					file[n++] = c->note < 254 ? c->note / 12 << 4 | c->note % 12 : c->note;
					file[n++] = c->instrument;
				}
				if(c->volume != NONE)
					*what |= 64, file[n++] = c->volume;
				if(c->effect)
					*what |= 128, file[n++] = c->effect, file[n++] = c->operand;
				if(*what == k)
					n--;
			}
			file[n++] = 0;
		}
		put16(file + start, n - start);
		n = n + 15 & ~15;
	}
	for(i = 1; i <= 4; i++) {
		u32 h = (file[instruments + 2 * (i - 1)] | file[instruments + 2 * (i - 1) + 1] << 8) << 4;
		put16(file + h + 14, n >> 4);
		for(j = 0; j < length(i); j++)
			file[n++] = sample(i, j) + 128;
		n = n + 15 & ~15;
	}
	return n;
}

static u32 write_xm(int patterns) {
	u32 n = 336;
	int i, j, k;
	put(0, "Extended Module: ESSAI"), file[37] = 0x1A, put(38, "FastTracker v2.00"), put16(file + 58, 0x104);
	put32(file + 60, 276);
	put16(file + 64, order_count), put16(file + 66, restart), put16(file + 68, voices), put16(file + 70, patterns);
	put16(file + 72, 4), put16(file + 74, 1), put16(file + 76, 6), put16(file + 78, tempo);
	for(i = 0; i < order_count; i++)
		file[80 + i] = orders ? orders[i] : i;
	for(i = 0; i < patterns; i++) {
		u32 start = n;
		put32(file + n, 9), put16(file + n + 5, ROWS);
		n += 9;
		for(j = 0; j < ROWS; j++)
			for(k = 0; k < voices; k++) {
				struct cell* c = &cells[i][j][k];
				u8* what = &file[n++];
				*what = 128;
				if(c->note != NONE)
					*what |= 1, file[n++] = c->note == 254 ? 97 : c->note + 1;
				if(c->instrument)
					*what |= 2, file[n++] = c->instrument;
				if(c->volume != NONE)
					*what |= 4, file[n++] = c->volume;
				if(c->effect || c->operand)
					*what |= 24, file[n++] = c->effect, file[n++] = c->operand;
			}
		put16(file + start + 7, n - start - 9);
	}
	for(i = 1; i <= 4; i++) {
		put32(file + n, 263), put16(file + n + 27, 1), put32(file + n + 29, 40);
		n += 263;
		put32(file + n, length(i)), put32(file + n + 8, i == 3 ? 0 : length(i));
		file[n + 12] = volume(i), file[n + 14] = i != 3, file[n + 15] = 128;
		n += 40;
		for(j = 0; j < length(i); j++)
			file[n++] = sample(i, j) - (j ? sample(i, j - 1) : 0);
	}
	return n;
}

/* Écrit un module dans file[] et sa taille dans file_size */
static void module(int format, const char* text) {
	int patterns = read_text(text, format);
	u32 i;
	if(!orders && !order_count)
		order_count = patterns;
	for(i = 0; i < sizeof file; i++)
		file[i] = 0;
	file_size = format == MOD ? write_mod(patterns) : format == S3M ? write_s3m(patterns) : write_xm(patterns);
	voices = 4, tempo = 125, restart = 0, global_volume = 64;
	orders = 0, order_count = 0;
}

/* Mémoire demandée à malloc() et pas encore rendue, d'après l'en-tête que le mini-firmware met devant chaque bloc, sans les tables
 * de 1028 octets où le SDK note l'adresse des blocs */
static inline u32 memory(void) {
	const u32* p = (const u32*)0x81000000;
	u32 total = 0;
	for(; p[1] == 0x600DB10Cu || p[1] == 0xF4EEB10Cu; p += (p[0] + 71 & ~31u) / 4)
		if(p[1] == 0x600DB10Cu && p[0] != 1028)
			total += p[0];
	return total;
}
#endif
