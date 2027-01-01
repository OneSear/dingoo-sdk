/* MikMod : des morceaux fabriqués au hasard, avec toutes les commandes du lecteur, toutes les formes d'enveloppes, de boucles et
 * de sons, dans tous les modes de mélange. Un chargeur d'essai les construit directement dans la mémoire de MikMod : les
 * commandes des formats IT, S3M, XM, MOD, MED, ULT et OKT s'y trouvent mélangées. La somme de contrôle du son de chaque morceau
 * est la même sur un PC, où les mêmes morceaux ont été joués avec les contrôles de débordement du compilateur. */
#ifndef PC
#include "bench.h"
#include <dingoo/ucos2.h>
#endif
#include <mikmod.h>
#include <stdlib.h>
#include <string.h>

/* Ce que MikMod ne montre qu'à ses chargeurs : mikmod_internals.h */
typedef struct MLOADER {
	struct MLOADER* next;
	CHAR *type, *version;
	BOOL (*Init)(void), (*Test)(void), (*Load)(BOOL);
	void (*Cleanup)(void);
	CHAR* (*LoadTitle)(void);
} MLOADER;
extern MODULE of;
extern UWORD unioperands[];
extern void UniReset(void), UniWriteByte(UBYTE), UniWriteWord(UWORD), UniNewline(void);
extern UBYTE* UniDup(void);
extern BOOL AllocPositions(int), AllocPatterns(void), AllocTracks(void), AllocInstruments(void), AllocSamples(void);
enum { NOTE = 1, INSTRUMENT_, PTEFFECTF = 18, S3MEFFECTA, KEYOFF = 28, VOLEFFECTS = 30, FILTERS = 54, ITEFFECTS0, MEDSPEED = 57, LAST = 62 };

static unsigned seed;
static int draw(int n) { return seed = seed * 1103515245 + 12345, (seed >> 16) % n; }
static int often(int percent) { return draw(100) < percent; }
static unsigned check(unsigned h, const void* p, int n) { /* somme de contrôle, par mots */
	const unsigned* w = p;
	for(n >>= 2; n > 0; n--)
		h = (h << 7 | h >> 25) * 16777619 ^ *w++;
	return h;
}

static BOOL h_init(void) { return 1; }
static BOOL h_test(void) { return 1; }
static void h_cleanup(void) {}
static CHAR* h_title(void) { return 0; }

static void envelope(UBYTE* flags, UBYTE* points, UBYTE* sustain, UBYTE* sustain_end, UBYTE* loop, UBYTE* loop_end, ENVPT* p, int max) {
	int i, at = 0, n = *points = often(3) ? 0 : 1 + draw(ENVPOINTS);
	*flags = draw(8);
	n += !n;
	*sustain = draw(n), *sustain_end = *sustain + draw(n - *sustain);
	*loop = draw(n), *loop_end = *loop + draw(n - *loop);
	for(i = 0; i < n; i++) {
		p[i].pos = at, p[i].val = draw(max + 1);
		at += draw(4) ? 1 + draw(20) : draw(2);
	}
}

static void one_row(void) {
	static const int rare[] = {KEYOFF, VOLEFFECTS, FILTERS, ITEFFECTS0, MEDSPEED}; /* celles-ci comptent double */
	int n = often(60) ? 1 + draw(3) : 0;
	if(often(25))
		UniWriteByte(NOTE), UniWriteByte(often(95) ? 24 + draw(72) : draw(256));
	if(often(25))
		UniWriteByte(INSTRUMENT_), UniWriteByte(often(95) ? draw(of.numins) : draw(256));
	while(n--) {
		int c = often(85) ? 3 + draw(LAST - 3) : rare[draw(5)], v = often(50) ? draw(256) : draw(2) ? draw(16) : draw(16) << 4;
		if(c == VOLEFFECTS)
			UniWriteByte(c), UniWriteByte(draw(8)), UniWriteByte(v);
		else if(unioperands[c] == 2)
			UniWriteByte(c), UniWriteWord(c == MEDSPEED ? draw(2) ? draw(300) : v : v << 8 | draw(256));
		else if(c != FILTERS) {
			if((c == PTEFFECTF || c == S3MEFFECTA) && !often(10)) /* F : la vitesse 0 arrête le morceau */
				v |= 1;
			UniWriteByte(c);
			if(unioperands[c])
				UniWriteByte(v);
		}
	}
}

