/* Déplacements dans un fichier OGG : après chacun, le son doit être celui de la lecture complète à la position annoncée, même après un
 * déplacement brut à la fin du fichier. Compte aussi les lectures sur la carte, et vérifie les débits. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>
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
	return 0;
}
