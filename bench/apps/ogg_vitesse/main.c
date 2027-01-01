/* Vitesse et exactitude de Tremor : transformée seule sur des valeurs au hasard, petits fichiers aux réglages tirés au hasard (voies,
 * tailles de bloc, courbes, couplage, fenêtres mal assorties, son trop fort), puis t.ogg lu par morceaux de toutes tailles. Les sommes
 * attendues viennent de la version d'avant, sauf pour ordre_un.ogg, où elle lisait hors d'un tableau. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>

extern void mdct_backward(int n, ogg_int32_t* in, ogg_int32_t* out);

static void check(const char* name, u32 got, u32 want) {
	out(2, name);
	if(got == want)
		out(2, "  ok\n");
	else
		out(2, "  FAUX (obtenu "), outx(2, got), out(2, ", attendu "), outx(2, want), out(2, ")\n");
}

/* Lit tout le fichier par morceaux de "size" octets, ou de taille au hasard : somme de contrôle */
static u32 samples, opening, reading;
static u32 play(const char* name, int size) {
	static char buffer[8192];
	OggVorbis_File vf;
	FILE* f = fopen(name, "rb");
	u32 h = 2166136261u, start = CYC();
	int got, stream, k;
	samples = reading = 0;
	if(!f || ov_open(f, &vf, NULL, 0))
		return 0;
	opening = CYC() - start;
	for(;;) {
		start = CYC();
		got = ov_read(&vf, buffer, size ? size : rnd() % sizeof buffer + 64, &stream);
		reading += CYC() - start;
		if(got <= 0)
			break;
		for(k = 0; k < got; k++)
			h = (h ^ (u8)buffer[k]) * 16777619u;
		samples += got / 2 / ov_info(&vf, -1)->channels;
	}
	ov_clear(&vf);
	return h;
}

int main(void) {
	static ogg_int32_t block[8192];
	static const struct {
		const char *name, *text;
		u32 sum;
	} file[] = {
		{ "trois_voies.ogg", "Trois voies, blocs de 256 et 2048", 0x49e01c2d },
		{ "couplage.ogg", "Voies couplees, blocs de 256", 0xb5d525c9 },
		{ "fort.ogg", "Son trop fort, blocs de 512 et 4096", 0x215cab5d },
		{ "six_voies.ogg", "Six voies, blocs de 128 et 512", 0x43964df7 },
		{ "longs_blocs.ogg", "Blocs de 256 et 8192", 0x12bd7220 },
		{ "ordre_un.ogg", "Courbe a un seul coefficient", 0x80f96e8e },
	};
	u32 h = 0, i, n, pass, time[2] = { 0, 0 }, first[2];
	for(n = 64; n <= 8192; n *= 2)
		for(pass = 0; pass < 4; pass++) {
			for(i = 0; i < n / 2; i++)
				block[i] = (int)rnd() >> (3 + 6 * pass);
			i = CYC();
			mdct_backward(n, block, block);
			i = CYC() - i;
			if(n == 256 || n == 2048)
				time[n == 2048] += i / 4;
			h = h * 31 + crc(block, n * 4);
		}
	check("Transformee de 64 a 8192 valeurs", h, 0xb65ea969);
	for(i = 0; i < sizeof file / sizeof *file; i++) {
		check(file[i].text, play(file[i].name, 4096), file[i].sum);
		if(i == 2 || i == 4)
			first[i == 4] = opening;
	}
	check("t.ogg par morceaux au hasard", play("t.ogg", 0), 0x50706d4d);
	check("t.ogg par blocs de 4096 octets", play("t.ogg", 4096), 0x50706d4d);
	row("transformee de 256 valeurs", time[0]);
	row("transformee de 2048 valeurs", time[1]);
	row("ouverture de t.ogg", opening);
	row("ouverture, blocs de 4096, fenetre calculee", first[0]);
	row("ouverture, blocs de 8192, fenetre calculee", first[1]);
	row("t.ogg, un echantillon stereo", reading / samples);
	return 0;
}
