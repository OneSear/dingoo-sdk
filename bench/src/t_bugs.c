/* Bugs de display_flip(), memcmp() et memalign() (partie 6.1).
 * NEG : appelle aussi fix16_sqrt() avec une valeur négative, ce qui ne se termine jamais. */
#include "bench.h"
#include <sml/display.h>
#include <sml/fixmath.h>
extern int memcmp(const void*, const void*, size_t);
extern void* memalign(size_t, size_t);
extern bool _memsys_init(void);
static u16 lcd[320 * 240 * 3];
void* _lcd_get_frame(void) { return lcd; }
void _lcd_set_frame(void) {}
static u8 src[320 * 240 * 4];
static u16 pal[256];
static void mode(const char* n, u32 fmt) {
	display d;
	u32 i, in = 0, over = 0;
	for(i = 0; i < 320 * 240 * 3; i++)
		lcd[i] = 0xAAAA;
	for(i = 0; i < 256; i++)
		pal[i] = 0x1234;
	for(i = 0; i < sizeof src; i++)
		src[i] = 1;
	d.width = d.stride = 320;
	d.height = 240;
	d.flags = fmt;
	d.buffer = src;
	d.palette = fmt == DISPLAY_FORMAT_CLUT8 || fmt == DISPLAY_FORMAT_CLUT4 ? pal : 0;
	display_flip(&d);
	for(i = 0; i < 320 * 240 * 3; i++)
		if(lcd[i] != 0xAAAA) {
			if(i < 76800)
				in++;
			else
				over++;
		}
	out(1, n);
	out(1, " : ");
	outu(1, in * 100 / 76800, 0);
	out(1, "% de l'ecran ecrit, ");
	outu(1, over * 2, 0);
	out(1, " octets ecrits HORS du framebuffer\n");
}
int main(void) {
	u32 p;
	_memsys_init();
	mode("RGB565", DISPLAY_FORMAT_RGB565);
	mode("CLUT8 ", DISPLAY_FORMAT_CLUT8);
	mode("CLUT4 ", DISPLAY_FORMAT_CLUT4);
	mode("RGB888", DISPLAY_FORMAT_RGB888);
	out(1, "memcmp(0x80, 0x01) ");
	out(1, memcmp("\x80", "\x01", 1) > 0 ? "> 0 (correct)\n" : "< 0 (FAUX, attendu > 0)\n");
	{
		int k;
		for(k = 0; k < 3; k++) {
			extern void* _malloc(size_t);
			_malloc(8);
			p = (u32)memalign(32, 100);
			out(1, "memalign(32,100) = 0x");
			outx(1, p);
			out(1, p < 0x1000 ? " POINTEUR INVALIDE\n" : (p & 31) ? " NON ALIGNE\n" : " ok\n");
		}
	}
#ifdef NEG
	fix16_sqrt(-65536);
	out(1, "sqrt(-1) termine\n");
#endif
	return 0;
}
