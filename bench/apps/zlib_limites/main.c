/* zlib après une erreur, aux limites, et quand la mémoire ou la place sur la carte manquent. Les valeurs attendues sont celles de
 * zlib 1.4.
 * - inflate() : reprise au milieu de données abîmées ou dont le début manque, puis autre fichier avec le même flux ; bits donnés
 *   d'avance ; dictionnaires ; copie sans mémoire.
 * - deflate() : place juste de la bonne taille ; en-tête oublié au fichier suivant ; bits donnés en deux fois ; copie sans mémoire.
 * - Fichiers .gz coupés à chaque octet, ou abîmés : ce qui précède l'erreur est donné, puis l'erreur. Déplacements refusés, ou qui
 *   se suivent. Carte pleine à chaque octet, puis libérée : gzclearerr(), et l'écriture continue. */
#include "bench.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#define SIZE 60000
static u8 data[SIZE], packed[SIZE + 2000], other[SIZE + 2000], back[SIZE + 20000];

static void number(int v) {
	if(v < 0)
		out(2, "-"), v = -v;
	outu(2, v, 0);
}
static void check(const char* name, int value, int wanted) {
	out(2, name), out(2, " : ");
	if(value == wanted)
		number(value), out(2, "  ok\n");
	else
		out(2, "FAUX (obtenu "), number(value), out(2, ", attendu "), number(wanted), out(2, ")\n");
}
static void fill(void) { /* des mots pris au hasard, avec des répétitions proches et lointaines */
	static const char words[] = "console dingoo a320 jeu image son couleur vitesse processeur memoire ";
	int i = 0, k, n, from;
	while(i < SIZE) {
		n = 3 + rnd() % 60, from = rnd() % (sizeof words - 1);
		if(rnd() % 4 == 0 && i > 200)
			for(k = 1 + rnd() % (i > 32000 ? 32000 : i), n += 20; n-- && i < SIZE; i++)
				data[i] = data[i - k];
		else
			for(; n-- && i < SIZE; i++)
				data[i] = words[from++ % (sizeof words - 1)];
	}
}

/* La mémoire de zlib : des blocs pris à la suite dans pool[], chacun suivi de « guard » octets qui ne doivent pas changer. refused :
 * numéro de la demande refusée. */
static u32 pool[330000 / 4], pool_used, guard = 33000, asked, refused, blocks, wrong_frees, overflows;
#define MARK 0xB10C5EA1
static voidpf get_memory(voidpf opaque, uInt n, uInt size) {
	u32 *b = pool + pool_used, words = (n * size + guard + 3) / 4 + 2;
	if(++asked == refused)
		return Z_NULL;
	if(pool_used + words > sizeof pool / 4) {
		out(2, "FAUX : pool[] trop petit\n");
		exit(1);
	}
	pool_used += words;
	memset(b, 0xA5, words * 4);
	b[0] = MARK, b[1] = n * size, blocks++;
	return b + 2;
}
static void free_memory(voidpf opaque, voidpf memory) {
	u32 *b = (u32*)memory - 2, i;
	if(b < pool || b >= pool + pool_used || ((size_t)memory & 3) || *b != MARK) {
		wrong_frees++;
		return;
	}
	for(i = 0; i < guard; i++)
		if(((u8*)memory)[b[1] + i] != 0xA5) {
			overflows++;
			break;
		}
	b[0] = 0;
	memset(memory, 0x5A, b[1]);
	if(--blocks == 0)
		pool_used = 0;
}
static void prepare(z_stream* z) {
	memset(z, 0, sizeof *z);
	z->zalloc = get_memory, z->zfree = free_memory;
	asked = refused = 0;
}
static void memory_check(void) {
	check("  blocs perdus", blocks, 0);
	check("  mauvaises liberations", wrong_frees, 0);
	check("  blocs trop petits", overflows, 0);
	blocks = wrong_frees = overflows = pool_used = 0;
}

