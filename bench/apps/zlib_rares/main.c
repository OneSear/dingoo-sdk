/* Les fonctions de zlib que peu de programmes appellent : en-tête de fichier .gz avec des champs plus longs que la place donnée
 * (CVE-2022-37434), dictionnaire, copie d'un flux en cours de route, reprise après des données abîmées, bits ajoutés au début, sommes
 * de contrôle réunies, tailles annoncées, et mémoire refusée à chaque demande. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define N 30000
static u8 plain[N], packed[N + 2000], other[N + 2000], back[N + 64];

static void check(const char* what, long got, long wanted) {
	char t[200];
	if(got == wanted)
		sprintf(t, "%s : ok\n", what);
	else
		sprintf(t, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, t);
}

/* Mémoire de zlib : comptée, et refusée à partir de la demande n° refuse */
static int asked, refuse, taken;
static voidpf get(voidpf opaque, uInt n, uInt size) {
	if(++asked == refuse)
		return Z_NULL;
	taken++;
	return malloc(n * size);
}
static void give(voidpf opaque, voidpf p) {
	taken--;
	free(p);
}
static void prepare(z_stream* z) {
	memset(z, 0, sizeof *z);
	z->zalloc = get;
	z->zfree = give;
}

/* Compresse tout. bits : 15 pour zlib, 31 pour gzip, -15 sans en-tête. */
static u32 pack(u8* to, int bits, int level, const u8* dictionary, int length, gz_header* head) {
	z_stream z;
	prepare(&z);
	if(deflateInit2(&z, level, Z_DEFLATED, bits, 8, Z_DEFAULT_STRATEGY) != Z_OK)
		return 0;
	if(dictionary && deflateSetDictionary(&z, dictionary, length) != Z_OK)
		return 0;
	if(head && deflateSetHeader(&z, head) != Z_OK)
		return 0;
	z.next_in = plain;
	z.avail_in = N;
	z.next_out = to;
	z.avail_out = N + 2000;
	if(deflate(&z, Z_FINISH) != Z_STREAM_END)
		return 0;
	deflateEnd(&z);
	return z.total_out;
}

static void headers(void) {
	static u8 extra[200], room[64 + 16];
	char name[16], comment[40];
	gz_header h, r;
	z_stream z;
	int step, bad = 0, wrong = 0, i, e;
	u32 size;
	memset(&h, 0, sizeof h);
	for(i = 0; i < 200; i++)
		extra[i] = i;
	h.extra = extra;
	h.extra_len = 200;
	h.name = (Bytef*)"un_nom_de_fichier_long.txt";
	h.comment = (Bytef*)"commentaire";
	h.time = 0x12345678;
	h.hcrc = 1;
	h.os = 3;
	size = pack(packed, 31, 6, NULL, 0, &h);
	check("fichier .gz avec tous ses champs", size > 300, 1);
	/* 200 octets de champ « extra » pour 64 places, en morceaux de 1 à 40 octets, puis d'un seul coup */
	for(step = 1; step <= 41; step++) {
		prepare(&z);
		inflateInit2(&z, 31);
		memset(&r, 0, sizeof r);
		memset(room, 0x5A, sizeof room);
		memset(name, 0x5A, sizeof name);
		memset(comment, 0x5A, sizeof comment);
		r.extra = room;
		r.extra_max = 64;
		r.name = (Bytef*)name;
		r.name_max = 10;
		r.comment = (Bytef*)comment;
		r.comm_max = 30;
		wrong += inflateGetHeader(&z, &r) != Z_OK;
		z.next_in = packed;
		z.next_out = back;
		z.avail_out = N;
		do {
			z.avail_in = step == 41 ? size - z.total_in : size - z.total_in < step ? size - z.total_in : step;
			e = inflate(&z, Z_NO_FLUSH);
		} while(e == Z_OK && z.total_in < size);
		inflateEnd(&z);
		for(i = 0; i < 16; i++)
			bad += room[64 + i] != 0x5A;
		wrong += e != Z_STREAM_END || memcmp(back, plain, N) || memcmp(room, extra, 64) || r.extra_len != 200 || r.done != 1 || r.time != 0x12345678 || r.os != 3
		         || r.hcrc != 1 || memcmp(name, "un_nom_de_", 10) || name[10] != 0x5A || strcmp(comment, "commentaire");
	}
	check("inflateGetHeader(), 41 decoupages : octets ecrits apres la place", bad, 0);
	check("  champs, et donnees", wrong, 0);
	/* Fichier qui n'est pas un .gz */
	pack(packed, 15, 6, NULL, 0, NULL);
	prepare(&z);
	inflateInit2(&z, 47);
	memset(&r, 0, sizeof r);
	inflateGetHeader(&z, &r);
	z.next_in = packed;
	z.avail_in = 100;
	z.next_out = back;
	z.avail_out = N;
	inflate(&z, Z_NO_FLUSH);
	check("inflateGetHeader() d'un flux zlib : done", r.done, -1);
	inflateEnd(&z);
}

