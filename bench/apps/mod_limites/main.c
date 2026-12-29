/* Musiques aux nombres impossibles, lues par MikMod à travers SDL_mixer. Chaque fichier est d'abord juste, et accepté ; puis un
 * seul nombre change, et il doit être refusé sans écrire hors de la mémoire : plus de 65 535 pistes (DSM, OKT, S3M, IT, IMF, XM,
 * MED), enveloppe de plus de 32 points (UNI). Puis des fréquences que rien ne peut jouer, dont le calcul ne finissait jamais, la
 * hauteur des notes d'un IMF, et un son WAV sans aucun canal. */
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

/* Écriture du fichier, à la suite : l pour l'octet faible d'abord, m pour l'octet fort d'abord */
static void b8(u32 v) { file[file_size++] = v; }
static void l16(u32 v) { b8(v), b8(v >> 8); }
static void l32(u32 v) { l16(v), l16(v >> 16); }
static void m16(u32 v) { b8(v >> 8), b8(v); }
static void m32(u32 v) { m16(v >> 16), m16(v); }
static void fill(u32 v, int count) {
	while(count-- > 0)
		b8(v);
}
static void text(const char* s, int size) {
	while(size-- > 0)
		b8(*s ? *s++ : 0);
}
static void start(void) {
	memset(file, 0, sizeof file);
	file_size = 0;
}
static void sound(int count) { /* un son carré, une période tous les 64 échantillons */
	int i;
	for(i = 0; i < count; i++)
		b8(sample(1, i));
}

/* Charge file[], le joue un instant et rend 1, ou 0 s'il est refusé */
static int accepted(void) {
	SDL_RWops* f = SDL_RWFromMem(file, file_size);
	Mix_Music* music = Mix_LoadMUS_RW(f);
	SDL_RWclose(f);
	if(!music)
		return 0;
	Mix_PlayMusic(music, 0);
	SDL_Delay(100);
	Mix_HaltMusic();
	Mix_FreeMusic(music);
	return 1;
}