/* Compresse from[0..size[ ; at : endroit d'un point de reprise (Z_FULL_FLUSH), rendu dans *point pour les données compressées */
static u32 pack(u8* to, int bits, int level, const u8* from, u32 size, u32 at, u32* point, const u8* dictionary, u32 length) {
	z_stream z;
	int e = Z_OK;
	memset(&z, 0, sizeof z);
	deflateInit2(&z, level, Z_DEFLATED, bits, 8, Z_DEFAULT_STRATEGY);
	if(dictionary)
		deflateSetDictionary(&z, dictionary, length);
	z.next_in = (Bytef*)from, z.next_out = to, z.avail_out = SIZE + 2000;
	if(at) {
		z.avail_in = at;
		e = deflate(&z, Z_FULL_FLUSH);
		*point = z.total_out;
	}
	z.avail_in = size - at;
	if(e == Z_OK)
		e = deflate(&z, Z_FINISH);
	deflateEnd(&z);
	return e == Z_STREAM_END ? z.total_out : 0;
}
/* Décompresse le reste par morceaux de « step » octets, dans back[] */
static int all(z_stream* z, u32 step) {
	int e;
	z->next_out = back;
	do {
		z->avail_out = back + sizeof back - z->next_out < step ? back + sizeof back - z->next_out : step;
		e = inflate(z, Z_NO_FLUSH);
	} while(e == Z_OK && z->next_out < back + sizeof back);
	return e;
}

static void resumed(void) {
	z_stream z;
	u32 size, small, point, i;
	int e, bad;
	size = pack(packed, 15, 6, data, SIZE, 25000, &point, 0, 0);

	/* Le début manque : pas d'en-tête, taille de fenêtre inconnue */
	prepare(&z);
	inflateInit2(&z, 0);
	z.next_in = packed + 100, z.avail_in = size - 100;
	check("debut absent : inflateSync()", inflateSync(&z), Z_OK);
	e = all(&z, 1000);
	check("  suite", e, Z_STREAM_END);
	check("  octets", z.next_out - back, SIZE - 25000);
	check("  justes", !memcmp(back, data + 25000, SIZE - 25000), 1);
	inflateReset(&z);
	z.next_in = packed, z.avail_in = size;
	e = all(&z, 1000);
	check("puis un fichier entier avec le meme flux", e, Z_STREAM_END);
	check("  juste", z.next_out - back == SIZE && !memcmp(back, data, SIZE), 1);
	inflateEnd(&z);
	memory_check();

	/* Des données abîmées au milieu */
	memcpy(other, packed, size);
	memset(other + point / 2, 0xFF, 200);
	prepare(&z);
	inflateInit2(&z, 15);
	z.next_in = other, z.avail_in = size;
	check("donnees abimees", all(&z, 1000), Z_DATA_ERROR);
	check("  inflateSync()", inflateSync(&z), Z_OK);
	check("  au point de reprise", z.next_in - other, point);
	check("  suite, jusqu'a la fin", all(&z, 1000), Z_STREAM_END);
	check("  juste", z.next_out - back == SIZE - 25000 && !memcmp(back, data + 25000, SIZE - 25000), 1);
	inflateReset(&z);
	other[size - 1] ^= 1;
	memcpy(other, packed, size - 1);
	z.next_in = other, z.avail_in = size;
	check("  fichier suivant : la somme compte de nouveau", all(&z, 1000), Z_DATA_ERROR);
	inflateEnd(&z);
	memory_check();

	/* Taille de fenêtre prise dans l'en-tête, deux fois */
	small = pack(other, 9, 6, data, 3000, 0, 0, 0, 0);
	prepare(&z);
	inflateInit2(&z, 0);
	z.next_in = other, z.avail_in = small;
	check("fenetre de 512 octets", all(&z, 100), Z_STREAM_END);
	inflateReset(&z);
	z.next_in = packed, z.avail_in = size;
	check("  puis de 32 Ko, meme flux", all(&z, 1000), Z_STREAM_END);
	check("  juste", z.next_out - back == SIZE && !memcmp(back, data, SIZE), 1);
	inflateEnd(&z);
	memory_check();

	/* 32 bits donnés d'avance : le reste de l'entrée ne doit pas reculer avant son début */
	for(i = bad = 0; i < 400; i++) {
		u32 n = 6 + i % 20;
		prepare(&z);
		inflateInit2(&z, -15);
		inflatePrime(&z, 16, 3 | i << 8);
		inflatePrime(&z, 16, i >> 3);
		memset(other, 0, 100);
		z.next_in = other + 40, z.avail_in = n;
		z.next_out = back, z.avail_out = 5000;
		inflate(&z, Z_NO_FLUSH);
		bad += z.next_in < other + 40 || z.next_in > other + 40 + n || z.avail_in > n || z.total_in > n;
		inflateEnd(&z);
	}
	check("32 bits donnes d'avance, 400 cas : entree hors de sa place", bad, 0);
	memory_check();
}

