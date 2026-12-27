/* Musiques jouées par SDL_mixer avec MikMod, cas particuliers des formats : XM dont le dernier son est vide, XM à en-tête
 * court, boucle de motif de FastTracker 2 et de ModPlug Tracker, S3M d'un autre logiciel, S3M fini par un motif,
 * textes des FAR et des ULT, son des AMF 1.0, chargement d'un XM de 60 instruments ; puis des fichiers abîmés : IT à motif vide,
 * STX à 300 positions, ULT à 100 voies, OKT coupé et DSM aux effets inconnus. */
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

/* Fichier en mémoire qui compte ce que le chargement demande */
static int reads, seeks;
static int (*memory_read)(SDL_RWops*, void*, int, int);
static int (*memory_seek)(SDL_RWops*, int, int);
static int count_read(SDL_RWops* f, void* to, int size, int n) {
	reads++;
	return memory_read(f, to, size, n);
}
static int count_seek(SDL_RWops* f, int offset, int from) {
	seeks += offset || from != RW_SEEK_CUR; /* sans SDL_RWtell() */
	return memory_seek(f, offset, from);
}
static Mix_Music* open_file(void) {
	SDL_RWops* f = SDL_RWFromMem(file, file_size);
	Mix_Music* music;
	memory_read = f->read, memory_seek = f->seek;
	f->read = count_read, f->seek = count_seek;
	reads = seeks = 0;
	music = Mix_LoadMUS_RW(f);
	SDL_RWclose(f);
	return music;
}
/* Commence le morceau de file[], ou rend NULL */
static Mix_Music* playing;
static MODULE* start(void) {
	if(!(playing = open_file()))
		return NULL;
	Mix_PlayMusic(playing, 0);
	return Player_GetModule();
}
static void stop(void) {
	Mix_HaltMusic();
	if(playing)
		Mix_FreeMusic(playing);
	playing = NULL;
}
static void accepted(const char* what, int expected) {
	out(2, what);
	result(start() != NULL, expected);
	if(playing)
		SDL_Delay(200);
	stop();
}

/* Le chemin suivi : "position.ligne " au début, puis à chaque saut (au retour d'une boucle, c'est la ligne d'avant) */
static char path[200];
static int path_end;
static MikMod_player_t play_tick;
static void follow(void) {
	static int position, line;
	MODULE* m = Player_GetModule();
	int first = !path_end;
	play_tick();
	if(!m || path_end > (int)sizeof path - 10)
		return;
	if(first || m->sngpos != position || m->patpos != line && m->patpos != line + 1) {
		path[path_end++] = '0' + m->sngpos, path[path_end++] = '.';
		if(m->patpos > 9)
			path[path_end++] = '0' + m->patpos / 10;
		path[path_end++] = '0' + m->patpos % 10, path[path_end++] = ' ', path[path_end] = 0;
	}
	position = m->sngpos, line = m->patpos;
}
static void loops(const char* what, int format, const char* text, const char* expected) {
	int i;
	module(format < 0 ? XM : format, text);
	if(format < 0)
		memset(file + 17 + 5, ' ', 15); /* FastTracker 2 complète le nom avec des espaces, ModPlug avec des zéros */
	out(2, what), out(2, " :");
	path_end = 0, path[0] = 0;
	if(start()) {
		SDL_LockAudio();
		play_tick = MikMod_RegisterPlayer(follow);
		SDL_UnlockAudio();
		for(i = 0; i < 400 && Mix_PlayingMusic(); i++)
			SDL_Delay(10);
		SDL_LockAudio();
		MikMod_RegisterPlayer(play_tick);
		SDL_UnlockAudio();
	}
	stop();
	for(i = 0; expected[i] && expected[i] == path[i]; i++) {
	}
	if(expected[i])
		out(2, " FAUX (obtenu "), out(2, path), out(2, ")\n");
	else
		out(2, " ok\n");
}
static void comment(const char* what, const char* expected) {
	MODULE* m = start();
	const char* text = m ? m->comment : 0;
	int i;
	out(2, what);
	for(i = 0; text && expected[i] && text[i] == expected[i]; i++) {
	}
	if(text && !expected[i] && !text[i])
		out(2, " ok\n");
	else {
		out(2, " FAUX (obtenu \"");
		for(i = 0; text && text[i]; i++) {
			char c[2] = {text[i] == '\r' ? '|' : text[i], 0};
			out(2, c);
		}
		out(2, "\")\n");
	}
	stop();
}
static void big16(int at, int v) {
	file[at] = v >> 8, file[at + 1] = v;
}