/* Les formats, avec un nombre de motifs au choix. Seuls DSM et OKT annoncent plus de motifs qu'ils n'en contiennent. */
static void dsm(int patterns) {
	int i;
	start(), text("RIFF", 4), l32(0), text("DSMFSONG", 8), l32(192), text("ESSAI", 28);
	l16(1), l16(0), l32(0), l16(1), l16(1), l16(patterns), l16(16), b8(64), b8(64), b8(6), b8(125), fill(0, 16 + 128);
	for(i = 0; i < 3; i++)
		text("PATT", 4), l32(66), l16(66), fill(0, 64);
	text("INST", 4), l32(64), fill(0, 64);
	put32(file + 4, file_size - 8);
}
static void okt(int patterns) {
	int i;
	start(), text("OKTASONGCMOD", 12), m32(8), m16(1), m16(1), m16(1), m16(1), text("SAMP", 4), m32(32), fill(0, 32);
	text("SPEE", 4), m32(2), m16(6), text("SLEN", 4), m32(2), m16(patterns), text("PLEN", 4), m32(2), m16(1);
	text("PATT", 4), m32(128), fill(0, 128);
	for(i = 0; i < 3; i++)
		text("PBOD", 4), m32(2 + 4 * 8 * 4), m16(4), fill(0, 4 * 8 * 4);
}
static void s3m(int patterns) { /* 32 voies, tous les motifs au même endroit */
	int i, at = (98 + 2 + 2 * patterns + 15) / 16;
	start(), text("ESSAI", 28), b8(26), b8(16), l16(0), l16(2), l16(1), l16(patterns), l16(0), l16(0x1320), l16(2);
	text("SCRM", 4), b8(64), b8(6), b8(125), b8(48), l16(0), fill(0, 8), l16(0);
	for(i = 0; i < 32; i++)
		b8(i);
	b8(0), b8(255), l16(at);
	for(i = 0; i < patterns; i++)
		l16(at + 5);
	fill(0, at * 16 - file_size), b8(1), fill(0, 27), b8(64), fill(0, 3), l32(8363), fill(0, 40), text("SCRS", 4);
	l16(2 + 32 * 3 + 64);
	for(i = 0; i < 32; i++)
		b8(32 | i), b8(0x40), b8(0);
	fill(0, 64 + 64);
}
static void it(int patterns, u32 frequency) { /* 64 voies, tous les motifs au même endroit */
	int i, at = 194 + 4 + 4 * patterns;
	start(), text("IMPMESSAI", 30), l16(0), l16(2), l16(0), l16(1), l16(patterns), l16(0x214), l16(0x200), l16(9), l16(0);
	b8(128), b8(48), b8(6), b8(125), b8(128), fill(0, 1 + 2 + 4 + 4), fill(32, 64), fill(64, 64), b8(0), b8(255), l32(at);
	for(i = 0; i < patterns; i++)
		l32(at + 80 + 64);
	text("IMPS", 16), b8(0), b8(64), b8(0x11), b8(64), text("SON", 26), b8(1), b8(32);
	l32(64), l32(0), l32(64), l32(frequency), l32(0), l32(0), l32(at + 80), l32(0), sound(64);
	l16(64 * 4 + 32), l16(32), l32(0);
	b8(128 | 1), b8(3), b8(60), b8(1);
	for(i = 2; i <= 64; i++)
		b8(128 | i), b8(1), b8(255);
	fill(0, 32 + 64);
}
static void imf(int voices, int patterns, int linear, u32 frequency) { /* la première note joue le son à sa propre fréquence */
	int i;
	start(), text("ESSAI", 32), l16(1), l16(patterns), l16(1), l16(linear), fill(0, 8), b8(6), b8(125), b8(64);
	b8(64), fill(0, 8), text("IM10", 4);
	for(i = 0; i < 32; i++)
		text("VOIE", 12), l16(0), b8(128), b8(i < voices ? 0 : 2);
	b8(0), fill(255, 255);
	for(i = 0; i < patterns; i++)
		if(patterns < 4)
			l16(4 + 3 + 64), l16(64), b8(32), b8(0x40), b8(1), fill(0, 64);
		else
			l16(5), l16(1), b8(0);
	text("INSTRUMENT", 32), fill(0, 128 + 216), l16(0), l16(1), text("II10SON", 4 + 16);
	l32(4096), l32(0), l32(4096), l32(frequency), b8(64), b8(128), fill(0, 14), b8(1), fill(0, 11), text("IS10", 4);
	sound(4096), fill(0, 64);
}
static void xm(int patterns) { /* 64 voies, des motifs sans ligne */
	int i;
	start(), text("Extended Module: ESSAI", 37), b8(26), text("FastTracker v2.00   ", 20), l16(0x104), l32(276);
	l16(1), l16(0), l16(64), l16(patterns), l16(1), l16(1), l16(6), l16(125), fill(0, 256);
	for(i = 0; i < patterns; i++)
		l32(9), b8(0), l16(0), l16(0);
	l32(263), text("INSTRUMENT", 22), b8(0), l16(1), l32(40), fill(0, 263 - 33);
	l32(0), l32(0), l32(0), b8(64), fill(0, 2), b8(128), fill(0, 2 + 22);
}
static void med(int patterns, int version) { /* 16 voies, tous les motifs au même endroit */
	int i;
	start(), text(version ? "MMD1" : "MMD0", 4), m32(0), m32(52), m32(0), m32(844), m32(0), m32(840), fill(0, 24);
	fill(0, 63 * 8), m16(patterns), m16(1), fill(0, 256), m16(33), fill(0, 3), b8(6), fill(0, 16), b8(64), b8(1), m32(0);
	for(i = 0; i < patterns; i++)
		m32(844 + 4 * patterns);
	if(version)
		m16(16), m16(0), m32(0);
	else
		b8(16), b8(0);
	fill(0, 16 * 4 + 64);
}
/* UNI, le format de MikMod lui-même : une voie, une note, un son, une enveloppe de volume */
static void track(void) {
	static const u8 rows[] = {5, 1, 48, 2, 0, 0xE1, 0xE1, 0xE1, 0xE1, 0xE1, 0xE1, 0xE1, 0};
	unsigned i;
	for(i = 0; i < sizeof rows; i++)
		b8(rows[i]);
}
#define TRACK 13
static void un06(int flags, int points, u32 speed) {
	int i;
	start(), text("UN06", 5), m16(flags), b8(1), b8(8), m16(1), m16(1), m16(1), m16(1), m16(1), m16(0), b8(6), b8(125), b8(128);
	l16(0), l16(0), l16(0), b8(0), m16(128), b8(64);
	m16(0x22), m32(speed), b8(64), m16(128), m32(4096), m32(0), m32(4096), m32(0), m32(0), b8(64), fill(0, 5), l16(0);
	if(flags & UF_INST) {
		fill(0, 4), b8(64), m16(128), fill(0, 4), m16(0), b8(1), b8(points), fill(0, 4);
		for(i = 0; i < points; i++)
			m16(i * 4), m16(64);
		fill(0, 6 + 6 + 120);
		for(i = 0; i < 120; i++)
			b8(i);
		l16(0);
	}
	m16(64), m16(0), m16(TRACK), track(), sound(4096), fill(0, 64);
}
static void un05(int points) { /* toujours 12 points dans le fichier */
	int i;
	start(), text("UN05", 4), b8(1), l16(1), l16(0), l16(1), l16(1), l16(1), b8(6), b8(125), fill(0, 256), fill(128, 32), b8(0);
	l16(0), l16(0), l16(0), b8(1), fill(0, 96), b8(1), b8(points), fill(0, 3);
	for(i = 0; i < 12; i++)
		l16(i * 4), l16(64);
	fill(0, 5 + 48 + 4), l16(0), l16(0);
	l16(8363), b8(0), b8(64), b8(128), l32(4096), l32(0), l32(4096), l16(0x22), l16(0);
	l16(64), l16(0), l16(TRACK), track(), sound(4096), fill(0, 64);
}