static void dictionaries(void) {
	z_stream z, copy;
	u32 size, i, k, total;
	int e, wrong = 0;
	size = pack(packed, 15, 9, data + 5000, 20000, 0, 0, data, 5000);
	prepare(&z);
	inflateInit(&z);
	z.next_in = packed, z.avail_in = size;
	check("dictionnaire demande", all(&z, 1000), Z_NEED_DICT);
	check("  total_in", z.total_in, 6);
	check("  adresse 0 : refusee", inflateSetDictionary(&z, Z_NULL, 0), Z_STREAM_ERROR);
	check("  donne", inflateSetDictionary(&z, data, 5000), Z_OK);
	check("  suite", all(&z, 1000), Z_STREAM_END);
	check("  total_in", z.total_in, size);
	check("  juste", z.total_out == 20000 && !memcmp(back, data + 5000, 20000), 1);
	inflateEnd(&z);
	/* Sans en-tête : donné en deux fois, puis complété après des données */
	size = pack(packed, -15, 9, data + 5000, 20000, 0, 0, data, 5000);
	prepare(&z);
	inflateInit2(&z, -15);
	inflateSetDictionary(&z, data, 3000);
	check("donne en deux fois, sans en-tete", inflateSetDictionary(&z, data + 3000, 2000), Z_OK);
	z.next_in = packed, z.avail_in = size;
	check("  suite", all(&z, 1000), Z_STREAM_END);
	check("  juste", z.total_out == 20000 && !memcmp(back, data + 5000, 20000), 1);
	inflateEnd(&z);
	memory_check();

	/* Copie d'un flux en cours de route, sans mémoire */
	size = pack(packed, 15, 6, data, 40000, 0, 0, 0, 0);
	for(i = 1; i <= 3; i++) {
		prepare(&z);
		inflateInit(&z);
		z.next_in = packed, z.avail_in = size, z.next_out = back, z.avail_out = 10000;
		inflate(&z, Z_NO_FLUSH);
		memset(&copy, 0x11, sizeof copy);
		refused = asked + i;
		e = inflateCopy(&copy, &z);
		wrong += e != (i < 3 ? Z_MEM_ERROR : Z_OK) || (i < 3 && copy.state);
		if(i < 3)
			copy.state = Z_NULL;
		for(k = 0; k < 2; k++) { /* l'original, puis la copie */
			z_stream* s = k ? &copy : &z;
			if(!s->state)
				continue;
			s->next_out = back + 10000, s->avail_out = 30000;
			memset(back + 10000, 0, 30000);
			total = inflate(s, Z_FINISH) == Z_STREAM_END ? s->total_out : 0;
			wrong += total != 40000 || memcmp(back, data, 40000);
			inflateEnd(s);
		}
	}
	check("inflateCopy() sans memoire", wrong, 0);
	memory_check();
}

