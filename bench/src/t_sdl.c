/* SDL : copies et remplissages (parties 3.1 et A.6), horloge (partie 4). */
#include "bench.h"
#include "SDL.h"
#include <dingoo/jz4740.h>
extern u32 os_time, os_delayed;
extern void SDL_StartTicks(void);
static u16 dst[320 * 240] __attribute__((aligned(32))), src[320 * 240] __attribute__((aligned(32)));
int main(void) {
	u32 i, c1, c2, c3, c4, c5, wrong = 0, worst = 0;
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
	/* Le compteur qui fait les ticks, arrêté au début de l'un d'eux. Seul le SDK corrigé le lit. */
	REG_TCU_TCSR(0) = TCU_TCSR_RTC_EN;
	REG_TCU_TDFR(0) = 327;
	REG_TCU_TER = 1;
	/* Un tick dure 10,01 ms. Vérifié sur 30 jours pour l'horloge, sur 10 minutes pour les attentes. */
	SDL_StartTicks();
	for(os_time = 0; os_time < 258900000; os_time += 12347)
		wrong += SDL_GetTicks() != os_time * 1001ull / 100;
	for(i = 1; i < 600000; i += i < 5000 ? 1 : 37) {
		u32 us, off;
		os_time = os_delayed = 0;
		SDL_Delay(i);
		us = os_time * 10010 + os_delayed * 1000;
		off = us > i * 1000 ? us - i * 1000 : i * 1000 - us;
		if(off > worst)
			worst = off;
	}
	out(1, "SDL_GetTicks() : ");
	outu(1, wrong, 0);
	out(1, " fausses ; SDL_Delay(), erreur la plus grande en us : ");
	outu(1, worst, 0);
	out(1, "\n");
	REG_TCU_TCNT(0) = 100;
	WARMRUN(c5, (os_time = 123456, SDL_GetTicks()));
	row("SDL, copie opaque 320x240", c1);
	row("SDL, copie opaque 32x32", c2);
	row("SDL, copie transparente 32x32", c3);
	row("SDL, remplissage 200x100", c4);
	row("SDL_GetTicks()", c5);
	return 0;
}