/* Fréquence jouée, en changements de signe du son sur 22 050 échantillons, soit une demi-seconde */
static volatile u32 heard, turns;
static void listen(void* data, Uint8* bytes, int size) {
	const Sint16* s = (const Sint16*)bytes;
	static Sint16 last;
	int i;
	for(i = 0; i < size / 2; i += 2)
		if(heard < 22050 && (heard || s[i])) {
			turns += heard && (s[i] ^ last) < 0;
			last = s[i], heard++;
		}
}
static u32 played(void) {
	SDL_RWops* f = SDL_RWFromMem(file, file_size);
	Mix_Music* music = Mix_LoadMUS_RW(f);
	int i;
	SDL_RWclose(f);
	if(!music)
		return 0;
	SDL_LockAudio();
	heard = turns = 0;
	SDL_UnlockAudio();
	Mix_PlayMusic(music, 0);
	for(i = 0; i < 200 && heard < 22050; i++)
		SDL_Delay(10);
	Mix_HaltMusic();
	Mix_FreeMusic(music);
	return turns;
}
static void wav(int channels) {
	FILE* f;
	start(), text("RIFF", 4), l32(4 + 24 + 8 + 64), text("WAVEfmt ", 8), l32(16), l16(1), l16(channels), l32(22050), l32(22050);
	l16(1), l16(8), text("data", 4), l32(64), sound(64);
	f = fopen("essai.wav", "wb");
	fwrite(file, 1, file_size, f), fclose(f);
}

