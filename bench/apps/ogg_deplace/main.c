/* Déplacements dans un fichier OGG : après chacun, le son doit être celui de la lecture complète à la position annoncée, même après un
 * déplacement brut à la fin du fichier. Compte aussi les lectures sur la carte, et vérifie les débits. Puis les autres façons d'ouvrir
 * un fichier : en mémoire, ou en deux fois avec ov_test(), et ce que le fichier dit de lui-même. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>
#include <tremor/ivorbisbuffer.h>
#include <SDL/SDL.h>

/* Le fichier lu, en mémoire */
static u8 song[45000];
static u32 size, at, reads, bytes, seeks;
static size_t rd(void* d, size_t s, size_t n, void* f) {
	n *= s;
	if(n > size - at)
		n = size - at;
	memcpy(d, song + at, n);
	at += n;
	reads++;
	bytes += n;
	return n / s;
}
static int seek(void* f, ogg_int64_t o, int from) {
	at = o + (from == SEEK_SET ? 0 : from == SEEK_CUR ? at : size);
	seeks++;
	return 0;
}
static int close(void* f) { return 0; }
static long tell(void* f) { return at; }
static void result(const char* name, u32 got, u32 want) {
	out(2, name);
	if(got == want)
		out(2, "  ok\n");
	else
		out(2, "  FAUX (obtenu "), outu(2, got, 0), out(2, ", attendu "), outu(2, want, 0), out(2, ")\n");
}

static u32 ref[90000], buffer[1024];
static int total, duration;
/* Lit "blocks" fois : le son est-il celui de la position annoncée ? */
static int good(OggVorbis_File* vf, int blocks) {
	int stream;
	while(blocks--) {
		int p = ov_pcm_tell(vf), got = ov_read(vf, (char*)buffer, sizeof buffer, &stream);
		if(p < 0 || p > total || got < 0 || (got == 0) != (p == total) || memcmp(buffer, ref + p, got))
			return 0;
	}
	return 1;
}
static const char* const kind[] = { "ov_pcm_seek()", "ov_pcm_seek_page()", "ov_time_seek()", "ov_time_seek_page()", "ov_raw_seek()" };
static int jump(OggVorbis_File* vf, int k, int p) { /* vers l'échantillon p, ou à peu près */
	switch(k) {
	case 0: return ov_pcm_seek(vf, p) || ov_pcm_tell(vf) != p;
	case 1: return ov_pcm_seek_page(vf, p) || ov_pcm_tell(vf) > p;
	case 2: return ov_time_seek(vf, (long long)p * duration / total);
	case 3: return ov_time_seek_page(vf, (long long)p * duration / total);
	}
	return ov_raw_seek(vf, (long long)p * size / total);
}
static void counts(const char* name, u32 n) {
	out(2, name);
	out(2, " : "), outu(2, reads / n, 0), out(2, " lectures, "), outu(2, bytes / n, 0), out(2, " octets, ");
	outu(2, seeks * 10 / n, 0), out(2, " deplacements du fichier pour dix\n");
}