/* Un XM d'une note et de n instruments, chacun d'un son de 100 octets, ou vides un sur deux */
static void many(int n) {
	u32 at = 336, i, j;
	memset(file, 0, sizeof file);
	put(0, "Extended Module: ESSAI"), file[37] = 0x1A, put(38, "FastTracker v2.00"), put16(file + 58, 0x104);
	put32(file + 60, 276), put16(file + 64, 1), put16(file + 68, 2), put16(file + 70, 1), put16(file + 72, n);
	put16(file + 74, 1), put16(file + 76, 6), put16(file + 78, 125);
	put32(file + at, 9), put16(file + at + 5, 1), put16(file + at + 7, 4);
	file[at + 9] = 0x83, file[at + 10] = 49, file[at + 11] = 1, file[at + 12] = 0x80;
	at += 13;
	for(i = 0; i < n; i++) {
		put32(file + at, 263), put(at + 4, "INSTRUMENT"), put16(file + at + 27, ~i & 1), put32(file + at + 29, 40);
		at += 263;
		if(~i & 1) {
			put32(file + at, 100), put32(file + at + 8, 100), file[at + 12] = 64, file[at + 14] = 1, file[at + 15] = 128;
			at += 40;
			for(j = 0; j < 100; j++)
				file[at++] = j * i;
		}
	}
	file_size = at;
}

static int loaded(void) { /* octets réservés, après avoir rendu la musique */
	Mix_Music* m = open_file();
	if(m)
		Mix_FreeMusic(m);
	return memory();
}

int main(int argc, char** argv) {
	MODULE* m;
	u32 t, i, n;

	SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER);
	Mix_OpenAudio(44100, AUDIO_S16, 2, 2048);

	/* FastTracker 2 enregistre un son vide quand il a un nom */
	module(XM, "C-4 1||||C-5 2");
	file_size -= length(4), put32(file + file_size - 40, 0), put32(file + file_size - 32, 0);
	accepted("XM dont le dernier son est vide :", 1);

	module(XM, "C-4 1 F03|D-4 1|||C-5 2\nD-4 1\nE-4 1 B00");
	n = file_size - 336;
	put32(file + 60, 20 + 3);
	for(i = 0; i < n; i++)
		file[83 + i] = file[336 + i];
	file_size = 83 + n;
	out(2, "XM a l'en-tete court, motifs du morceau :");
	m = start();
	result(m ? m->numpos * 1000 + m->positions[0] * 100 + m->positions[1] * 10 + m->positions[2] : 0, 3012);
	out(2, "lignes de son troisieme motif :");
	result(m ? m->pattrows[2] : 0, 64);
	stop();

	/* Boucles : F01 joue une ligne par pas ; les motifs sont coupés pour aller vite */