static BOOL h_load(BOOL curious) {
	int i, k, r;
	(void)curious;
	of.modtype = strdup("hasard");
	of.numchn = 1 + draw(draw(3) ? 8 : 32);
	of.numvoices = of.numchn + draw(33);
	of.numpat = 1 + draw(4), of.numpos = 1 + draw(6), of.reppos = draw(of.numpos);
	of.numins = of.numsmp = 1 + draw(6);
	of.flags = draw(0x800) & ~UF_INST;
	if(!(of.flags & UF_XMPERIODS))
		of.flags &= ~UF_LINEAR;
	if(often(70))
		of.flags |= UF_INST;
	of.initspeed = 1 + draw(draw(2) ? 6 : 31), of.inittempo = 32 + draw(of.flags & UF_HIGHBPM ? 400 : 224);
	of.initvolume = draw(3) ? 128 : draw(129);
	of.numtrk = of.numpat * of.numchn;
	for(i = 0; i < of.numchn; i++) {
		of.panning[i] = often(10) ? PAN_SURROUND : draw(256);
		of.chanvol[i] = draw(4) ? 64 : draw(65);
	}
	if(!AllocPositions(of.numpos) || !AllocPatterns() || !AllocTracks() || !AllocSamples())
		return 0;
	for(i = 0; i < of.numpos; i++)
		of.positions[i] = often(95) ? draw(of.numpat) : 255;
	for(i = 0; i < of.numpat; i++)
		of.pattrows[i] = 1 + draw(draw(3) ? 16 : 64);
	for(i = 0; i < of.numsmp; i++) {
		SAMPLE* s = &of.samples[i];
		s->flags = s->inflags = draw(4) << 4 | draw(16) & 5; /* 16 bits, avec signe, différences */
		s->flags &= ~32, s->inflags &= ~32;
		s->length = often(95) ? 1 + draw(draw(2) ? 64 : 1500) : 0;
		s->loopstart = draw(s->length + 1), s->loopend = s->loopstart + draw(s->length - s->loopstart + 1);
		if(often(70) && s->loopend > s->loopstart)
			s->flags |= SF_LOOP;
		s->flags |= draw(4) << 9 | draw(2) << 12 | draw(2) << 13; /* aller et retour, à l'envers, côté, départ à la boucle */
		s->panning = draw(256), s->volume = draw(65), s->globvol = draw(3) ? 64 : draw(65);
		s->speed = of.flags & UF_XMPERIODS ? draw(256) : 4000 + draw(30000);
		s->vibflags = draw(2), s->vibtype = draw(4), s->vibsweep = draw(256), s->vibdepth = draw(64), s->vibrate = draw(64);
		s->seekpos = draw(1000);
	}
	if(of.flags & UF_INST) {
		if(!AllocInstruments())
			return 0;
		for(i = 0; i < of.numins; i++) {
			INSTRUMENT* d = &of.instruments[i];
			for(k = 0; k < INSTNOTES; k++) {
				d->samplenumber[k] = often(95) ? draw(of.numsmp) : draw(300);
				d->samplenote[k] = draw(3) ? k : draw(INSTNOTES);
			}
			d->flags = draw(4), d->nnatype = draw(4), d->dca = draw(3), d->dct = draw(4);
			d->globvol = draw(3) ? 64 : draw(65), d->volfade = draw(2) ? draw(1000) : draw(65536), d->panning = draw(256);
			d->pitpansep = draw(65), d->pitpancenter = draw(INSTNOTES), d->rvolvar = draw(2) * draw(101), d->rpanvar = draw(2) * draw(101);
			envelope(&d->volflg, &d->volpts, &d->volsusbeg, &d->volsusend, &d->volbeg, &d->volend, d->volenv, 256);
			envelope(&d->panflg, &d->panpts, &d->pansusbeg, &d->pansusend, &d->panbeg, &d->panend, d->panenv, 255);
			envelope(&d->pitflg, &d->pitpts, &d->pitsusbeg, &d->pitsusend, &d->pitbeg, &d->pitend, d->pitenv, 64);
		}
	}
	for(i = 0; i < of.numtrk; i++) {
		UniReset();
		for(r = 0; r < of.pattrows[i / of.numchn]; r++)
			one_row(), UniNewline();
		if(!(of.tracks[i] = UniDup()))
			return 0;
	}
	return 1;
}
static MLOADER loader = {0, "hasard", "hasard", h_init, h_test, h_load, h_cleanup, h_title};

/* Le contenu du fichier : des sons tirés au hasard, plutôt doux */
static SBYTE sounds[8192];
static long place;
static BOOL f_seek(struct MREADER* r, long o, int whence) { (void)r; place = whence == SEEK_SET ? o : whence == SEEK_CUR ? place + o : (long)sizeof sounds + o; return 0; }
static long f_tell(struct MREADER* r) { (void)r; return place; }
static BOOL f_read(struct MREADER* r, void* d, size_t n) {
	(void)r;
	memset(d, 0, n);
	if(place >= 0 && place + n <= sizeof sounds)
		memcpy(d, sounds + place, n), place += n;
	return 1;
}
static int f_get(struct MREADER* r) { unsigned char c; f_read(r, &c, 1); return c; }
static BOOL f_eof(struct MREADER* r) { (void)r; return place >= (long)sizeof sounds; }
static MREADER reader = {f_seek, f_tell, f_read, f_get, f_eof};

