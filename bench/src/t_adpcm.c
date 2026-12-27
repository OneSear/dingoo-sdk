/* Décodeur IMA ADPCM de la SML : comparé à celui de la norme (adpcm.h), puis durées (partie 3.16). */
#include "bench.h"
#include <sml/adpcm.h>
#include "adpcm.h"
#define SIZE 4096
static int32_t table[ADPCM_TABLE_SIZE] __attribute__((aligned(32)));
static u8 in[SIZE + 8] __attribute__((aligned(32)));
static int16_t want[SIZE * 2 + 16], got[SIZE * 2 + 16] __attribute__((aligned(32)));
static void line(const char* name, u32 v) {
	out(1, name);
	outu(1, v, 0);
	out(1, "\n");
}
/* Données au hasard. Avec kind = 1 ou 2, les valeurs montent ou descendent jusqu'à la limite. */
static void fill(u32 size, int kind) {
	u32 i;
	for(i = 0; i < size; i++)
		in[i] = kind == 0 ? rnd() >> 8 : (rnd() & 0x33) + (kind == 1 ? 0x44 : 0xcc);
}
/* Décode un bloc en morceaux de tailles au hasard */
static u32 decode(u32 size, int channels) {
	adpcm_channel_t s[2];
	u32 at = 4 * channels, n = 1, unit = channels == 2 ? 8 : 1;
	adpcm_block_begin(s, got, in, channels);
	while(at < size) {
		u32 left = (size - at) / unit, k = (rnd() & 3 ? rnd() % (left + 1) : left) * unit;
		adpcm_decode(table, s, got + n * channels, in + at, k, channels);
		at += k;
		n += k * 2 / channels;
	}
	return n;
}
int main(void) {
	u32 i, k, n, bad = 0, more = 0, wrong = 0, cases = 0;
	int c, code, index;
	adpcm_channel_t s[2];

	/* Toutes les lignes et tous les codes, à partir de valeurs qui touchent ou non les limites */
	adpcm_table_init(table);
	for(index = 0; index < 89; index++)
		for(code = 0; code < 256; code++)
			for(k = 0; k < 5; k++) {
				static const int16_t from[5] = {0, 32767, -32768, 30000, -30000};
				ima r = {from[k], index};
				u8 b[4] = {from[k], from[k] >> 8, index, 0}, d = code;
				adpcm_block_begin(s, got, b, 1);
				adpcm_decode(table, s, got + 1, &d, 1, 1);
				want[1] = ima_next(&r, code & 15);
				want[2] = ima_next(&r, code >> 4);
				cases++;
				wrong += got[0] != from[k] || got[1] != want[1] || got[2] != want[2] || s[0].value != r.value ||
				         s[0].line != (u32)r.index * 64;
			}
	line("Un octet, 89 lignes et 256 codes, a partir de 5 valeurs : essais ", cases);
	line("   faux : ", wrong);

	/* Blocs entiers, en morceaux */
	for(k = 0; k < 600; k++) {
		u32 size;
		c = 1 + (k & 1);
		size = 4 * c + rnd() % (k % 50 ? 300 : SIZE - 8);
		if(c == 2)
			size &= ~7;
		fill(size, k % 3);
		if(k & 4)
			in[2] = rnd() >> 8; /* numéro de ligne interdit : fichier abîmé */
		for(i = 0; i < SIZE * 2 + 16; i++)
			got[i] = 0x5a5a;
		n = ima_blocks(want, in, size, SIZE, c);
		bad += decode(size, c) != n;
		for(i = 0; i < n * c; i++)
			if(got[i] != want[i])
				break;
		bad += i < n * c;
		for(; i < SIZE * 2 + 16; i++)
			more += got[i] != 0x5a5a;
	}
	line("600 blocs en morceaux au hasard, faux : ", bad);
	line("   valeurs ecrites apres la fin : ", more);

	/* Nombre d'échantillons */
	for(bad = k = 0; k < 20000; k++) {
		u32 block = rnd() % 80, size = rnd() % 2000;
		c = rnd() % 4;
		n = 0;
		if(c >= 1 && c <= 2 && block >= 4u * c && (c == 1 || block % 8 == 0))
			n = ima_blocks(want, in, size, block, c);
		bad += adpcm_sample_count(size, block, c) != n;
	}
	line("adpcm_sample_count(), 20000 tailles, fausses : ", bad);

	COLDRUN(n, adpcm_table_init(table));
	row("table du decodeur ADPCM", n);
	for(c = 1; c <= 2; c++)
		for(k = 0; k < 2; k++) {
			fill(SIZE, k);
			for(i = 0; i < 2 && k == 0; i++) /* un son ordinaire : de petits changements */
				for(n = 0; n < SIZE; n++)
					in[n] = "\x01\x80\x19\x08\x91\x10\x08\x21"[rnd() & 7];
			adpcm_block_begin(s, got, in, c);
			COLDRUN(n, adpcm_decode(table, s, got, in, 2048, c));
			row(c == 1 ? k ? "ADPCM mono, 4096 valeurs a la limite" : "ADPCM mono, 4096 valeurs"
			           : k ? "ADPCM stereo, 4096 valeurs a la limite" : "ADPCM stereo, 4096 valeurs", n);
		}
	return 0;
}