static void compressing(void) {
	z_stream z, copy;
	gz_header h;
	u32 size, n, i, bound;
	int e, wrong, small;
	guard = 64;
	/* Place juste de la bonne taille, un octet de moins */
	for(wrong = small = n = 0; n < 1200; n += 1 + n / 20) {
		int bits = n % 3 == 0 ? 15 : n % 3 == 1 ? 31 : -15;
		prepare(&z);
		deflateInit2(&z, 6, Z_DEFLATED, bits, 1, Z_DEFAULT_STRATEGY);
		z.next_in = data, z.avail_in = n, z.next_out = packed, z.avail_out = sizeof packed;
		deflate(&z, Z_FINISH);
		size = z.total_out;
		for(i = 0; i < 2; i++) {
			deflateReset(&z);
			z.next_in = data, z.avail_in = n, z.next_out = other, z.avail_out = size - i;
			e = deflate(&z, Z_FINISH);
			i ? (small += e != Z_OK) : (wrong += e != Z_STREAM_END || memcmp(other, packed, size));
		}
		deflateEnd(&z);
	}
	check("place juste de la bonne taille, 54 tailles", wrong, 0);
	check("  un octet de moins", small, 0);
	memory_check();

	/* L'en-tête d'un fichier .gz ne sert pas au suivant */
	memset(&h, 0, sizeof h);
	h.name = (Bytef*)"premier.txt";
	prepare(&z);
	deflateInit2(&z, 6, Z_DEFLATED, 9 + 16, 1, Z_DEFAULT_STRATEGY);
	deflateSetHeader(&z, &h);
	for(i = 0; i < 2; i++) {
		z.next_in = data, z.avail_in = 100, z.next_out = packed, z.avail_out = 1000;
		deflate(&z, Z_FINISH);
		check(i ? "  fichier suivant" : "fichier .gz avec un nom", packed[3], i ? 0 : 8);
		bound = deflateBound(&z, 100);
		check("  borne annoncee apres la fin : assez grande", bound >= z.total_out, 1);
		deflateReset(&z);
	}
	deflateEnd(&z);

	/* Bits donnés d'avance, en deux fois */
	prepare(&z);
	deflateInit2(&z, 6, Z_DEFLATED, -9, 1, Z_DEFAULT_STRATEGY);
	check("17 bits donnes d'avance : refuses", deflatePrime(&z, 17, 0), Z_BUF_ERROR);
	deflatePrime(&z, 5, 0x15);
	check("  5 bits, puis 16", deflatePrime(&z, 16, 0xBEEF), Z_OK);
	z.next_in = data, z.avail_in = 1000, z.next_out = packed, z.avail_out = 2000;
	deflate(&z, Z_FINISH);
	size = z.total_out;
	check("  valeurs", (packed[0] | packed[1] << 8 | packed[2] << 16) & 0x1FFFFF, 0x15 | 0xBEEF << 5);
	/* Dictionnaire donné trop tard */
	deflateReset(&z);
	z.next_in = data, z.avail_in = 300, z.next_out = other, z.avail_out = 2000;
	deflate(&z, Z_NO_FLUSH);
	check("dictionnaire donne apres des donnees : refuse", deflateSetDictionary(&z, data, 100), Z_STREAM_ERROR);
	deflateEnd(&z);
	prepare(&z);
	inflateInit2(&z, -9);
	inflatePrime(&z, 3, packed[2] >> 5);
	z.next_in = packed + 3, z.avail_in = size - 3;
	check("  suite des bits donnes d'avance", all(&z, 100), Z_STREAM_END);
	check("  juste", z.total_out == 1000 && !memcmp(back, data, 1000), 1);
	inflateEnd(&z);
	memory_check();

	/* Copie d'un flux en cours de route, sans mémoire */
	for(wrong = 0, i = 1; i <= 6; i++) {
		prepare(&z);
		deflateInit2(&z, 6, Z_DEFLATED, 10, 2, Z_DEFAULT_STRATEGY);
		z.next_in = data, z.avail_in = 5000, z.next_out = packed, z.avail_out = sizeof packed;
		deflate(&z, Z_NO_FLUSH);
		memset(&copy, 0x11, sizeof copy);
		refused = asked + i;
		e = deflateCopy(&copy, &z);
		wrong += e != (i < 6 ? Z_MEM_ERROR : Z_OK) || (i < 6 && copy.state);
		if(e == Z_OK || copy.state != z.state) /* sinon, la copie rendrait la mémoire de l'original */
			deflateEnd(copy.state == (void*)0x11111111 ? Z_NULL : &copy);
		z.avail_in = 5000;
		wrong += deflate(&z, Z_FINISH) != Z_STREAM_END;
		size = z.total_out;
		wrong += deflateEnd(&z) != Z_OK;
		n = sizeof back;
		{
			uLongf length = n;
			wrong += uncompress(back, &length, packed, size) != Z_OK || length != 10000 || memcmp(back, data, 10000);
		}
	}
	check("deflateCopy() sans memoire", wrong, 0);
	memory_check();
}

