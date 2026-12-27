/* Musiques IT jouées par SDL_mixer avec MikMod : instruments compressés de 8 et 16 bits, à comparer avec les mêmes sans
 * compression, motif de 256 lignes, durée et mémoire du chargement, fichiers coupés ou abîmés. Puis une très longue glissade
 * vers le grave d'un XM, et un morceau de plus de 256 positions. */
#include "mod_essai.h"
#include <SDL/SDL.h>
#include <SDL/SDL_mixer.h>
#include <mikmod.h>

static void result(int value, int expected) {
	if(value == expected)
		out(2, " ok\n");
	else
		out(2, " FAUX (obtenu "), outu(2, value, 0), out(2, ", attendu "), outu(2, expected, 0), out(2, ")\n");
}

/* Ce que joue SDL_mixer, à partir du premier son : le début d'un morceau attend la fin du pas du précédent */
#define SUMMED 30000
static volatile u32 heard, sum, turns, loudest;
static void listen(void* data, Uint8* sound, int size) {
	const Sint16* s = (const Sint16*)sound;
	int i;
	for(i = 0; i < size / 2 && heard < SUMMED; i++)
		if(heard || s[i])
			sum = (sum ^ (Uint16)s[i]) * 16777619u, heard++;
	for(i = 2; i < size / 2; i += 2) {
		turns += (s[i] ^ s[i - 2]) < 0;
		if(s[i] > (int)loudest)
			loudest = s[i];
	}
}
static void clear(void) {
	SDL_LockAudio();
	heard = sum = turns = loudest = 0;
	SDL_UnlockAudio();
}
static Mix_Music* open_file(u32 size) {
	SDL_RWops* memory_file = SDL_RWFromMem(file, size);
	Mix_Music* music = Mix_LoadMUS_RW(memory_file);
	SDL_RWclose(memory_file);
	return music;
}
/* Joue le début du morceau de file[] et rend la somme de ce qu'on entend, ou 0 s'il est refusé */
static u32 play(u32 size) {
	Mix_Music* music = open_file(size);
	u32 got = 0;
	if(!music)
		return 0;
	clear();
	Mix_PlayMusic(music, 0);
	while(heard < SUMMED)
		SDL_Delay(1);
	got = sum | 1;
	Mix_HaltMusic();
	Mix_FreeMusic(music);
	return got;
}

/* Compression d'Impulse Tracker 2.14 : chaque différence entre deux échantillons tient sur un nombre de bits qui change en
 * route. Ici, il change sans cesse et au hasard : toutes les façons de l'écrire servent. */
static u32 seed, bit_place, block;
static u32 any(void) { return seed = seed * 1664525 + 1013904223, seed >> 8; }
static void bits(u32 value, int count) {
	for(; count--; value >>= 1, bit_place++)
		file[block + 2 + (bit_place >> 3)] |= (value & 1) << (bit_place & 7);
}
static u32 pack(u32 at, const Sint16* values, int count, int wide, int twice) {
	const int full = wide ? 17 : 9, few = wide ? 16 : 8, more = wide ? 4 : 3;
	int width = full, last = 0, last_step = 0, i;
	block = at, bit_place = 0;
	for(i = 0; i < count; i++) {
		int step = values[i] - last, code, k, size;
		last = values[i];
		if(twice) /* 2.15 : différence des différences */
			code = step - last_step, last_step = step;
		else
			code = step;
		code = wide ? (Sint16)code : (Sint8)code;
		for(size = 1; size < few && (code < -(1 << (size - 1)) || code >= 1 << (size - 1)); size++) {
		}
		size += any() % (full - size + 1); /* le nombre de bits du prochain, au moins assez */
		for(;; size++) { /* sans les valeurs réservées aux changements */
			u32 x = code & ((1 << size) - 1);
			u32 y = ((wide ? 0xFFFF : 0xFF) >> (full - size)) - (wide ? 8 : 4);
			if(size == full || (size < 7 ? x != 1u << (size - 1) : x <= y || x > y + (wide ? 16 : 8)))
				break;
		}
		if(size != width) {
			k = size > width ? size - 1 : size;
			if(width < 7)
				bits(1 << (width - 1), width), bits(k - 1, more);
			else if(width < full)
				bits(((wide ? 0xFFFF : 0xFF) >> (full - width)) - (wide ? 8 : 4) + k, width);
			else
				bits((wide ? 0x10000 : 0x100) + size - 1, full);
			width = size;
		}
		bits(code & (wide ? 0xFFFF : 0xFF) & ((1 << width) - 1), width);
	}
	put16(file + block, (bit_place + 7) >> 3);
	return block + 2 + ((bit_place + 7) >> 3);
}