static const struct { const char* name; int mode, rate, reverb; } modes[] = {
	{"16 bits, 2 voies, lisse", DMODE_16BITS | DMODE_STEREO | DMODE_INTERP, 22050, 0},
	{"16 bits, 2 voies", DMODE_16BITS | DMODE_STEREO, 22050, 0},
	{"16 bits, 1 voie", DMODE_16BITS, 22050, 0},
	{"16 bits, 1 voie, lisse", DMODE_16BITS | DMODE_INTERP, 11025, 0},
	{"8 bits, 2 voies", DMODE_STEREO, 44100, 0},
	{"8 bits, 1 voie, lisse", DMODE_INTERP, 22050, 0},
	{"surround", DMODE_16BITS | DMODE_STEREO | DMODE_SURROUND, 22050, 0},
	{"surround, lisse", DMODE_16BITS | DMODE_STEREO | DMODE_SURROUND | DMODE_INTERP, 22050, 0},
	{"cotes echanges, echo", DMODE_16BITS | DMODE_STEREO | DMODE_REVERSE, 22050, 8},
	{"1 voie, echo", DMODE_16BITS, 22050, 15},
	{"qualite, 16 bits, 2 voies", DMODE_16BITS | DMODE_STEREO | DMODE_HQMIXER, 22050, 0},
	{"qualite, 1 voie, lisse", DMODE_16BITS | DMODE_HQMIXER | DMODE_INTERP, 22050, 0},
	{"qualite, 8 bits, echo", DMODE_STEREO | DMODE_HQMIXER | DMODE_SURROUND, 22050, 6},
};
enum { MODES = sizeof modes / sizeof *modes };

static void start(int mode) {
	md_mode = modes[mode].mode | DMODE_SOFT_MUSIC | DMODE_SOFT_SNDFX;
	md_mixfreq = modes[mode].rate, md_reverb = modes[mode].reverb, md_device = 0;
	md_volume = 128, md_musicvolume = 128, md_pansep = 128;
	MikMod_Init("");
}
/* Joue un morceau. Rend la somme de contrôle de son son, ou 1 s'il est refusé */
static int refused;
static unsigned song(unsigned number, int blocks) {
	static SBYTE sound[2048] __attribute__((aligned(16)));
	MODULE* m;
	unsigned sum = 0;
	int i;
	seed = number * 2654435761u;
	for(i = 0; i < (int)sizeof sounds; i++)
		sounds[i] = (i ? sounds[i - 1] : 0) + draw(25) - 12;
	place = 0;
	srand(number);
	m = Player_LoadGeneric(&reader, draw(3) ? 64 : 1 + draw(16), 1);
	if(!m)
		return refused++, 1;
	m->wrap = draw(2), m->loop = draw(2), m->fadeout = draw(2);
	Player_Start(m);
	for(i = 0; i < blocks; i++) {
		ULONG n = VC_WriteBytes(sound, sizeof sound);
		sum = check(sum, sound, n);
		if(i % 8 == 7)
			switch(draw(8)) {
			case 0: Player_NextPosition(); break;
			case 1: Player_PrevPosition(); break;
			case 2: Player_SetPosition(draw(m->numpos + 1)); break;
			case 3: Player_SetVolume(draw(129)); break;
			case 4: Player_SetSpeed(1 + draw(31)); break;
			case 5: Player_ToggleMute(MUTE_INCLUSIVE, (SLONG)draw(4), (ULONG)(4 + draw(8))); break;
			}
	}
	Player_Stop();
	Player_Free(m);
	return sum;
}

#ifndef PC
int main(void) {
	int mode, i;
	MikMod_RegisterDriver(&drv_nos);
	MikMod_RegisterLoader(&loader);
	for(mode = 0; mode < MODES; mode++) {
		unsigned sum = 0;
		start(mode);
		refused = 0;
		for(i = 0; i < 12; i++) {
			unsigned s = song(mode * 1000 + i, 24);
			sum = check(sum, &s, 4);
		}
		MikMod_Exit();
		OSTimeDly(1); /* sans appel au système, le petit firmware croirait que l'application attend sans fin */
		out(2, modes[mode].name), out(2, " : 12 morceaux, "), outu(2, refused, 0), out(2, " refuses, somme "), outx(2, sum), out(2, "\n");
	}
	return 0;
}
#endif