static void dictionaries(void) {
	z_stream z;
	u32 with, without, size;
	int e;
	without = pack(packed, 15, 9, NULL, 0, NULL);
	with = pack(other, 15, 9, plain + 1000, 3000, NULL);
	check("deflateSetDictionary() : plus court", with < without, 1);
	prepare(&z);
	inflateInit(&z);
	z.next_in = other;
	z.avail_in = with;
	z.next_out = back;
	z.avail_out = N;
	check("inflate() sans le dictionnaire", inflate(&z, Z_FINISH), Z_NEED_DICT);
	check("  sa somme", z.adler == adler32(adler32(0, NULL, 0), plain + 1000, 3000), 1);
	check("inflateSetDictionary(), mauvais dictionnaire", inflateSetDictionary(&z, plain, 3000), Z_DATA_ERROR);
	check("inflateSetDictionary()", inflateSetDictionary(&z, plain + 1000, 3000), Z_OK);
	e = inflate(&z, Z_FINISH);
	check("  donnees", e == Z_STREAM_END && z.total_out == N && !memcmp(back, plain, N), 1);
	inflateEnd(&z);
	/* Sans en-tête : le dictionnaire se donne avant de commencer */
	size = pack(other, -15, 9, plain + 1000, 3000, NULL);
	prepare(&z);
	inflateInit2(&z, -15);
	check("inflateSetDictionary() sans en-tete", inflateSetDictionary(&z, plain + 1000, 3000), Z_OK);
	z.next_in = other;
	z.avail_in = size;
	z.next_out = back;
	z.avail_out = N;
	memset(back, 0, N);
	e = inflate(&z, Z_FINISH);
	check("  donnees", e == Z_STREAM_END && z.total_out == N && !memcmp(back, plain, N), 1);
	inflateEnd(&z);
}

/* Un flux copié en cours de route : l'original et la copie doivent finir pareil */
static void copies(void) {
	z_stream z, c;
	int at, bad = 0, e, f;
	u32 size = 0;
	for(at = 1; at < N; at += 2999) {
		prepare(&z);
		deflateInit(&z, 6);
		z.next_in = plain;
		z.avail_in = at;
		z.next_out = packed;
		z.avail_out = N + 2000;
		deflate(&z, Z_NO_FLUSH);
		bad += deflateCopy(&c, &z) != Z_OK;
		memcpy(other, packed, z.total_out);
		c.next_out = other + c.total_out;
		z.avail_in = c.avail_in = N - at;
		e = deflate(&z, Z_FINISH);
		deflateEnd(&z);
		c.next_in = plain + at;
		f = deflate(&c, Z_FINISH);
		deflateEnd(&c);
		bad += e != Z_STREAM_END || f != Z_STREAM_END || z.total_out != c.total_out || memcmp(packed, other, z.total_out);
		size = z.total_out;
	}
	check("deflateCopy(), 11 endroits : flux differents", bad, 0);
	for(at = 1, bad = 0; at < size; at += size / 11) {
		prepare(&z);
		inflateInit(&z);
		z.next_in = packed;
		z.avail_in = at;
		z.next_out = back;
		z.avail_out = N;
		memset(back, 0, N);
		inflate(&z, Z_NO_FLUSH);
		bad += inflateCopy(&c, &z) != Z_OK;
		z.avail_in = c.avail_in = size - at;
		e = inflate(&z, Z_FINISH);
		inflateEnd(&z);
		bad += e != Z_STREAM_END || memcmp(back, plain, N);
		memset(back + c.total_out, 0, N - c.total_out);
		f = inflate(&c, Z_FINISH);
		inflateEnd(&c);
		bad += f != Z_STREAM_END || memcmp(back, plain, N);
	}
	check("inflateCopy(), 11 endroits : donnees fausses", bad, 0);
}

