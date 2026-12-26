/* OGG faits de plusieurs morceaux mis bout à bout, dont deux d'une seule page de son : durée, lecture en continu, sauts et temps écoulé
 * doivent donner le son de t.ogg, d'où viennent les morceaux. À la fin, la même lecture sans pouvoir sauter dans le fichier, puis
 * un fichier abîmé. */
#include "bench.h"
#include "mod_essai.h"
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>
#include <stdio.h>
#include <string.h>

/* Le fichier lu, en mémoire */
static u8 song[45000], made[60000];
static u32 made_size, at;
static size_t rd(void* d, size_t size, size_t n, void* f) {
	n *= size;
	if(n > made_size - at)
		n = made_size - at;
	memcpy(d, made + at, n);
	at += n;
	return n / size;
}
static int seek(void* f, ogg_int64_t o, int from) {
	at = o + (from == SEEK_SET ? 0 : from == SEEK_CUR ? at : made_size);
	return 0;
}
static int no_seek(void* f, ogg_int64_t o, int from) { return -1; }
static int close(void* f) { return 0; }
static long tell(void* f) { return at; }
static int start(OggVorbis_File* vf, int can_seek) {
	ov_callbacks c = { rd, seek, close, tell };
	if(!can_seek)
		c.seek_func = no_seek;
	at = 0;
	return ov_open_callbacks(made, vf, NULL, 0, c);
}

static u32 page_length(const u8* p) {
	u32 n = 27 + p[26], i;
	for(i = 0; i < p[26]; i++)
		n += p[27 + i];
	return n;
}
static void set32(u8* p, u32 v) {
	int i;
	for(i = 0; i < 4; i++, v >>= 8)
		p[i] = v;
}
/* Un morceau : les premières pages de son de t.ogg, moins cut échantillons à la fin */
static void add_piece(int sound_pages, u32 serial, u32 cut) {
	const u8* s = song;
	int i;
	for(i = 0; i < 2 + sound_pages; i++) {
		u8* p = made + made_size;
		u32 n = page_length(s), c = 0, k, b;
		memcpy(p, s, n);
		s += n;
		made_size += n;
		if(i == 1 + sound_pages) {
			p[5] |= 4;
			set32(p + 6, (p[6] | p[7] << 8 | p[8] << 16 | p[9] << 24) - cut);
		}
		set32(p + 14, serial);
		set32(p + 22, 0);
		for(k = 0; k < n; k++)
			for(c ^= p[k] << 24, b = 0; b < 8; b++)
				c = c << 1 ^ (c >> 31 ? 0x04C11DB7 : 0);
		set32(p + 22, c);
	}
}

#define PAGE1 11712
#define PAGE2 23744
#define CUT 500
static u32 ref[PAGE2], buffer[PAGE2 * 2];
static const u32 first[4] = { 0, PAGE1 - CUT, PAGE1 - CUT + PAGE2 - CUT, 2 * (PAGE1 - CUT) + PAGE2 - CUT };
/* Lit n échantillons : nombre de ceux qui sont justes, à partir de la position p */
static u32 good(OggVorbis_File* vf, u32 p, u32 n) {
	u32 done = 0, k;
	int stream;
	while(done < n) {
		int got = ov_read(vf, (char*)(buffer + done), (n - done) * 4, &stream);
		if(got <= 0)
			break;
		done += got / 4;
	}
	for(k = 0; k < done && p + k < first[3]; k++)
		if(buffer[k] != ref[p + k - first[(p + k >= first[1]) + (p + k >= first[2])]])
			break;
	return k;
}
static u32 time_of(u32 p) {
	int k = (p >= first[1]) + (p >= first[2]);
	return (k > 0 ? first[1] * 1000 / 44100 : 0) + (k > 1 ? (first[2] - first[1]) * 1000 / 44100 : 0) + (p - first[k]) * 1000 / 44100;
}

static void result(const char* name, u32 got, u32 want) {
	out(2, name);
	if(got == want)
		out(2, "  ok\n");
	else
		out(2, "  FAUX (obtenu "), outu(2, got, 0), out(2, ", attendu "), outu(2, want, 0), out(2, ")\n");
}

