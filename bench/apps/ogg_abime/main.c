/* Fichiers OGG abîmés : octets changés ou perdus, fichier coupé. Les pages intactes doivent se jouer, le reste être sauté sans
 * planter. À la fin, une page d'en-tête perdue : ov_open_callbacks() doit rendre une erreur, puis des en-têtes abîmés. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>

/* Le fichier lu, en mémoire */
static u8 song[45000], made[45000];
static u32 song_size, made_size, at;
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
static int close(void* f) { return 0; }
static long tell(void* f) { return at; }
static int start(OggVorbis_File* vf) {
	ov_callbacks c = { rd, seek, close, tell };
	at = 0;
	return ov_open_callbacks(made, vf, NULL, 0, c);
}

/* Lit tout : nombre d'échantillons, et somme de contrôle des 11712 premiers (la première page de son) */
static u32 buffer[11712], start_crc;
static u32 play(OggVorbis_File* vf) {
	u32 n = 0, k, errors = 0;
	int stream, got;
	while((got = ov_read(vf, (char*)(n < 11712 ? buffer + n : buffer), n < 11712 ? (11712 - n) * 4 : 4096, &stream)) != 0 && errors < 100) {
		if(got < 0) {
			errors++;
			continue;
		}
		n += got / 4;
		if(n == 11712)
			start_crc = crc(buffer, sizeof buffer);
	}
	return n;
}
/* Refait la somme de contrôle de chaque page : la page abîmée est alors décodée */
static void sign(void) {
	u32 p, k, i, size;
	for(p = 0; p + 27 < made_size; p += size) {
		u32 sum = 0;
		for(size = 27 + made[p + 26], i = 0; i < made[p + 26]; i++)
			size += made[p + 27 + i];
		memset(made + p + 22, 0, 4);
		for(i = 0; i < size && p + i < made_size; i++)
			for(sum ^= made[p + i] << 24, k = 0; k < 8; k++)
				sum = sum << 1 ^ ((int)sum >> 31 & 0x04c11db7);
		for(i = 0; i < 4; i++)
			made[p + 22 + i] = sum >> 8 * i;
	}
}
/* Un fichier muet de deux paquets, dont la courbe a 8 points par partie (63 au plus en tout) */
static u32 bits, page_no;
static void put(u32 v, int n) {
	for(; n--; v >>= 1, bits++) {
		if(!(bits & 7))
			made[bits >> 3] = 0;
		made[bits >> 3] |= (v & 1) << (bits & 7);
	}
}
static void begin(int type) { /* place pour l'en-tête d'une page de moins de 510 octets */
	bits = (made_size + 27 + 2) * 8;
	if(type)
		put(type, 8), put(0x62726f76, 32), put(0x7369, 16); /* « vorbis » */
}
static void end(int flags, u32 position) {
	u8* p = made + made_size;
	u32 n = (bits + 7) / 8 - made_size - 29;
	memset(p, 0, 27);
	memcpy(p, "OggS", 4);
	p[5] = flags;
	p[6] = position;
	p[18] = page_no++;
	p[26] = 2;
	p[27] = n < 255 ? n : 255;
	p[28] = n - p[27];
	if(n < 255) { /* un seul nombre pour la taille */
		p[26] = 1;
		memmove(p + 28, p + 29, n);
		n--;
	}
	made_size += 29 + n;
}
static void silent(u32 parts) {
	u32 i;
	made_size = page_no = 0;
	begin(1), put(0, 32), put(1, 8), put(22050, 32), put(0, 32), put(0, 32), put(0, 32), put(0x88, 8), put(1, 1), end(2, 0);
	begin(3), put(0, 32), put(0, 32), put(1, 1), end(0, 0);
	begin(5), put(0, 8), put(0x564342, 24), put(1, 16), put(2, 24), put(0, 2), put(0, 10), put(0, 4); /* un dictionnaire de deux mots */
	put(0, 6), put(0, 16), put(0, 6), put(1, 16), put(parts, 5);
	for(i = 0; i < parts; i++)
		put(0, 4);
	put(7, 3), put(0, 2), put(0, 8), put(0, 2), put(9, 4);
	for(i = 0; i < parts * 8; i++)
		put(i + 1, 9);
	put(0, 6), put(0, 16), put(0, 24), put(0, 24), put(0, 24), put(0, 6), put(0, 8), put(0, 4); /* aucun reste */
	put(0, 6), put(0, 16), put(0, 4), put(0, 24), put(0, 6), put(0, 33), put(0, 8), put(1, 1), end(0, 0);
	begin(0), put(0, 8), end(0, 0);
	begin(0), put(0, 8), end(4, 128);
	sign();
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
	u32 pages[12], n = 0, i, k, p, whole, whole_crc, opened;
	if(!f || (song_size = fread(song, 1, sizeof song, f)) < 30000) {
		out(2, "t.ogg manque\n");
		return 1;
	}
	fclose(f);
	for(p = 0; p < song_size && n < 12; n++) {
		pages[n] = p;
		for(k = 27 + song[p + 26], i = 0; i < song[p + 26]; i++)
			k += song[p + 27 + i];
		p += k;
	}
	memcpy(made, song, made_size = song_size);
	start(&vf);
	whole = play(&vf);
	whole_crc = start_crc;
	ov_clear(&vf);

	/* Deux pages de son abîmées. Le bloc qui suit un trou manque aussi. */
	made[pages[4] + 1000] ^= 4;
	made[pages[6] + 30] ^= 1;
	start(&vf);
	k = play(&vf);
	result("Deux pages de son abimees : le reste se joue", k > whole * 6 / 9 && k < whole * 8 / 9, 1);
	result("Deux pages de son abimees : debut intact", start_crc, whole_crc);
	ov_clear(&vf);

	/* 700 octets sans rapport entre deux pages */
	memcpy(made, song, pages[5]);
	for(i = 0; i < 700; i++)
		made[pages[5] + i] = rnd() >> 8;
	memcpy(made + pages[5] + 700, song + pages[5], song_size - pages[5]);
	made_size = song_size + 700;
	start(&vf);
	result("Octets sans rapport entre deux pages : tout se joue", play(&vf), whole);
	ov_clear(&vf);

	/* Fichier coupé au milieu d'une page */
	memcpy(made, song, made_size = pages[3] + 2000);
	start(&vf);
	result("Fichier coupe : la page entiere se joue", play(&vf), 11712);
	ov_clear(&vf);

	/* Au hasard, après les en-têtes */
	for(k = opened = 0; k < 20; k++) {
		memcpy(made, song, made_size = song_size);
		for(i = 1 + rnd() % 12; i; i--) {
			p = pages[2] + rnd() % (song_size - pages[2]);
			made[p] = rnd() >> 8;
		}
		if(start(&vf))
			continue;
		opened++;
		for(i = 0; i < 3; i++) {
			ov_pcm_seek(&vf, rnd() % whole);
			ov_read(&vf, (char*)buffer, 4096, (int*)&p);
			ov_raw_seek(&vf, rnd() % made_size);
			ov_read(&vf, (char*)buffer, 4096, (int*)&p);
		}
		ov_clear(&vf);
	}
	result("Octets changes au hasard : fichiers ouverts, lus et fermes", opened, 20);

	/* Accès à l'adresse 0 avant la correction */
	memcpy(made, song, made_size = song_size);
	for(p = pages[2] + 27, k = 0; k < 2; p = pages[8] + 27 + 8, k++) {
		made[p + 1] += made[p]; /* Les tailles des paquets */
		made[p] = 0;
	}
	sign();
	start(&vf);
	result("Paquets vides : le reste se joue", play(&vf) > whole * 8 / 9, 1);
	ov_clear(&vf);

	/* Division par zéro avant la correction */
	memcpy(made, song, made_size = song_size);
	for(k = 2; k < n; k++)
		memset(made + pages[k] + 6, 0, 8);
	sign();
	start(&vf);
	result("Fichier d'une duree nulle : ov_pcm_seek() reussit", ov_pcm_seek(&vf, 0), 0);
	result("Fichier d'une duree nulle : pas de debit", ov_bitrate(&vf, -1), OV_FALSE);
	ov_clear(&vf);

	/* Au hasard, avec des sommes de contrôle justes */
	for(k = opened = 0; k < 8; k++) {
		memcpy(made, song, made_size = song_size);
		for(i = 1 + rnd() % 8; i; i--)
			made[pages[2] + 40 + rnd() % (song_size - pages[2] - 40)] = rnd() >> 8;
		sign();
		if(start(&vf))
			continue;
		opened++;
		play(&vf);
		ov_pcm_seek(&vf, rnd() % whole);
		ov_read(&vf, (char*)buffer, 4096, (int*)&p);
		ov_clear(&vf);
	}
	result("Paquets changes au hasard : fichiers ouverts, lus et fermes", opened, 8);

	/* Accès à l'adresse 0 avant la correction */
	memcpy(made, song, pages[1]);
	memcpy(made + pages[1], song + pages[2], song_size - pages[2]);
	made_size = song_size - pages[2] + pages[1];
	result("Page d'en-tete perdue : ov_open_callbacks() rend OV_EBADHEADER", start(&vf) == OV_EBADHEADER, 1);

	/* Divisions par zéro, tailles énormes et écritures hors des tables avant la correction */
	for(k = opened = 0; k < 40; k++) {
		memcpy(made, song, made_size = song_size);
		for(i = 1 + rnd() % 4; i; i--) {
			p = 28 + rnd() % (pages[2] - 28);
			made[p] = rnd() & 1 ? rnd() >> 8 : rnd() & 1 ? 0 : 255;
		}
		sign();
		if(start(&vf))
			continue;
		opened++;
		for(i = 0; i < 4; i++)
			ov_read(&vf, (char*)buffer, 4096, (int*)&p);
		ov_clear(&vf);
	}
	result("En-tetes changes au hasard : ouverts ou refuses, sans planter", opened > 5 && opened < 35, 1);

	/* Trop de points dans une courbe : écritures dans la mémoire des autres avant la correction */
	silent(7);
	i = start(&vf);
	result("Courbe de 56 points : lue", i == 0 && play(&vf) == 64, 1); /* une seule voie */
	if(!i)
		ov_clear(&vf);
	for(k = 8, i = 0; k < 32; k++) {
		silent(k);
		if(start(&vf) == OV_EBADHEADER)
			i++;
		else
			ov_clear(&vf);
	}
	result("Courbes de 64 a 248 points : refusees", i, 24);
	return 0;
}