/* Un morceau IT : ses motifs ont tous rows lignes ; sur chaque voie, une note au début, puis une autre sur la dernière ligne */
#define LENGTH 3000
static Sint16 wave[LENGTH];
enum { PLAIN, PACKED, PACKED_TWICE };
static u32 write_it(int patterns, int rows, int voices, int wide, int packing) {
	u32 n, offsets = 192 + patterns + 1, i, r, v;
	memset(file, 0, sizeof file);
	put(0, "IMPMEssai"), put16(file + 32, patterns + 1), put16(file + 36, 1), put16(file + 38, patterns);
	put16(file + 40, 0x214), put16(file + 42, 0x214), put16(file + 44, 9);
	file[48] = 128, file[49] = 48, file[50] = 6, file[51] = 125, file[52] = 128;
	memset(file + 64, 32, 64), memset(file + 128, 64, 64);
	for(i = 0; i < patterns; i++)
		file[192 + i] = i;
	file[192 + patterns] = 255;
	n = offsets + 4 + 4 * patterns;
	put32(file + offsets, n);
	put(n, "IMPS"), file[n + 17] = 64, file[n + 18] = 1 | (wide ? 2 : 0) | (packing ? 8 : 0), file[n + 19] = 64;
	file[n + 46] = 1 | (packing == PACKED_TWICE ? 4 : 0), file[n + 47] = 32;
	put32(file + n + 48, LENGTH), put32(file + n + 60, 22050), put32(file + n + 72, n + 80);
	n += 80;
	if(packing)
		n = pack(n, wave, LENGTH, wide, packing == PACKED_TWICE);
	else
		for(i = 0; i < LENGTH; i++) {
			file[n++] = wave[i];
			if(wide)
				file[n++] = wave[i] >> 8;
		}
	for(i = 0; i < patterns; i++) {
		u32 start = n;
		put32(file + offsets + 4 + 4 * i, n);
		n += 8;
		for(r = 0; r < rows; r++) {
			if(r == 0 || r == rows - 1)
				for(v = 0; v < voices; v++)
					file[n] = 0x80 | (v + 1), file[n + 1] = 3, file[n + 2] = 60 + (r ? 12 : 0) + v % 5, file[n + 3] = 1, n += 4;
			n++;
		}
		put16(file + start, n - start - 8), put16(file + start + 2, rows);
	}
	return n;
}
static void waves(int wide) {
	int i;
	seed = 5;
	for(i = 0; i < LENGTH; i++) { /* des passages calmes et d'autres où tout l'intervalle sert */
		int range = i / 300 & 1 ? 255 : 9;
		wave[i] = wide ? (Sint16)((any() & 0xFF) * (range + 2) - 128 * range) : (Sint8)(any() % range - range / 2);
	}
}

int main(int argc, char** argv) {
	Mix_Music* music;
	u32 size, before, start, alone, i;
	SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER);
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);
	Mix_SetPostMix(listen, 0);

	for(i = 0; i < 2; i++) {
		waves(i);
		play(write_it(1, 16, 2, i, PLAIN)); /* le volume du tout premier morceau monte plus doucement : on ne le compare pas */
		alone = play(write_it(1, 16, 2, i, PLAIN));
		out(2, i ? "IT, 16 bits : il s'entend :" : "IT, 8 bits : il s'entend :");
		result(alone && loudest > 200, 1);
		out(2, "   compresse : le meme son :");
		result(play(write_it(1, 16, 2, i, PACKED)) == alone, 1);
		out(2, "   compresse avec la version 2.15 : le meme son :");
		result(play(write_it(1, 16, 2, i, PACKED_TWICE)) == alone, 1);
	}

	/* Les motifs d'un IT ont 200 lignes au plus, mais MikMod accepte ceux de 256 */
	out(2, "IT, motif de 256 lignes sur 64 voies : charge :");
	waves(0);
	music = open_file(write_it(1, 256, 64, 0, PLAIN));
	result(music != 0, 1);
	if(music) {
		/* 6 pas de 20 ms par ligne : la dernière commence à 30,6 s, la première note est finie depuis longtemps */
		out(2, "   la note de la derniere ligne s'entend, et rien juste avant :");
		Mix_PlayMusic(music, 0);
		SDL_Delay(29000);
		clear();
		SDL_Delay(1000);
		i = loudest;
		SDL_Delay(1200);
		result(i == 0 && loudest > 200, 1);
		Mix_HaltMusic();
		Mix_FreeMusic(music);
	}

	size = write_it(20, 64, 8, 0, PLAIN);
	Mix_FreeMusic(open_file(size));
	before = memory();
	start = CYC();
	music = open_file(size);
	row("IT de 20 motifs de 8 voies, chargement", CYC() - start);
	row("   memoire (octets)", memory() - before);
	Mix_FreeMusic(music);
	out(2, "   rendue ensuite :");
	result(memory() - before, 0);

	out(2, "IT coupe a 150 endroits : pas de plantage, memoire rendue :");
	for(i = 1; i <= 150; i++)
		if((music = open_file(size * i / 151)) != 0)
			Mix_FreeMusic(music);
	result(memory() - before, 0);
	waves(1);
	size = write_it(1, 16, 2, 1, PACKED);
	out(2, "IT compresse, 300 fois avec quelques octets au hasard :");
	for(i = 0; i < 300; i++) {
		int k;
		u8 kept[4];
		u32 at[4];
		for(k = 0; k < 4; k++)
			at[k] = 200 + any() % (size - 200), kept[k] = file[at[k]], file[at[k]] = any() >> 4;
		if((music = open_file(size)) != 0)
			Mix_FreeMusic(music);
		for(k = 3; k >= 0; k--)
			file[at[k]] = kept[k];
	}
	result(memory() - before, 0);

	/* 28 octaves vers le grave, puis la note relancée : MikMod jouait un son aigu, car le décalage de sa table dépassait 31 bits */
	module(XM, "C-4 1 2FF|2FF|2FF|2FF|240|E91|E91|E91|E91");
	music = open_file(file_size);
	out(2, "XM, note tres grave relancee : pas de son aigu :");
	clear();
	Mix_PlayMusic(music, 0);
	SDL_Delay(100);
	i = loudest;
	SDL_Delay(510);
	clear();
	SDL_Delay(300);
	result(i > 2000 ? turns : 1000000, 0);
	Mix_HaltMusic();
	Mix_FreeMusic(music);

	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
