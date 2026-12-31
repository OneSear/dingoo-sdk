/* Mémoire ou fichier refusé, un à la fois : MikMod, modplay et Tremor, sans SDL_mixer. */
#define u8 bench_u8 /* modplay a les siens */
#define u16 bench_u16
#define u32 bench_u32
#include "pannes.h"
#undef u8
#undef u16
#undef u32
#include <stdio.h>
#include <mikmod.h>
#include <modplay/modplay.h>
#include <tremor/ivorbisfile.h>

static char son[4096];
static int mikmod_seul(void) {
	MODULE* m;
	int bon;
	MikMod_RegisterAllDrivers();
	MikMod_RegisterAllLoaders();
	md_mode = DMODE_16BITS | DMODE_STEREO | DMODE_SOFT_MUSIC;
	bon = !MikMod_Init("");
	if(bon) {
		m = Player_Load("test.mod", 16, 0);
		bon = m != NULL;
		if(m) {
			Player_Start(m);
			bon = Player_Active();
			charge(son, VC_WriteBytes((SBYTE*)son, sizeof(son)));
			MikMod_Update();
			Player_Free(m);
		}
	}
	MikMod_Exit();
	return bon;
}
static int modplay_seul(void) {
	static MODFILE m;
	int bon;
	MODFILE_Init(&m);
	MODFILE_SetFormat(&m, 22050, 2, 16, TRUE);
	bon = MODFILE_Load("test.mod", &m) >= 0;
	if(bon) {
		MODFILE_Start(&m);
		m.mixingbuf = (void*)son;
		m.mixingbuflen = 1024;
		MODFILE_Player(&m);
		charge(son, 1024);
		MODFILE_Stop(&m);
	}
	MODFILE_Free(&m);
	return bon;
}
static int tremor_seul(void) {
	OggVorbis_File v;
	FILE* f = fopen("t.ogg", "rb");
	int i, bon, lus, partie;
	if(!f)
		return 0;
	if(ov_open(f, &v, NULL, 0)) {
		fclose(f);
		return 0;
	}
	bon = ov_info(&v, -1) && ov_comment(&v, -1);
	for(i = 0; i < 3; i++) {
		bon &= (i < 2 || !ov_pcm_seek(&v, 5000)) && (lus = ov_read(&v, son, sizeof(son), &partie)) > 0;
		if(bon)
			charge(son, lus);
	}
	ov_clear(&v);
	return bon;
}

int main(int argc, char** argv) {
	pannes_sans = 1; /* du silence remplace ce qui manque */
	pannes("MikMod", mikmod_seul, 2);
	pannes("modplay", modplay_seul, 1);
	pannes_sans = 2; /* un paquet qui ne peut pas être décodé est sauté */
	pannes("Tremor", tremor_seul, 13);
	return 0;
}
