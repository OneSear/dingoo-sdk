/* Copies et remplissages de SDL, avec le memcpy du SDK ou avec la version réécrite (parties 3.1 et A.6).
 * Le choix se fait à l'édition de liens : start.o ou start_fast.o. */
#include "bench.h"
#include "SDL.h"
static u16 dst[320 * 240] __attribute__((aligned(32))), src[320 * 240] __attribute__((aligned(32)));
int main(void) {
	u32 i, c1, c2, c3, c4;
	SDL_Surface *d, *s, *t;
	SDL_Rect r = {100, 100, 0, 0}, r2 = {40, 40, 200, 100};
	for(i = 0; i < 76800; i++)
		src[i] = (rnd() & 7) < 3 ? 0xF81F : rnd();
	d = SDL_CreateRGBSurfaceFrom(dst, 320, 240, 16, 640, 0xF800, 0x07E0, 0x1F, 0);
	s = SDL_CreateRGBSurfaceFrom(src, 320, 240, 16, 640, 0xF800, 0x07E0, 0x1F, 0);
	t = SDL_CreateRGBSurfaceFrom(src, 32, 32, 16, 640, 0xF800, 0x07E0, 0x1F, 0);
	if(!d || !s || !t) {
		out(2, "surface\n");
		return 1;
	}
	COLDRUN(c1, SDL_UpperBlit(s, 0, d, 0));
	r.x = r.y = 100;
	WARMRUN(c2, (r.x = 100, r.y = 100, SDL_UpperBlit(t, 0, d, &r)));
	SDL_SetColorKey(t, SDL_SRCCOLORKEY, 0xF81F);
	WARMRUN(c3, (r.x = 100, r.y = 100, SDL_UpperBlit(t, 0, d, &r)));
	COLDRUN(c4, SDL_FillRect(d, &r2, 0x1234));
	out(1, "crc=");
	outx(1, crc(dst, sizeof dst));
	out(1, "\n");
	out(2, "SDL opaque 320x240 : ");
	outu(2, c1, 0);
	out(2, " | opaque 32x32 : ");
	outu(2, c2, 0);
	out(2, " | colorkey 32x32 : ");
	outu(2, c3, 0);
	out(2, " | FillRect 200x100 : ");
	outu(2, c4, 0);
	out(2, "\n");
	return 0;
}