int main(int argc, char** argv) {
	static const u32 rates[] = {8363, 11025, 16726, 22050, 44100};
	u32 i;

	SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER);
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);
	Mix_SetPostMix(listen, NULL);

	/* 16 voies par motif d'un DSM ou d'un MED, 8 d'un OKT, 32 d'un S3M ou d'un IMF, 64 d'un IT ou d'un XM : ici, un motif de
	 * trop pour un nombre de 16 bits */
#define BOTH(name, small, large) \
	out(2, name ", 3 motifs :"), small, result(accepted(), 1), out(2, name ", trop de motifs :"), large, result(accepted(), 0)
	BOTH("DSM", dsm(3), dsm(4097));
	BOTH("OKT", okt(3), okt(8193));
	BOTH("S3M", s3m(3), s3m(2049));
	BOTH("IT", it(3, 8363), it(1025, 8363));
	BOTH("IMF", imf(32, 3, 1, 8363), imf(32, 2049, 1, 8363));
	BOTH("XM", xm(3), xm(1025));
	BOTH("MED (MMD0)", med(3, 0), med(4097, 0));
	BOTH("MED (MMD1)", med(3, 1), med(4097, 1));

	un06(UF_XMPERIODS | UF_LINEAR | UF_INST, 12, 128);
	out(2, "UNI 6, enveloppe de 12 points :"), result(accepted(), 1);
	un06(UF_XMPERIODS | UF_LINEAR | UF_INST, 255, 128);
	out(2, "UNI 6, enveloppe de 255 points :"), result(accepted(), 0);
	un06(UF_XMPERIODS | UF_LINEAR | UF_INST, 0, 128);
	out(2, "UNI 6, enveloppe sans point :"), result(accepted(), 1);
	un05(12);
	out(2, "UNI 5, enveloppe de 12 points :"), result(accepted(), 1);
	un05(255);
	out(2, "UNI 5, enveloppe de 255 points :"), result(accepted(), 1);
	un06(UF_XMPERIODS, 0, 128);
	out(2, "UNI 6, accord d'un son de 128 :"), result(played() / 4, 130 / 4); /* 8363 Hz / 64 */
	un06(UF_XMPERIODS, 0, 0x7FFFFF80);
	out(2, "UNI 6, accord impossible :"), result(accepted(), 1);

	it(3, 0x7FFFF); /* le plus que ce format accepte */
	out(2, "IT, son a 524 287 Hz :"), result(accepted(), 1);
	imf(1, 1, 1, 0x7FFFFFFF);
	out(2, "IMF, son a 2 147 483 647 Hz :"), result(accepted(), 1);

	/* La même note, avec des sons enregistrés à des fréquences différentes : une période tous les 64 échantillons. Le format
	 * connaît deux façons de noter les hauteurs, « linéaire » et celle de l'Amiga, qui doivent donner la même chose. */
	for(i = 0; i < 2 * (sizeof rates / sizeof *rates); i++) {
		u32 rate = rates[i / 2], got, expected = rate / 64;
		imf(1, 1, ~i & 1, rate);
		got = played();
		out(2, i & 1 ? "IMF, periodes de l'Amiga, son a " : "IMF, periodes lineaires, son a "), outu(2, rate, 0), out(2, " Hz :");
		result(got + 2 >= expected && got <= expected + 2 ? expected : got, expected);
	}

	wav(1);
	md_mode |= DMODE_SOFT_SNDFX; /* SDL_mixer ne sert de MikMod que pour les musiques */
	{
		SAMPLE* s = Sample_Load("essai.wav");
		out(2, "WAV, 1 canal :"), result(s ? s->speed : 0, 22050);
		if(s)
			Sample_Free(s);
		wav(0);
		s = Sample_Load("essai.wav");
		out(2, "WAV, 0 canal :"), result(s != NULL, 0);
		if(s)
			Sample_Free(s);
	}
	remove("essai.wav");

	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