/* ---- Fichiers .gz ---- */
static void save(const char* name, const void* from, u32 size) {
	FILE* f = fopen(name, "wb");
	fwrite(from, 1, size, f);
	fclose(f);
}
static void reading(void) {
	static char line[100];
	gzFile f;
	u32 size, cut, total, sum, given, silent, wrong, i;
	int n, e;
	/* Fichier coupé à chaque octet, tampon de 16 octets */
	size = pack(packed, 31, 6, data, 1500, 0, 0, 0, 0);
	check("fichier .gz de 1500 octets", size, 193);
	for(cut = given = silent = wrong = 0; cut < size; cut++) {
		save("coupe.gz", packed, cut);
		f = gzopen("coupe.gz", "rb");
		gzbuffer(f, 16);
		for(total = 0; (n = gzread(f, back + total, 100)) > 0; total += n) {
		}
		gzerror(f, &e);
		silent += e == Z_OK;
		given += total;
		wrong += cut > 3 && memcmp(back, data, total);
		wrong += gzclose(f) != (e == Z_OK ? Z_OK : Z_BUF_ERROR);
	}
	check("  coupe a chaque octet : octets donnes en tout", given, 87792);
	check("  coupures sans erreur : les 4 premieres", silent, 4);
	check("  octets faux", wrong, 0);

	/* Fichier abîmé : ce qui précède est donné avant l'erreur, avec gzread(), gzgetc() et gzgets() */
	for(i = 0; i < 3; i++) {
		for(cut = given = silent = 0, sum = 1; cut < 60; cut++) {
			memcpy(other, packed, size);
			other[40 + cut * (size - 48) / 60] ^= 1 << cut % 8;
			save("abime.gz", other, size);
			f = gzopen("abime.gz", "rb");
			for(total = 0;; total += n) {
				if(i == 0)
					n = gzread(f, back + total, 100);
				else if(i == 1)
					n = gzgetc(f), back[total] = n, n = n >= 0;
				else
					n = gzgets(f, (char*)back + total, 50) ? strlen((char*)back + total) : 0;
				if(n <= 0)
					break;
			}
			gzerror(f, &e);
			silent += e == Z_OK;
			given += total;
			sum = adler32(sum, back, total);
			gzclose(f);
		}
		check(i == 0 ? "60 fichiers abimes, gzread() : octets donnes" : i == 1 ? "  gzgetc()" : "  gzgets()", given, 57815);
		check("  leur somme", sum & 0x7FFFFFFF, 2084794636);
		check("  sans erreur", silent, 0);
	}

	/* Des restes après la fin, qui ressemblent à un autre fichier */
	memcpy(other, packed, size);
	memcpy(other + size, "\x1F\x8B\x08\x00 des restes", 15);
	for(i = 0; i < 2; i++) {
		save("restes.gz", other, size + (i ? 15 : 2));
		f = gzopen("restes.gz", "rb");
		n = gzread(f, back, 5000);
		check(i ? "fichier suivi de restes" : "fichier suivi de deux octets", n == 1500 && !memcmp(back, data, 1500), 1);
		n = gzread(f, back, 5000);
		gzerror(f, &e);
		check("  ensuite", n, 0);
		check("  erreur", e, i ? Z_OK : Z_BUF_ERROR);
		gzclose(f);
	}

	/* Déplacements */
	save("limites.gz", packed, size);
	f = gzopen("limites.gz", "rb");
	gzseek(f, 700, SEEK_SET);
	check("gzseek() refuse, avant le debut", gzseek(f, -701, SEEK_CUR), -1);
	check("  position gardee", gztell(f), 700);
	check("  octet lu", gzgetc(f), data[700]);
	check("  trop loin", gzseek(f, 0x7FFFFFFF, SEEK_CUR), -1);
	check("  position gardee", gztell(f), 701);
	check("gzgets() avec un seul octet de place", gzgets(f, line, 1) == line && !line[0], 1);
	check("  position", gztell(f), 701);
	gzseek(f, 400, SEEK_CUR);
	check("  gzdirect() pendant un deplacement", gzdirect(f), 0);
	check("  octet lu ensuite", gzgetc(f), data[1101]);
	gzseek(f, 5000, SEEK_SET);
	check("apres la fin : octet lu", gzgetc(f), -1);
	check("  position", gztell(f), 1500);
	check("  gzeof()", gzeof(f), 1);
	check("  gzseek() depuis la", gzseek(f, -500, SEEK_CUR), 1000);
	check("  octet lu", gzgetc(f), data[1000]);
	gzclose(f);
	/* le même, non compressé */
	data[0] ^= 32;
	save("limites.txt", data, 20000);
	f = gzopen("limites.txt", "rb");
	gzbuffer(f, 1000);
	gzseek(f, 300, SEEK_SET);
	check("fichier non compresse : gzdirect() apres gzseek()", gzdirect(f), 1);
	check("  octet lu", gzgetc(f), data[300]);
	check("  gzseek() refuse", gzseek(f, -302, SEEK_CUR), -1);
	check("  octet lu", gzgetc(f), data[301]);
	gzseek(f, 15000, SEEK_SET);
	check("  plus loin", gzgetc(f), data[15000]);
	gzclose(f);
	data[0] ^= 32;

	/* Deux déplacements de suite en écrivant : des zéros pour les deux */
	f = gzopen("trous.gz", "wb");
	gzputs(f, "debut");
	gzseek(f, 3000, SEEK_CUR);
	check("deux gzseek() de suite en ecriture", gzseek(f, 2000, SEEK_CUR), 5005);
	gzputs(f, "fin");
	gzclose(f);
	f = gzopen("trous.gz", "rb");
	n = gzread(f, back, 9000);
	gzclose(f);
	for(i = 5, wrong = 0; i < 5005; i++)
		wrong += back[i] != 0;
	check("  octets relus", n, 5008);
	check("  justes", !memcmp(back, "debut", 5) && !wrong && !memcmp(back + 5005, "fin", 3), 1);
}

