/* Autres bugs : affichage, memset, polices, TGA, horloge, sortie audio, etc. (partie 6.1). */
#include "bench.h"
#include <sml/display.h>
#include <sml/graphics.h>
#include <sml/mtaudio.h>
#include <sys/time.h>
#undef malloc
#undef free
extern u32 n_live, n_badfree, n_garbage, ticks, wo_opens, wo_rate;
extern void* last_bad;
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
static u8 tga[18 + 256 + 128 * 128 * 4];
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
static void flip(const char* n, u32 w, u32 h, u32 fmt) {
	static u16 palette[256];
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
	d.palette = palette;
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
int main(void) {
	u32 i, a, k;
	_memsys_init();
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
		if(n_badfree)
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
#ifdef ORIGINAL
			N((t[k] % 100) * 10000);
#else
			/* un pas du système dure 328 / 32 768 s, et l'heure est comptée par pas de 5 microsecondes */
			N((u32)(t[k] * 10250000ull / 1024 % 1000000));
			P(", a 6 pres");
#endif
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
	n_badfree = n_garbage = 0;
	_memsys_cleanup();
	P("_memsys_cleanup : ");
	N(n_garbage);
	P(" pointeurs jamais initialises transmis a free()\n");
	return 0;
}