/* Quatre parties séparées par Z_FULL_FLUSH, la deuxième abîmée : la suite doit être retrouvée, quelle que soit la façon de couper */
static void repair(void) {
	u32 at[5], size, step;
	int k, e, bad = 0;
	z_stream z;
	prepare(&z);
	deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
	z.next_in = plain;
	z.next_out = packed;
	z.avail_out = N + 2000;
	for(k = 0; k < 4; k++) {
		at[k] = z.total_out;
		z.avail_in = N / 4;
		deflate(&z, k < 3 ? Z_FULL_FLUSH : Z_FINISH);
	}
	size = z.total_out;
	deflateEnd(&z);
	memset(packed + at[1] + 20, 0xFF, at[2] - at[1] - 60);
	for(step = 1; step <= 12; step++) {
		u32 left = size;
		prepare(&z);
		inflateInit2(&z, -15);
		z.next_in = packed;
		z.next_out = back;
		z.avail_out = N;
		e = Z_OK;
		while(e == Z_OK && left) { /* jusqu'à l'erreur */
			u32 n = step == 12 || step > left ? left : step;
			z.avail_in = n;
			e = inflate(&z, Z_NO_FLUSH);
			left -= n - z.avail_in;
		}
		bad += e != Z_DATA_ERROR;
		do { /* jusqu'à la marque suivante */
			u32 n = step == 12 || step > left ? left : step;
			z.avail_in = n;
			e = inflateSync(&z);
			left -= n - z.avail_in;
		} while(e == Z_DATA_ERROR && left);
		bad += e != Z_OK;
		z.next_out = back;
		z.avail_out = N;
		z.avail_in = left;
		e = inflate(&z, Z_FINISH);
		bad += e != Z_STREAM_END || z.avail_out != N / 2 || memcmp(back, plain + N / 2, N / 2);
		inflateEnd(&z);
	}
	check("inflateSync() apres des donnees abimees, 12 decoupages : erreurs", bad, 0);

	/* La marque est déjà dans les bits que inflate() a lus d'avance : ils sont donnés par inflatePrime() */
	bad = 0;
	for(k = 0; k < 8; k++) {
		prepare(&z);
		inflateInit2(&z, -15);
		inflatePrime(&z, k, 0x55 & ((1 << k) - 1));
		inflatePrime(&z, 16, 0x0000);
		z.next_in = packed + at[2] - 2; /* ff ff */
		z.avail_in = 2;
		bad += inflateSync(&z) != Z_OK;
		inflateEnd(&z);
	}
	check("inflateSync(), debut de la marque deja lu avec 0 a 7 bits de reste : erreurs", bad, 0);
	bad = 0;
	prepare(&z);
	inflateInit2(&z, -15);
	z.next_in = packed + at[3];
	z.next_out = back;
	z.avail_in = 1;
	z.avail_out = N;
	check("inflateSyncPoint(NULL)", inflateSyncPoint(NULL), Z_STREAM_ERROR);
	inflateEnd(&z);
}

