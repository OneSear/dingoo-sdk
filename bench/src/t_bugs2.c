/* Autres bugs : WAV, affichage, tables de couleurs, memset, polices, TGA, horloge, son, etc. (partie 6.1). */
#include "bench.h"
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/sound.h>
#include <sml/wav.h>
#include <sml/mtaudio.h>
#include <sys/time.h>
#undef malloc
#undef free
extern u32 n_live, n_badfree, n_garbage, ticks, wo_opens, wo_rate;
extern void* last_bad;
typedef struct {
	int16_t* sample_data;
	uintptr_t sample_count, sample_offset, sound_id;
	bool stereo, loop, used;
} ch_t;
extern volatile ch_t _sound_sources[16];
extern uintptr_t _sound_buffer_used[3], _sound_buffer_mixing;
extern void _sound_channel_mix(volatile ch_t*);
extern u16* _display_lut[16];
extern bool _display_lut_create_rgba5551(), _display_lut_create_rgba4444(), _display_lut_create_rgba2222(),
    _display_lut_create_rgb332();
extern void* _memset(void*, int, size_t);
extern bool _memsys_init(void);
extern void _memsys_cleanup(void);
extern void* _malloc(size_t);
extern void _free(void*);
extern void* memalign(size_t, size_t);
extern u8* _align_list;
extern bool emc_sdram_refresh_set(uintptr_t);
#define LCDN (320 * 240 * 6)
static u16 lcd[LCDN];
void* _lcd_get_frame(void) { return lcd; }
void _lcd_set_frame(void) {}
static u8 src[640 * 480 * 2 * 5];
static u8 wavb[44 + 5000 * 4];
static u8 tga[18 + 256 + 128 * 128 * 4];
static void w32(u8* p, u32 v) {
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}
static void s4(u8* p, const char* s) {
	int i;
	for(i = 0; i < 4; i++)
		p[i] = s[i];
}
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
static void wav(int ch) {
	u32 F = 5000, i, tot = 0, n = 0;
	sound_t* s;
	for(i = 0; i < sizeof wavb; i++)
		wavb[i] = 1;
	s4(wavb, "RIFF");
	w32(wavb + 4, 36 + F * ch * 2);
	s4(wavb + 8, "WAVE");
	s4(wavb + 12, "fmt ");
	w32(wavb + 16, 16);
	w32(wavb + 20, 1 | (ch << 16));
	w32(wavb + 24, 48000);
	w32(wavb + 28, 96000 * ch);
	w32(wavb + 32, (ch * 2) | (16 << 16));
	s4(wavb + 36, "data");
	w32(wavb + 40, F * ch * 2);
	s = wav_load_from_buffer(wavb, 44 + F * ch * 2);
	if(!s) {
		P("wav refuse\n");
		return;
	}
	if(!sound_play(*s, false)) {
		P("play refuse\n");
		return;
	}
	while(_sound_sources[0].used && n++ < 20) {
		_sound_buffer_used[0] = 0;
		_sound_channel_mix(&_sound_sources[0]);
		tot += _sound_buffer_used[0];
	}
	P(ch == 2 ? "WAV stereo" : "WAV mono  ");
	P(" : ");
	N(F);
	P(" trames chargees, ");
	N(tot / 2);
	P(" trames jouees\n");
}
static void flip(const char* n, u32 w, u32 h, u32 fmt) {
	display d;
	u32 i, in = 0, over = 0;
	void* r;
	for(i = 0; i < LCDN; i++)
		lcd[i] = 0xAAAA;
	for(i = 0; i < sizeof src; i++)
		src[i] = 1;
	d.width = d.stride = w;
	d.height = h;
	d.flags = fmt;
	d.buffer = src;
	d.palette = 0;
	r = display_flip(&d);
	for(i = 0; i < LCDN; i++)
		if(lcd[i] != 0xAAAA) {
			if(i < 76800)
				in++;
			else
				over++;
		}
	P("flip ");
	P(n);
	P(" : ");
	N(in * 100 / 76800);
	P(" % de l'ecran ecrit, ");
	N(over * 2);
	P(" octets hors du framebuffer");
	P(r ? "\n" : ", renvoie NULL\n");
}
static u32 mktga(int w, int h, int ident, int bpp) {
	u32 i, n = 18 + ident + w * h * (bpp >> 3);
	for(i = 0; i < 18; i++)
		tga[i] = 0;
	tga[0] = ident;
	tga[2] = 2;
	tga[12] = w;
	tga[13] = w >> 8;
	tga[14] = h;
	tga[15] = h >> 8;
	tga[16] = bpp;
	tga[17] = 0x20;
	for(i = 0; i < (u32)ident; i++)
		tga[18 + i] = 0x33;
	for(i = 0; i < (u32)(w * h); i++) {
		u8* p = tga + 18 + ident + i * (bpp >> 3);
		p[0] = 8;
		p[1] = 4;
		p[2] = 0xF8;
		if(bpp == 32)
			p[3] = 0xFF;
	}
	return n;
}
static void tgat(const char* n, int ident, int bpp) {
	u32 sz = mktga(16, 16, ident, bpp), i, ok = 0;
	gfx_texture* t = gfx_tex_load_tga_from_buffer(tga, sz);
	u16 e = (0xF8 << 8) | (4 << 3) | 1;
	for(i = 0; i < 256; i++)
		ok += ((u16*)t->address)[i] == e;
	P("TGA ");
	P(n);
	P(" : ");
	N(ok);
	P(" pixels justes sur 256\n");
}
static u32 getticks_like(void) {
	static u32 start;
	u32 now = OSTimeGet() * 10.01;
	return now - start;
}
static u32 getticks_int(void) {
	static u32 start;
	return OSTimeGet() * 10 - start;
}
int main(void) {
	u32 i, a, b, k;
	_memsys_init();
	wav(1);
	wav(2);
	flip("RGB888  ", 320, 240, DISPLAY_FORMAT_RGB888);
	flip("RGBA8888", 320, 240, DISPLAY_FORMAT_RGBA8888);
	flip("640x480 reduit, filtre lineaire", 640, 480, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	flip("640x480 reduit, sans filtre    ", 640, 480, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH);
	flip("160x120 agrandi, filtre lineaire", 160, 120, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR);
	flip("HFLIP", 320, 240, DISPLAY_FORMAT_RGB565 | DISPLAY_HFLIP);
	flip("VFLIP", 320, 240, DISPLAY_FORMAT_RGB565 | DISPLAY_VFLIP);
	flip("ROTATE", 240, 320, DISPLAY_FORMAT_RGB565 | DISPLAY_ROTATE);
	flip("160x120 non etire", 160, 120, DISPLAY_FORMAT_RGB565);
	flip("CLUT8 etire", 160, 120, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH);
	{
		volatile u16* z = (volatile u16*)0;
		u32 n = 0, own = 0, good = 0, r, g;
		for(i = 0; i < 8192; i++)
			z[i] = 0x5555;
		_display_lut_create_rgba4444();
		for(i = 0; i < 8192; i++)
			n += z[i] != 0x5555;
		for(i = 0; i < 4096; i++)
			own += _display_lut[DISPLAY_FORMAT_RGBA4444][i] != 0xAAAA;
		for(i = 0, r = 0; r < 16; r++)
			for(g = 0; g < 16; g++)
				for(b = 0; b < 16; b++, i++)
					good +=
					    z[i] == ((((r << 1) | (r >> 3)) << 11) | (((g << 2) | (g >> 2)) << 5) | ((b << 1) | (b >> 3)));
		P("table RGBA4444 : ");
		N(own);
		P(" valeurs ecrites dans sa propre table, ");
		N(n);
		P(" ecrites a partir de l'adresse 0, dont ");
		N(good);
		P(" justes sur 4096\n");
	}
	{
		volatile u16* z = (volatile u16*)0;
		u32 n = 0, own = 0, good = 0, r, g, x;
		for(i = 0; i < 8192; i++)
			z[i] = 0x5555;
		_display_lut_create_rgba2222();
		for(i = 0; i < 8192; i++)
			n += z[i] != 0x5555;
		for(i = 0; i < 256; i++)
			own += _display_lut[DISPLAY_FORMAT_RGBA2222][i] != 0xAAAA;
		for(i = 0, r = 0; r < 4; r++)
			for(g = 0; g < 4; g++)
				for(b = 0; b < 4; b++)
					for(x = 0; x < 4; x++, i++)
						good += z[i] == ((((r << 3) | (r << 1) | (r >> 1)) << 11) | (((g << 4) | (g << 2) | g) << 5) |
						                    ((b << 3) | (b << 1) | (b >> 1)));
		P("table RGBA2222 : ");
		N(own);
		P(" valeurs ecrites dans sa propre table, ");
		N(n);
		P(" ecrites a partir de l'adresse 0, dont ");
		N(good);
		P(" justes sur 256\n");
	}
	{
		u8 m[8];
		void* r;
		for(i = 0; i < 8; i++)
			m[i] = 7;
		r = _memset(m, 0x100, 8);
		P("memset(p, 0x100, 8) : renvoie ");
		P(r ? "p" : "NULL");
		P(", premier octet = ");
		N(m[0]);
		P(" (attendu 0)\n");
		r = _memset(m, -200, 8);
		P("memset(p, -200, 8)  : renvoie ");
		P(r ? "p" : "NULL");
		P(", premier octet = ");
		N(m[0]);
		P(" (attendu 56)\n");
	}
	{
		void* p = memalign(32, 100);
		u32 l;
		P("memalign(32,100) = 0x");
		outx(1, (u32)p);
		n_badfree = 0;
		l = n_live;
		_free(p);
		P(" ; free() de ce bloc : ");
		N(n_badfree);
		P(" adresse jamais allouee transmise au firmware, ");
		P((u8*)last_bad >= _align_list && (u8*)last_bad < _align_list + 4100 ? "situee dans la table interne, "
		                                                                     : "ailleurs, ");
		N(l - n_live);
		P(" bloc rendu\n");
	}
	{
		u32 l = n_live, sz = mktga(128, 128, 0, 24);
		gfx_font* f = gfx_font_load_from_buffer(tga, sz, 0);
		a = n_live;
		gfx_font_delete(f);
		P("police : ");
		N(a - l);
		P(" blocs alloues au chargement, ");
		N(n_live - l);
		P(" encore occupe(s) apres gfx_font_delete\n");
	}
	{
		static u16 fb[76800];
		display d;
		gfx_font* f;
		u32 sz = mktga(128, 128, 0, 24), c0 = 0, c1 = 0;
		d.width = d.stride = 320;
		d.height = 240;
		d.flags = DISPLAY_FORMAT_RGB565;
		d.buffer = fb;
		d.palette = 0;
		gfx_init(&d);
		f = gfx_font_load_from_buffer(tga, sz, 0);
		gfx_font_print(10, 10, f, "A");
		for(i = 0; i < 76800; i++) {
			c0 += fb[i] != 0;
			fb[i] = 0;
		}
		gfx_font_print(10, -1, f, "A");
		for(i = 0; i < 76800; i++) {
			c1 += fb[i] != 0;
			fb[i] = 0;
		}
		P("texte : caractere entier = ");
		N(c0);
		P(" pixels ; decale d'une ligne au-dessus de l'ecran = ");
		N(c1);
		P(" (attendu 56)\n");
	}
	tgat("24 bits            ", 0, 24);
	tgat("24 bits + champ ID ", 5, 24);
	tgat("32 bits            ", 0, 32);
	{
		struct timeval tv;
		u32 t[4] = {100, 214748, 214749, 300000};
		for(k = 0; k < 4; k++) {
			ticks = t[k];
			gettimeofday(&tv, 0);
			P("gettimeofday au tick ");
			N(t[k]);
			P(" : tv_sec=");
			N(tv.tv_sec);
			P(" tv_usec=");
			if(tv.tv_usec < 0) {
				P("-");
				N(-tv.tv_usec);
			} else
				N(tv.tv_usec);
			P(" (attendu ");
			N((t[k] % 100) * 10000);
			P(")\n");
		}
	}
	{
		volatile u16 *csr = (volatile u16*)0xB3010084, *cor = (volatile u16*)0xB301008C;
		*csr = 2;
		*cor = 0x30;
		bool r = emc_sdram_refresh_set(800);
		P("emc_sdram_refresh_set(800) : diviseur avant=2 apres=");
		N(*csr & 7);
		P(" RTCOR=");
		N(*cor);
		P(r ? " renvoie true\n" : " renvoie false\n");
	}
	{
		static u8 bf[64];
		wo_opens = 0;
		mtaudio_init(0, 44100);
		mtaudio_buffer_set(bf, 64, 2, 30, 48000);
		P("mtaudio : ouvert a 44100, tampon demande a 48000 -> ");
		N(wo_opens);
		P(" ouverture(s), sortie reglee a ");
		N(wo_rate);
		P("\n");
	}
	{
		volatile u32 s;
		ticks = 12345;
		WARMRUN(a, s = getticks_like());
		WARMRUN(b, s = getticks_int());
		P("formule de SDL_GetTicks : ");
		N(a);
		P(" cycles en double, ");
		N(b);
		P(" en entier\n");
	}
	n_badfree = n_garbage = 0;
	_memsys_cleanup();
	P("_memsys_cleanup : ");
	N(n_garbage);
	P(" pointeurs non initialises transmis a free()\n");
	return 0;
}