/* La carte : place qui reste, ou -1 */
static int room = -1;
extern ssize_t __real_write(int fildes, const void* buf, size_t nbyte);
ssize_t __wrap_write(int fildes, const void* buf, size_t nbyte) {
	if(room >= 0) {
		if(nbyte > room)
			nbyte = room;
		room -= nbyte;
		if(nbyte == 0) {
			errno = ENOSPC;
			return -1;
		}
	}
	return __real_write(fildes, buf, nbyte);
}
static u8 wanted[SIZE];
static void full_card(void) {
	static const u16 sizes[] = {10, 700, 5, 300, 90, 1500, 1, 1000};
	int place, k, wrong = 0, errors = 0, overwritten = 0;
	for(k = 0; k < SIZE; k++)
		other[k] = rnd(); /* presque rien à gagner en compressant : chaque octet écrit compte */
	for(place = 0; place < 4000; place += 1 + place / 40) {
		gzFile f = gzopen("pleine.gz", "wb");
		u32 at = 0, total = 0;
		int size;
		gzbuffer(f, 64);
		room = place;
		for(k = 0; k < 8; k++) {
			u32 n = sizes[k], before = gztell(f), taken;
			u8* mine = malloc(n + 1);
			memcpy(mine, other + at, n);
			mine[n] = 0x77;
			errors += gzwrite(f, mine, n) != n;
			taken = gztell(f) - before; /* ce que zlib a pris, même s'il y a eu une erreur */
			if(taken <= n)
				memcpy(wanted + total, other + at, taken), total += taken;
			else
				wrong++;
			memset(mine, 0x5A, n); /* le programme reprend cette mémoire */
			gzclearerr(f);
			before = gztell(f);
			gzputc(f, '!');
			if(gztell(f) != before)
				wanted[total++] = '!';
			overwritten += mine[n] != 0x77;
			free(mine);
			gzclearerr(f);
			errors += gzflush(f, Z_SYNC_FLUSH) != Z_OK;
			gzclearerr(f);
			if(k == 5)
				room = -1; /* le joueur a fait de la place */
			at += n;
		}
		wrong += gzclose(f) != Z_OK;
		f = gzopen("pleine.gz", "rb");
		size = gzread(f, back, sizeof back);
		wrong += size != total || memcmp(back, wanted, total);
		gzclose(f);
	}
	check("carte pleine a chaque octet : ecritures refusees", errors, 1186);
	check("  fichiers faux", wrong, 0);
	check("  octets ecrits dans la memoire du programme", overwritten, 0);
}

int main(void) {
	fill();
	resumed();
	dictionaries();
	compressing();
	reading();
	full_card();
	return 0;
}