#define TO_THE_END "||||||||||||||||||||||||||||||||||||||||||||||||||||||||" /* 56 lignes */
#define FT2 (-1)
	loops("XM, la ligne du E60 sert aussi au motif suivant", FT2, "C-4 1 F01||||E60|||E62" TO_THE_END "\nC-4 1\nC-4 1",
		"0.0 0.3 0.3 1.4 2.0 ");
	loops("XM, sauf apres un D", FT2, "C-4 1 F01||||E60|||E61|||D08\nC-4 1||||||||D00\nC-4 1", "0.0 0.3 1.8 2.0 ");
	loops("XM, sans E60", FT2, "C-4 1 F01|||||||E61" TO_THE_END "\nC-4 1", "0.0 0.0 1.0 ");
	loops("XM, E60 sans retour", FT2, "C-4 1 F01||||E60" TO_THE_END "|||\nC-4 1", "0.0 1.0 ");
	loops("XM, le E60 d'un motif sert aussi au suivant", FT2, "C-4 1 F01||||E60|||E61" TO_THE_END "\nC-4 1||||||E61"
		TO_THE_END "|\nC-4 1", "0.0 0.3 1.4 1.3 2.4 ");
	loops("XM de ModPlug Tracker", XM, "C-4 1 F01||||E60|||E61" TO_THE_END "\nC-4 1||||||E61" TO_THE_END "|\nC-4 1",
		"0.0 0.3 1.0 1.0 2.0 ");
	loops("MOD, le motif suivant commence au debut", MOD, "C-4 1 F01||||E60|||E62" TO_THE_END "\nC-4 1", "0.0 0.3 0.3 1.0 ");

	/* Un S3M écrit par Impulse Tracker, avec un son de 70 000 octets */
	module(S3M, "C-4 3");
	n = (file[0x62 + 4] | file[0x62 + 5] << 8) << 4; /* le troisième instrument */
	put32(file + n + 16, 70000), put16(file + n + 14, file_size + 15 >> 4);
	file_size = (file_size + 15 & ~15) + 70000;
	for(i = file_size - 70000; i < file_size; i++)
		file[i] = 128 + (i & 31);
	put16(file + 40, 0x3214);
	out(2, "S3M d'Impulse Tracker, son de 70000 octets :");
	m = start();
	result(m ? m->samples[2].length : 0, 70000);
	stop();

	/* Le motif à la fin du fichier, sans rien après */
	module(S3M, "C-4 1 A03");
	n = (file[0x62 + 8] | file[0x62 + 9] << 8) << 4;
	t = file[n] | file[n + 1] << 8;
	file_size = file_size + 15 & ~15;
	put16(file + 0x62 + 8, file_size >> 4);
	for(i = 0; i < t; i++)
		file[file_size++] = file[n + i];
	accepted("S3M fini par un motif :", 1);

	/* Un FAR : un motif d'une ligne, un son, et un texte de trois lignes de 132 caractères */
	memset(file, 0, sizeof file);
	put(0, "FAR\xFE" "ESSAI"), file[44] = 13, file[45] = 10, file[46] = 26, file[49] = 0x10, file[75] = 4;
	n = 98 + 2 * 132 + 5;
	put16(file + 96, n - 98), memset(file + 98, ' ', n - 98);
	put(98, "PREMIERE"), put(98 + 132, " DEUXIEME"), put(98 + 264, "FIN");
	put16(file + 47, n + 256 + 3 + 512), memset(file + n, 255, 256), file[n] = 0;
	n += 256, file[n] = 1, file[n + 1] = 1, put16(file + n + 3, 2 + 64), n += 3 + 512;
	file[n] = 1, file[n + 2] = 12, file[n + 4] = 8, n += 2 + 64;
	file[n] = 1, n += 8;
	put32(file + n + 32, 64), file[n + 37] = 15, put32(file + n + 42, 64), file[n + 47] = 8, n += 48;
	for(i = 0; i < 64; i++)
		file[n++] = sample(1, i);
	file_size = n;
	comment("FAR, texte :", "PREMIERE\r DEUXIEME\rFIN\r");

	/* Un ULT : lignes de 32 caractères, et noc + 1 voies */
	memset(file, 0, sizeof file);
	put(0, "MAS_UTrack_V002"), file[47] = 3, memset(file + 48, ' ', 96);
	put(48, "PREMIERE"), put(48 + 32, " DEUXIEME"), put(48 + 64, "FIN");
	n = 48 + 96, file[n] = 1, n += 1 + 64;
	memset(file + n, 255, 256), file[n] = 0, n += 256;
	file[n] = 0, file[n + 1] = 0, n += 2;
	file[n] = 0xFC, file[n + 1] = 64, n += 7;
	file_size = n;
	comment("ULT, texte :", "PREMIERE\r DEUXIEME\rFIN\r");

	/* Un AMF 1.0 : deux voies, une piste, un son dont la boucle va de 8 à 40 */
	memset(file, 0, sizeof file);
	put(0, "AMF\x0A" "ESSAI"), file[36] = 1, file[37] = 1, put16(file + 38, 1), file[40] = 2, file[42] = 1;
	n = 57, put16(file + n, 1), put16(file + n + 2, 0), n += 4;
	file[n] = 1, put32(file + n + 46, 1), put32(file + n + 50, 64), put16(file + n + 54, 8363), file[n + 56] = 64;
	put32(file + n + 57, 8), put32(file + n + 61, 40), n += 65;
	put16(file + n, 1), n += 2;
	file[n] = 3, n += 3; /* trois triplets : instrument, note, fin */
	file[n + 1] = 0x80, file[n + 3] = 0, file[n + 4] = 60, file[n + 5] = 64, memset(file + n + 6, 255, 3), n += 9;
	for(i = 0; i < 64; i++)
		file[n++] = sample(1, i) + 128;
	file_size = n;
	out(2, "AMF 1.0, boucle du son :");
	m = start();
	result(m ? m->samples[0].loopstart * 1000 + m->samples[0].loopend : 0, 8040);
	stop();

	/* Chargement de 60 instruments */
	many(60);
	open_file();
	row("XM de 60 instruments, lectures", reads);
	row("XM de 60 instruments, deplacements dans le fichier", seeks);
	{
		FILE* f = fopen("essai.xm", "wb");
		Mix_Music* music;
		fwrite(file, 1, file_size, f), fclose(f);
		t = CYC();
		music = Mix_LoadMUS("essai.xm");
		t = CYC() - t;
		if(music)
			row("XM de 60 instruments, chargement depuis la carte", t);
		else
			out(2, "XM de 60 instruments : FAUX (refuse)\n");
		remove("essai.xm");
	}

	/* Fichiers abîmés */
	memset(file, 0, sizeof file); /* IT, un motif de 0 ligne */
	put(0, "IMPM"), put16(file + 32, 2), put16(file + 36, 1), put16(file + 38, 1), put16(file + 40, 0x214);
	put16(file + 42, 0x214), file[48] = 128, file[49] = 48, file[50] = 6, file[51] = 125;
	memset(file + 64, 32, 64), memset(file + 128, 64, 64);
	file[193] = 255, put32(file + 194, 208), put32(file + 198, 288), put(208, "IMPS");
	file[288] = 4, file[296] = 0x81, file[297] = 1, file[298] = 60, file_size = 400; /* une note */
	accepted("IT a motif sans ligne :", 1);

	memset(file, 0, sizeof file); /* STX, 300 positions */
	put(20, "!Scream!"), put16(file + 28, 0x100), put16(file + 32, 9), put16(file + 34, 9), put16(file + 36, 16);
	file[43] = 0x60, put16(file + 48, 1), put16(file + 50, 1), put16(file + 52, 300), put(60, "SCRM");
	put16(file + 32, 9), put16(file + 34, 10); /* motifs, puis sons */
	put16(file + 144, 120), put16(file + 160, 200), memset(file + 16 * 16 + 32, 0, 1500), file_size = 4000;
	accepted("STX a 300 positions :", 0);

	memset(file, 0, sizeof file); /* ULT, 100 voies */
	put(0, "MAS_UTrack_V004"), file[48] = 1, n = 49 + 66;
	memset(file + n, 255, 256), file[n] = 0, file[n + 256] = 99, n += 258;
	for(i = 0; i < 100; i++)
		file[n + i] = 7, file[n + 100 + 7 * i] = 0xFC, file[n + 101 + 7 * i] = 64;
	file_size = n + 900;
	accepted("ULT a 100 voies :", 0);

	memset(file, 0, sizeof file); /* OKT, coupé dans son motif */
	put(0, "OKTASONGCMOD"), file[15] = 8, put(24, "SAMP"), file[31] = 32, put(64, "SLEN"), file[71] = 2, file[73] = 1;
	put(74, "PLEN"), file[81] = 2, file[83] = 1, put(84, "PATT"), file[91] = 128, put(220, "PBOD");
	big16(226, 2 + 64 * 16), file[229] = 64, file_size = 500;
	n = loaded();
	out(2, "OKT coupe, refuse 20 fois, octets perdus :");
	for(i = 0; i < 20; i++)
		loaded();
	result(memory() - n, 0);
	n = loaded() * 0 + (open_file() != NULL);
	out(2, "OKT coupe :"), result(n, 0);

	/* DSM : toutes les valeurs d'effets, y compris celles qui n'existent pas ; 54 serait un changement de tempo, à 0 */
	memset(file, 0, sizeof file);
	put(0, "RIFF"), put(8, "DSMFSONG"), put32(file + 16, 192), n = 20;
	put16(file + n + 28, 0x100), put16(file + n + 36, 1), put16(file + n + 38, 1), put16(file + n + 40, 1);
	put16(file + n + 42, 4);
	file[n + 44] = 64, file[n + 45] = 64, file[n + 46] = 1, file[n + 47] = 125, memset(file + n + 64, 255, 128), file[n + 64] = 0;
	n += 192, put(n, "INST"), file[n + 4] = 64, n += 8 + 64;
	put(n, "PATT"), t = n, n += 10;
	for(i = 0; i < 64; i++) {
		int voice;
		for(voice = 0; voice < 4; voice++) {
			int effect = i * 4 + voice + 54 & 255;
			if((effect & 15) == 11 || (effect & 15) == 13) /* ni saut, ni fin de motif */
				effect ^= 8;
			file[n++] = 0x10 | voice, file[n++] = effect, file[n++] = 0;
		}
		n++;
	}
	put32(file + t + 4, n - t - 8), put16(file + t + 8, n - t - 8);
	file_size = n;
	accepted("DSM aux effets inconnus :", 1);

	Mix_CloseAudio();
	SDL_Quit();
	return 0;
}
