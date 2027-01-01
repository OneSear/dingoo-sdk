/* Décompression par morceaux de toutes les tailles, avec inflate() et inflateBack() : les octets et inflateMark() doivent être les
 * mêmes que d'un seul coup. Sommes de contrôle comparées à un calcul simple. Compression de niveau 0 avec Z_RLE, puis avec des
 * niveaux qui changent en route, puis avec Z_FIXED et des copies lointaines (CVE-2018-25032) : rien ne doit être perdu, ni écrit
 * hors de la mémoire demandée. */
#include "bench.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define N 60000
#define LINE __attribute__((aligned(32))) /* comme les blocs que donne malloc() : une variable de plus ailleurs ne change pas les durées */
static u8 plain[N] LINE, packed[N + 1000] LINE, back[N + 64] LINE, in_copy[N + 1000] LINE;
static long marks[N / 100 + 1];
static u32 packed_size;

static void result(const char* name, u32 got, u32 want) {
	out(2, name);
	if(got == want)
		out(2, "  ok\n");
	else
		out(2, "  FAUX (obtenu "), outu(2, got, 0), out(2, ", attendu "), outu(2, want, 0), out(2, ")\n");
}
/* limit : entre l'ancienne durée et la nouvelle */
static void fast(const char* name, u32 cycles, u32 limit) {
	row(name, cycles);
	out(2, name);
	if(!ALONE || cycles <= limit) /* limites du simulateur */
		out(2, " : assez rapide  ok\n");
	else
		out(2, " : FAUX (obtenu "), outu(2, cycles, 0), out(2, " cycles, attendu "), outu(2, limit, 0), out(2, " au plus)\n");
}
/* Texte, plages d'un seul octet, motifs de 2 à 7 octets, copies lointaines, hasard */
static void fill(void) {
	u32 n = 0, i;
	while(n < N) {
		u32 kind = rnd() % 6, len = 1 + rnd() % 400, a = rnd(), from = n ? rnd() % n : 0;
		for(i = 0; i < len && n < N; i++, n++)
			switch(kind) {
			case 0: plain[n] = a; break;
			case 1: plain[n] = n < 8 ? a : plain[n - 2 - a % 6]; break;
			case 2: plain[n] = rnd() >> 9; break;
			case 3: plain[n] = n ? plain[from + i] : 0; break;
			default: plain[n] = "le chat dort sur la table et la souris danse "[(i + a) % 45]; break;
			}
	}
}
/* Mémoire du compresseur : cinq blocs, chacun suivi de GUARD octets qui ne doivent pas changer */
#define GUARD 40000
static u32 reserve[160000] LINE, reserved, overwritten;
static voidpf guarded_alloc(voidpf o, uInt n, uInt size) {
	u32* p = reserve + reserved;
	reserved += (n * size + GUARD + 15) / 8 * 2;
	if(reserved > sizeof reserve / 4)
		return Z_NULL;
	p[0] = n * size;
	memset((u8*)(p + 2) + n * size, 0x5A, GUARD);
	return p + 2;
}
static void guarded_free(voidpf o, voidpf block) {
	u32 size = ((u32*)block)[-2], i;
	for(i = 0; i < GUARD; i++)
		overwritten += ((u8*)block)[size + i] != 0x5A;
}
static void pack(int level, int strategy, int window, int memory) {
	z_stream z;
	memset(&z, 0, sizeof z);
	z.zalloc = guarded_alloc, z.zfree = guarded_free, reserved = 0;
	deflateInit2(&z, level, Z_DEFLATED, window, memory, strategy);
	z.next_in = plain, z.avail_in = N, z.next_out = packed, z.avail_out = sizeof packed;
	deflate(&z, Z_FINISH);
	packed_size = z.total_out;
	deflateEnd(&z);
}
static u32 unpack(u32 in, u32 size, int mark, u32* cycles);
/* deflateParams() au milieu des données, avec des sorties de toutes les tailles. Rend 1 si les octets sont justes. */
static u32 pack_changing(void) {
	u32 size = 1 + rnd() % 9000, i;
	z_stream z;
	int r = Z_OK;
	memset(&z, 0, sizeof z);
	z.zalloc = guarded_alloc, z.zfree = guarded_free, reserved = 0;
	deflateInit2(&z, 1 + rnd() % 9, Z_DEFLATED, 9 + rnd() % 7, 1 + rnd() % 9, Z_DEFAULT_STRATEGY);
	z.next_in = plain, z.next_out = packed;
	while(r == Z_OK || r == Z_BUF_ERROR) {
		if(!z.avail_in)
			z.avail_in = 1 + rnd() % 1500;
		if(z.avail_in > size - z.total_in)
			z.avail_in = size - z.total_in;
		z.avail_out = 1 + rnd() % (rnd() & 1 ? 40 : 3000);
		if(z.total_out + z.avail_out > sizeof packed)
			break;
		if(rnd() % 4 == 0)
			deflateParams(&z, rnd() & 1 ? 0 : 1 + rnd() % 9, rnd() % 4);
		if(z.avail_out)
			r = deflate(&z, z.total_in + z.avail_in == size ? Z_FINISH : rnd() % 4 ? Z_NO_FLUSH : Z_FULL_FLUSH);
	}
	packed_size = z.total_out;
	deflateEnd(&z);
	if(r != Z_STREAM_END)
		return 0;
	unpack(60000, 60000, 0, NULL);
	for(i = 0; i < size && back[i] == plain[i]; i++)
		;
	return i == size;
}
/* Flux écrit sans deflate(), qui n'emploie jamais ces distances : de la taille de la fenêtre à huit octets de moins. Codes fixes. */
static u32 bit_count;
static void bits(u32 v, int n) {
	for(; n--; v >>= 1, bit_count++)
		packed[2 + bit_count / 8] |= (v & 1) << bit_count % 8;
}
static void code(u32 v, int n) {
	while(n--)
		bits(v >> n & 1, 1);
}
static void pack_far(int window) {
	u32 n = 0, w = 1 << window, i;
	memset(packed, 0, sizeof packed);
	bit_count = 0;
	bits(3, 3);
	while(n < N) {
		plain[n] = rnd() % 144;
		code(0x30 + plain[n++], 8);
		if(n >= w && n + 258 <= N) {
			u32 kind = rnd() % 9, len = kind == 8 ? 258 : 3 + kind, less = rnd() % 8;
			kind == 8 ? code(0xC5, 8) : code(1 + kind, 7);
			code(2 * window - 1, 5);
			bits(w / 4 - 1 - less, window - 2);
			for(i = 0; i < len; i++, n++)
				plain[n] = plain[n - w + less];
		}
	}
	code(0, 7);
	packed[0] = 0x78, packed[1] = 0x9C;
	packed_size = 2 + (bit_count + 7) / 8;
	for(n = adler32(1, plain, N), i = 0; i < 4; i++, n <<= 8)
		packed[packed_size++] = n >> 24;
}
/* Rend le nombre d'octets justes. in, size : taille des morceaux. mark : 1 pour noter inflateMark(), 2 pour comparer */
static u32 wrong_marks;
static u32 unpack(u32 in, u32 size, int mark, u32* cycles) {
	z_stream z;
	u32 done = 0, given = 0, t = CYC();
	int r = Z_OK;
	memset(&z, 0, sizeof z);
	memset(back, 0, N);
	inflateInit(&z);
	while(r == Z_OK || r == Z_BUF_ERROR) {
		if(!z.avail_in && given < packed_size) {
			z.next_in = packed + given, z.avail_in = in < packed_size - given ? in : packed_size - given;
			given += z.avail_in;
		}
		z.next_out = back + done, z.avail_out = size < N - done ? size : N - done;
		r = inflate(&z, Z_NO_FLUSH);
		done = z.next_out - back;
		if(mark && done % 100 == 0 && z.avail_in) {
			if(mark == 1)
				marks[done / 100] = inflateMark(&z);
			else
				wrong_marks += marks[done / 100] != inflateMark(&z);
		}
		if(r == Z_BUF_ERROR && !z.avail_in && given == packed_size)
			break;
	}
	inflateEnd(&z);
	if(cycles)
		*cycles = CYC() - t;
	for(t = 0; t < N && back[t] == plain[t]; t++)
		;
	return r == Z_STREAM_END ? t : 0;
}
/* inflateBack(). La mémoire à zéro montre s'il oublie de donner une valeur à une variable. */
static voidpf zero_alloc(voidpf o, uInt n, uInt size) { return calloc(n, size); }
static void zero_free(voidpf o, voidpf block) { free(block); }
static u32 back_in, back_size, back_done;
static unsigned give(void* d, unsigned char** p) {
	u32 n = back_in < packed_size - 6 - back_size ? back_in : packed_size - 6 - back_size;
	*p = packed + 2 + back_size;
	back_size += n;
	return n;
}
static int take(void* d, unsigned char* p, unsigned n) {
	if(back_done + n > N)
		return 1;
	memcpy(back + back_done, p, n);
	back_done += n;
	return 0;
}
static u32 unpack_back(u32 in, int window) {
	static u8 w[32768];
	z_stream z;
	u32 i;
	int r;
	memset(&z, 0, sizeof z);
	memset(back, 0, N);
	z.zalloc = zero_alloc, z.zfree = zero_free;
	inflateBackInit(&z, window, w);
	back_in = in, back_size = back_done = 0;
	r = inflateBack(&z, give, NULL, take, NULL);
	inflateBackEnd(&z);
	for(i = 0; i < N && back[i] == plain[i]; i++)
		;
	return r == Z_STREAM_END ? i : 0;
}