static void bits(void) {
	z_stream z;
	int e;
	u32 size;
	/* Cinq bits avant le premier bloc */
	prepare(&z);
	deflateInit2(&z, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
	check("deflatePrime()", deflatePrime(&z, 5, 0x15), Z_OK);
	z.next_in = plain;
	z.avail_in = N;
	z.next_out = packed;
	z.avail_out = N + 2000;
	e = deflate(&z, Z_FINISH);
	size = z.total_out;
	deflateEnd(&z);
	check("  premiers bits", e == Z_STREAM_END && (packed[0] & 31) == 0x15, 1);
	prepare(&z);
	inflateInit2(&z, -15);
	inflatePrime(&z, 3, packed[0] >> 5);
	z.next_in = packed + 1;
	z.avail_in = size - 1;
	z.next_out = back;
	z.avail_out = N;
	memset(back, 0, N);
	e = inflate(&z, Z_FINISH);
	check("inflatePrime() : donnees", e == Z_STREAM_END && !memcmp(back, plain, N), 1);
	inflateEnd(&z);
	/* Réglage à la main du niveau 9 */
	prepare(&z);
	deflateInit(&z, 9);
	check("deflateTune()", deflateTune(&z, 4, 5, 16, 8), Z_OK);
	z.next_in = plain;
	z.avail_in = N;
	z.next_out = packed;
	z.avail_out = N + 2000;
	e = deflate(&z, Z_FINISH);
	size = z.total_out;
	deflateEnd(&z);
	memset(back, 0, N);
	{
		uLongf n = N;
		check("  donnees", e == Z_STREAM_END && uncompress(back, &n, packed, size) == Z_OK && n == N && !memcmp(back, plain, N), 1);
	}
}

static void sums(void) {
	int at, bad = 0;
	u32 c = crc32(crc32(0, NULL, 0), plain, N), a = adler32(adler32(0, NULL, 0), plain, N);
	for(at = 0; at <= N; at += 1500) {
		bad += crc32_combine(crc32(crc32(0, NULL, 0), plain, at), crc32(crc32(0, NULL, 0), plain + at, N - at), N - at) != c;
		bad += adler32_combine(adler32(1, plain, at), adler32(1, plain + at, N - at), N - at) != a;
	}
	check("crc32_combine(), adler32_combine() : sommes fausses", bad, 0);
	check("zlibVersion()", strcmp(zlibVersion(), ZLIB_VERSION), 0);
	check("zError(Z_DATA_ERROR)", strcmp(zError(Z_DATA_ERROR), "data error"), 0);
	check("zlibCompileFlags() : tailles de uInt, uLong, voidpf et z_off_t", zlibCompileFlags() & 0xFF, 0x55);
}

/* Données au hasard : jamais plus longues que ce qu'annonce deflateBound() */
static void bounds(void) {
	static const int sizes[] = {0, 1, 2, 100, 4000, 16384, 20000};
	int level, memory, k, bad = 0, strategy;
	u8* noise = malloc(20000);
	for(k = 0; k < 20000; k++)
		noise[k] = rnd() >> 9;
	for(level = 0; level <= 9; level += 3)
		for(memory = 1; memory <= 9; memory += 4)
			for(strategy = Z_DEFAULT_STRATEGY; strategy <= Z_FIXED; strategy += 2)
				for(k = 0; k < 7; k++) {
					z_stream z;
					u32 bound;
					prepare(&z);
					deflateInit2(&z, level, Z_DEFLATED, 15, memory, strategy);
					bound = deflateBound(&z, sizes[k]);
					z.next_in = noise;
					z.avail_in = sizes[k];
					z.next_out = other;
					z.avail_out = bound > sizeof other ? sizeof other : bound;
					bad += deflate(&z, Z_FINISH) != Z_STREAM_END;
					deflateEnd(&z);
				}
	check("deflateBound(), 252 reglages : trop petit", bad, 0);
	free(noise);
}

/* Mémoire refusée à la n-ième demande : une erreur, et rien de perdu */
static void refused(void) {
	int errors = 0, k, e;
	u32 size;
	taken = 0;
	size = pack(packed, 15, 6, NULL, 0, NULL);
	for(k = 1; k <= 8; k++) {
		z_stream z, c;
		asked = 0;
		refuse = k;
		pack(other, 15, 6, NULL, 0, NULL);
		asked = 0;
		prepare(&z);
		e = inflateInit(&z);
		if(e == Z_OK) {
			z.next_in = packed;
			z.avail_in = size / 2;
			z.next_out = back;
			z.avail_out = N;
			e = inflate(&z, Z_NO_FLUSH);
			if(e == Z_OK && (e = inflateCopy(&c, &z)) == Z_OK)
				inflateEnd(&c);
			inflateEnd(&z);
		}
		errors += e == Z_MEM_ERROR;
	}
	refuse = 0;
	check("memoire refusee a chaque demande : erreurs de inflate()", errors, 4);
	check("  blocs perdus", taken, 0);
}

int main(int argc, char** argv) {
	int i;
	for(i = 0; i < N; i++)
		plain[i] = i > 200 && rnd() % 8 ? plain[i - 1 - (rnd() >> 4) % 190] : rnd() >> 11;
	headers();
	dictionaries();
	copies();
	repair();
	bits();
	sums();
	bounds();
	refused();
	return 0;
}