/* Le son complet d'un fichier qui vient d'être ouvert est-il celui de la première lecture ? */
static int same(OggVorbis_File* vf) {
	int n, stream, k = 0;
	while((n = ov_read(vf, (char*)buffer, sizeof buffer, &stream)) > 0) {
		if(k + n / 4 > total || memcmp(buffer, ref + k, n)) return 0;
		if((k += n / 4) % 8 == 0) SDL_Delay(1);
	}
	return n == 0 && k == total;
}
static void others(ov_callbacks c) {
	OggVorbis_File vf, second;
	vorbis_comment* text;
	FILE* f;
	char* copy = malloc(size);
	int i, k;
	memcpy(copy, song, size);
	result("ov_open_buffer()", ov_open_buffer(&vf, copy, size), 0);
	result("  son", same(&vf), 1);
	result("  ov_pcm_seek(), puis son", ov_pcm_seek(&vf, 30000) == 0 && good(&vf, 4), 1);
	result("  ov_seekable()", ov_seekable(&vf) != 0, 1);
	result("  ov_raw_total() : pas plus que le fichier", ov_raw_total(&vf, -1) > size / 2 && ov_raw_total(&vf, -1) <= size, 1);
	result("  ov_raw_seek(), puis ov_raw_tell()", ov_raw_seek(&vf, 15000) == 0 && ov_raw_tell(&vf) >= 15000 && ov_raw_tell(&vf) <= size, 1);
	memcpy(&k, song + 14, 4);
	result("  ov_serialnumber()", ov_serialnumber(&vf, -1), k);
	/* Un autre fichier en mémoire, pendant que le premier est lu : ici les deux tiers du même */
	ov_pcm_seek(&vf, 10000);
	result("ov_open_buffer() d'un deuxieme fichier", ov_open_buffer(&second, copy, size * 2 / 3), 0);
	for(i = k = 0; i < 60; i++) {
		k += good(&vf, 1) + good(&second, 1);
		if(i % 8 == 0) SDL_Delay(1);
	}
	result("  les deux sons, tour a tour", k, 120);
	ov_clear(&second);
	result("  le premier, apres la fermeture du deuxieme", good(&vf, 4) && ov_pcm_seek(&vf, 60000) == 0 && good(&vf, 4), 1);
	ov_clear(&vf);
	SDL_Delay(1);

	f = fopen("t.ogg", "rb");
	result("ov_test()", ov_test(f, &vf, NULL, 0), 0);
	result("ov_test_open()", ov_test_open(&vf), 0);
	result("  son", same(&vf), 1);
	text = ov_comment(&vf, -1);
	/* Les textes sont ceux de la deuxième partie du fichier, après « \3vorbis » : la longueur et le nom du programme, leur nombre, puis
	 * chaque longueur et son texte */
	for(i = 0; memcmp(song + i, "\3vorbis", 7); i++) {}
	memcpy(&k, song + i + 7, 4);
	result("  vendor", text && k == (int)strlen(text->vendor) && memcmp(text->vendor, song + i + 11, k) == 0, 1);
	i += 11 + k;
	memcpy(&k, song + i, 4);
	result("  nombre de textes", text ? text->comments : -1, k);
	for(k = 0, i += 4; text && k < text->comments; k++) {
		int length;
		char name[50];
		memcpy(&length, song + i, 4);
		i += 4;
		result("  texte", text->comment_lengths[k] == length && memcmp(text->user_comments[k], song + i, length) == 0, 1);
		if(length < 40) {
			memcpy(name, song + i, length);
			name[length] = 0;
			*strchr(name, '=') = 0;
			name[0] ^= 32; /* majuscule ou minuscule : le même */
			result("  vorbis_comment_query()", strcmp(vorbis_comment_query(text, name, 0), name + strlen(name) + 1), 0);
			result("  vorbis_comment_query_count()", vorbis_comment_query_count(text, name), 1);
		}
		i += length;
	}
	result("  vorbis_comment_query() d'un texte absent", vorbis_comment_query(text, "ABSENT", 0) == NULL, 1);
	ov_clear(&vf);

	/* Un fichier qui n'est pas un OGG */
	copy[1] = 'X';
	at = 0;
	memcpy(song, copy, 60);
	result("ov_test_callbacks() d'un autre fichier", ov_test_callbacks(song, &vf, NULL, 0, c), OV_ENOTVORBIS);
	result("ov_open_buffer() d'un autre fichier", ov_open_buffer(&vf, copy, 60) < 0, 1);
	free(copy);
}

int main(void) {
	ov_callbacks c = { rd, seek, close, tell };
	OggVorbis_File vf;
	FILE* f = fopen("t.ogg", "rb");
	int stream, i, k, n, before, wrong[5] = { 0 }, after = 0;
	u32 bits, time;
	if(!f || (size = fread(song, 1, sizeof song, f)) < 30000) {
		out(2, "t.ogg manque\n");
		return 1;
	}
	fclose(f);
	if(ov_open_callbacks(song, &vf, NULL, 0, c))
		return 1;
	counts("Ouverture", 1);
	total = ov_pcm_total(&vf, -1);
	duration = ov_time_total(&vf, -1);
	for(k = 0; k < total && (n = ov_read(&vf, (char*)(ref + k), 4096, &stream)) > 0; k += n / 4)
		;
	result("Echantillons lus", k, total);
	SDL_Delay(10);

	/* Un débit était un multiple de la fréquence du son */
	ov_pcm_seek(&vf, 20000);
	ov_bitrate_instant(&vf);
	for(k = n = 0; k < 11025 * 4; k += n)
		n = ov_read(&vf, (char*)buffer, sizeof buffer, &stream);
	bits = ov_bitrate_instant(&vf);
	out(2, "Debit d'un quart de seconde : "), outu(2, bits, 0), out(2, " bits par seconde, moyenne "), outu(2, ov_bitrate(&vf, -1), 0), out(2, "\n");
	result("Debit : il n'est pas arrondi", bits > 80000 && bits < 200000 && bits % 44100 != 0, 1);

	/* Une musique qui recommence */
	reads = bytes = seeks = 0;
	time = CYC();
	result("Retour au debut", ov_time_seek(&vf, 0), 0);
	row("retour au debut", CYC() - time);
	counts("Retour au debut", 1);
	result("Retour au debut : son", good(&vf, 4), 1);
	SDL_Delay(10);

	/* Au hasard, chaque sorte après chaque autre */
	reads = bytes = seeks = 0;
	for(before = 0; before < 5; before++)
		for(k = 0; k < 5; k++)
			for(i = 0; i < 2; i++) {
				jump(&vf, before, i ? total : rnd() % total); /* au milieu, puis à la fin */
				n = rnd() % total;
				if(jump(&vf, k, n) || !good(&vf, 2))
					wrong[k]++, after = before;
				SDL_Delay(10);
			}
	for(k = 0; k < 5; k++)
		result(kind[k], wrong[k], 0);
	if(after)
		out(2, "Derniere erreur apres "), out(2, kind[after]), out(2, "\n");
	reads = bytes = seeks = 0;
	for(time = i = 0; i < 20; i++) {
		n = rnd() % total;
		time -= CYC();
		ov_pcm_seek(&vf, n);
		time += CYC();
		SDL_Delay(10);
	}
	counts("Un deplacement au hasard", 20);
	row("un deplacement au hasard", time / 20);
	ov_clear(&vf);
	others(c);
	return 0;
}