int main(void) {
	static const u16 in[12] = { 60000, 60000, 60000, 60000, 60000, 60000, 1, 2, 7, 100, 333, 4096 };
	static const u16 size[12] = { 60000, 4096, 258, 257, 100, 1, 60000, 1, 100, 7, 4096, 1000 };
	static const u16 back_sizes[4] = { 60000, 1, 100, 1500 };
	const u32* table = (const u32*)get_crc_table();
	u32 i, k, good, t, whole, small, hundred;
	fill();
	pack(6, Z_DEFAULT_STRATEGY, 15, 8);
	for(good = i = 0; i < 12; i++)
		good += unpack(in[i], size[i], 0, NULL) == N;
	result("inflate() par morceaux de 1 a 60000 octets", good, 12);
	unpack(60000, 1, 1, NULL);
	for(i = 0; i < 12; i++)
		if(size[i] % 100 == 0)
			unpack(60000, size[i], 2, NULL);
	result("inflateMark() : positions fausses", wrong_marks, 0);
	for(good = k = 0; k < 4; k++) {
		static const u8 windows[4] = { 15, 9, 11, 13 };
		pack(6, Z_DEFAULT_STRATEGY, windows[k], 8);
		for(i = 0; i < 4; i++)
			good += unpack_back(back_sizes[i], windows[k]) == N;
	}
	result("inflateBack(), fenetres de 512 octets a 32 Ko", good, 16);

	/* Les sommes de contrôle */
	for(good = i = 0; i < 300; i++) {
		u32 at = rnd() % 5000, n = rnd() % 6000, c = 0xFFFFFFFF, a = 1, b = 0, j;
		for(j = 0; j < n; j++) {
			c ^= plain[at + j];
			for(k = 0; k < 8; k++)
				c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0);
			a = (a + plain[at + j]) % 65521, b = (b + a) % 65521;
		}
		good += crc32(0, plain + at, n) == ~c && adler32(1, plain + at, n) == (b << 16 | a);
	}
	result("crc32() et adler32() sur 300 plages", good, 300);
	/* Tables de crc32() pour les machines gros-boutistes : inutiles ici */
	result("crc32() : tables de 1 Ko", table[4 * 256 + 1] == 0x96300777 ? 8 : 4, 4);

	/* Durées */
	pack(6, Z_DEFAULT_STRATEGY, 15, 8);
	COLD();
	unpack(60000, 60000, 0, &whole);
	COLD();
	unpack(60000, 4096, 0, &small);
	COLD();
	unpack(60000, 100, 0, &hundred);
	fast("inflate de 60 Ko d'un coup", whole, 860000);
	fast("inflate de 60 Ko par 4 Ko", small, 1070000);
	fast("inflate de 60 Ko par 100 octets", hundred, 1650000);
	COLDRUN(t, k = crc32(0, plain, N));
	row("crc32 de 60 Ko", t);
	COLDRUN(t, k = adler32(1, plain, N));
	fast("adler32 de 60 Ko", t, 220000);

	/* Mêmes octets qu'avec la version d'avant. Les tables de hachage sont décalées à chaque fois que la fenêtre est pleine. */
	for(good = k = 0; k < 9; k++) {
		pack(1 + k, Z_DEFAULT_STRATEGY, 9 + k % 7, 9 - k);
		good = good * 31 + crc(packed, packed_size);
	}
	result("deflate() : somme de controle, 9 niveaux", good, 2650187272u);
	COLDRUN(t, pack(1, Z_DEFAULT_STRATEGY, 11, 8));
	fast("deflate de 60 Ko, niveau 1, fenetre de 2 Ko", t, 17000000);
	COLDRUN(t, pack(6, Z_DEFAULT_STRATEGY, 15, 8));
	row("deflate de 60 Ko, niveau 6", t);

	overwritten = 0;
	pack(0, Z_RLE, 15, 1);
	result("Niveau 0 avec Z_RLE : octets ecrits hors de la memoire demandee", overwritten, 0);
	result("Niveau 0 avec Z_RLE : octets justes", unpack(60000, 60000, 0, NULL), N);
	overwritten = 0;
	for(good = k = 0; k < 200; k++)
		good += pack_changing();
	result("deflateParams() en route, 200 essais : octets justes", good, 200);
	result("deflateParams() en route : octets ecrits hors de la memoire demandee", overwritten, 0);
	/* Des octets au hasard, puis seulement des copies prises 24 à 32 Ko plus tôt, assez longues pour coûter 31 bits chacune */
	for(i = 0; i < 33000; i++)
		plain[i] = rnd() >> 8;
	while(i < N)
		for(t = 24577 + rnd() % 7900, k = 131 + rnd() % 120; k-- && i < N; i++)
			plain[i] = plain[i - t];
	overwritten = 0;
	for(good = k = 0; k < 3; k++) {
		pack(7 + k, Z_FIXED, 15, 1);
		good += unpack(60000, 60000, 0, NULL) == N;
	}
	result("Z_FIXED, copies lointaines, 3 niveaux : octets justes", good, 3);
	result("Z_FIXED, copies lointaines : octets ecrits hors de la memoire demandee", overwritten, 0);

	for(good = k = 0; k < 3; k++) {
		pack_far(9 + 3 * k);
		good += unpack(60000, 60000, 0, NULL) == N;
		good += unpack(60000, 77, 0, NULL) == N;
		good += unpack_back(60000, 9 + 3 * k) == N;
		good += unpack_back(100, 9 + 3 * k) == N;
	}
	result("Distances proches de la taille de la fenetre", good, 12);
	/* Un octet, puis une copie de trois octets pris cinq octets plus tôt */
	memset(packed, 0, sizeof packed);
	bit_count = 0;
	bits(3, 3), code(0x30, 8), code(1, 7), code(4, 5), bits(0, 1);
	packed_size = 100;
	plain[0] = 0;
	result("inflateBack(), distance d'avant le debut : octets acceptes", unpack_back(100, 15), 0);
	/* Pareil après 300 octets donnés en trois fois : copie d'octets pris 400 octets plus tôt */
	memset(packed, 0, sizeof packed);
	bit_count = 0;
	bits(3, 3);
	for(i = 0; i < 300; i++)
		code(0x30, 8);
	code(1, 7), code(17, 5), bits(15, 7);
	packed_size = 400;
	memset(plain, 0, 300);
	result("inflateBack(), distance d'avant le debut, plus loin : octets acceptes", unpack_back(100, 15), 0);
	return 0;
}