int main(void) {
	OggVorbis_File vf;
	FILE* f = fopen("t.ogg", "rb");
	u32 i, k, p, t, all, wrong;
	int stream;
	if(!f || fread(song, 1, sizeof song, f) < 30000) {
		out(2, "t.ogg manque\n");
		return 1;
	}
	fclose(f);
	/* Le son attendu */
	add_piece(2, 1, 0);
	start(&vf, 1);
	for(k = 0; k < PAGE2 && (i = ov_read(&vf, (char*)(ref + k), (PAGE2 - k) * 4, &stream)) > 0; k += i / 4)
		;
	ov_clear(&vf);
	result("Son de depart", k, PAGE2);

	/* Une page de son, seule */
	made_size = 0;
	add_piece(1, 2, CUT);
	start(&vf, 1);
	result("Une seule page de son : duree annoncee", ov_pcm_total(&vf, -1), first[1]);
	for(all = 0; (i = ov_read(&vf, (char*)buffer, sizeof buffer, &stream)) > 0; all += i / 4)
		;
	result("Une seule page de son : duree lue", all, first[1]);
	ov_clear(&vf);

	/* Trois morceaux */
	made_size = 0;
	add_piece(1, 3, CUT);
	add_piece(2, 4, CUT);
	add_piece(1, 5, CUT);
	start(&vf, 1);
	result("Trois morceaux : nombre", ov_streams(&vf), 3);
	result("Trois morceaux : duree annoncee", ov_pcm_total(&vf, -1), first[3]);
	result("Trois morceaux : lecture en continu", good(&vf, 0, sizeof buffer / 4), first[3]);
	result("Trois morceaux : ov_time_tell() a la fin", ov_time_tell(&vf), time_of(first[2]) + first[1] * 1000 / 44100);
	for(i = wrong = t = 0; i < 20; i++) {
		p = rnd() % (first[3] - 300);
		ov_pcm_seek(&vf, p);
		t += (u32)ov_time_tell(&vf) - time_of(p) + 1 > 2;
		wrong += ov_pcm_tell(&vf) != p || good(&vf, p, 300) != 300;
	}
	result("Trois morceaux : ov_pcm_seek(), sauts faux", wrong, 0);
	result("Trois morceaux : ov_time_tell(), temps faux", t, 0);
	for(i = wrong = 0; i < 20; i++) {
		p = rnd() % (first[3] - 300);
		wrong += ov_pcm_seek_page(&vf, p) != 0 || (p = ov_pcm_tell(&vf)) > first[3] || good(&vf, p, 300) != 300;
	}
	result("Trois morceaux : ov_pcm_seek_page(), sauts faux", wrong, 0);
	for(i = wrong = 0; i < 20; i++) {
		p = rnd() % made_size;
		wrong += ov_raw_seek(&vf, p) != 0 || (p = ov_pcm_tell(&vf)) > first[3] || good(&vf, p, 300) != (first[3] - p < 300 ? first[3] - p : 300);
	}
	result("Trois morceaux : ov_raw_seek(), sauts faux", wrong, 0);
	ov_clear(&vf);

	/* Accès à l'adresse 0 au début du deuxième morceau avant la correction */
	start(&vf, 0);
	result("Trois morceaux, fichier sans ov_*_seek() : lecture en continu", good(&vf, 0, sizeof buffer / 4), first[3]);
	ov_clear(&vf);

	/* La mémoire des morceaux déjà trouvés était perdue */
	made_size = 0;
	add_piece(1, 3, CUT);
	add_piece(2, 4, CUT);
	i = made_size;
	add_piece(1, 5, CUT);
	made[i + page_length(made + i) + 100] ^= 1;
	k = memory();
	result("Trois morceaux, en-tete du dernier abime : refuse", start(&vf, 1) != 0, 1);
	result("Trois morceaux, en-tete du dernier abime : memoire perdue", memory() - k, 0);
	return 0;
}
