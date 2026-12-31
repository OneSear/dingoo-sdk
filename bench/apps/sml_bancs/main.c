/* La mémoire vive de la console a quatre bancs, et chacun ne garde ouverte que la dernière page employée : l'option -b du
 * simulateur compte le temps que prend chaque changement de page. Durée des copies, dans un même banc ou d'un banc à l'autre, d'un
 * décor qui remplit l'image, puis de display_flip() pour chaque sorte d'image. Celle de l'écran est d'abord à sa place habituelle,
 * dans le même banc que le tas, puis dans la mémoire de la sortie télé, dans le banc du firmware : les mêmes points doivent arriver
 * aux deux endroits. */
#include "bench.h"
#include "ecran.h"
#include <stdlib.h>
#include <string.h>
#include <dingoo/cache.h>
#include <sml/graphics.h>
#include <SDL.h>
#define SMOOTH (DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR)

static const struct {
	const char* name;
	u32 width, height, flags;
} images[] = {
	{"RGB565 320x240", 320, 240, DISPLAY_FORMAT_RGB565},
	{"CLUT8 320x240", 320, 240, DISPLAY_FORMAT_CLUT8},
	{"ABGR1555 320x240", 320, 240, DISPLAY_FORMAT_ABGR1555},
	{"RGBA8888 320x240", 320, 240, DISPLAY_FORMAT_RGBA8888},
	{"RGB565 320x224", 320, 224, DISPLAY_FORMAT_RGB565},
	{"RGB565 320x224, lisse", 320, 224, DISPLAY_FORMAT_RGB565 | SMOOTH},
	{"CLUT8 320x224, lisse", 320, 224, DISPLAY_FORMAT_CLUT8 | SMOOTH},
	{"RGB565 256x224", 256, 224, DISPLAY_FORMAT_RGB565},
	{"CLUT8 256x224", 256, 224, DISPLAY_FORMAT_CLUT8},
	{"RGB565 256x224, etire", 256, 224, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH},
	{"RGB565 256x224, lisse", 256, 224, DISPLAY_FORMAT_RGB565 | SMOOTH},
	{"CLUT8 256x224, lisse", 256, 224, DISPLAY_FORMAT_CLUT8 | SMOOTH},
	{"ABGR1555 256x224, lisse", 256, 224, DISPLAY_FORMAT_ABGR1555 | SMOOTH},
	{"RGB565 240x160, lisse", 240, 160, DISPLAY_FORMAT_RGB565 | SMOOTH},
	{"CLUT8 160x144, lisse", 160, 144, DISPLAY_FORMAT_CLUT8 | SMOOTH},
	{"CLUT8 160x120, etire", 160, 120, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH},
	{"RGB565 240x320, tourne", 240, 320, DISPLAY_FORMAT_RGB565 | DISPLAY_ROTATE}};
#define COUNT (sizeof images / sizeof images[0])
static u32 cycles[2][COUNT], sums[2][COUNT];

static void both(const char* name, u32 a, u32 b) {
	out(2, "ROW|");
	out(2, name);
	out(2, "|");
	outu(2, a, 0);
	out(2, "|");
	outu(2, b, 0);
	out(2, "\n");
}

/* ---- Copies : la source est froide, la destination aussi ---- */
static u8 inner[IMAGE + 4096]; /* dans l'application, donc dans un autre banc que l'image de l'écran */
static u32 copy(u8* d, const u8* s, u32 n) {
	u32 c;
	memcpy(d, s, 64);
	__dcache_writeback_all();
	c = CYC();
	memcpy(d, s, n);
	c = CYC() - c;
	if(memcmp(d, s, n))
		out(2, "FAUX : copie\n");
	return c;
}
/* Loin de la destination, à 4096 octets près : elles ne se disputent pas les mêmes voies du cache */
static u8* place(u8* p) { return (u8*)((((u32)p + 2047) & ~4095u) + 2048); }
static void copies(void) {
	static const struct {
		const char* name;
		u32 size;
	} list[] = {{"memcpy() de 4 Ko", 4096}, {"memcpy() de 8 Ko", 8192}, {"memcpy() de 16 Ko", 16384}, {"memcpy() de 64 Ko", 65536},
	            {"memcpy() de 144 Ko", 147456}};
	u8 *heap = malloc(IMAGE + 4096), *near = place(heap), *other = place(inner), *screen = _lcd_get_frame();
	u32 i;
	for(i = 0; i < 147456; i += 4)
		*(u32*)(near + i) = *(u32*)(other + i) = rnd();
	out(2, "Copie dans un meme banc, puis d'un banc a l'autre :\n");
	for(i = 0; i < sizeof list / sizeof list[0]; i++)
		both(list[i].name, copy(screen, near, list[i].size), copy(screen, other, list[i].size));
	free(heap);
}

/* ---- Un décor de 320x240 points, par SML puis par SDL ---- */
static void scenery(void) {
	display* d = display_create(320, 240, 320, DISPLAY_FORMAT_RGB565, NULL, NULL);
	SDL_Surface *to = SDL_CreateRGBSurface(SDL_SWSURFACE, 320, 240, 16, 0xF800, 0x7E0, 0x1F, 0),
	            *from = SDL_CreateRGBSurface(SDL_SWSURFACE, 320, 240, 16, 0xF800, 0x7E0, 0x1F, 0);
	gfx_texture* t = gfx_init(d) ? gfx_tex_allocate(320, 240) : NULL;
	u32 i, c;
	if(!t || !from || !to || to->pitch != 640) {
		out(2, "FAUX : decor\n");
		return;
	}
	for(i = 0; i < IMAGE; i += 4)
		*(u32*)((u8*)t->address + i) = *(u32*)((u8*)from->pixels + i) = rnd();
	__dcache_writeback_all();
	c = CYC();
	gfx_tex_draw(0, 0, t);
	row("gfx_tex_draw(), RGB565 320x240", CYC() - c);
	SDL_BlitSurface(from, NULL, to, NULL); /* SDL prépare sa copie la première fois */
	__dcache_writeback_all();
	c = CYC();
	SDL_BlitSurface(from, NULL, to, NULL);
	row("SDL_BlitSurface(), RGB565 320x240", CYC() - c);
	if(memcmp(d->buffer, t->address, IMAGE) || memcmp(to->pixels, from->pixels, IMAGE))
		out(2, "FAUX : points du decor\n");
	gfx_tex_delete(t);
	gfx_term();
	SDL_FreeSurface(from);
	SDL_FreeSurface(to);
	display_delete(d);
}

/* ---- display_flip() ---- */
static void draw(display* d, u32 n) {
	u32 i;
	for(i = 0; i < n; i += 4)
		*(u32*)((u8*)d->buffer + i) = rnd();
}
static u32 flip(display* d) {
	u32 c = CYC();
	display_flip(d);
	return CYC() - c;
}
static void show(u32 moved) {
	u32 i, k, fixed;
	__dcache_writeback_all();
	_lcd_set_frame();
	fixed = CYC();
	__dcache_writeback_all();
	_lcd_set_frame();
	fixed = CYC() - fixed;
	rs_ = 1; /* les mêmes images aux deux endroits */
	for(i = 0; i < COUNT; i++) {
		u32 format = images[i].flags & 15, n;
		display* d = display_create(images[i].width, images[i].height, 0, images[i].flags, NULL, NULL);
		if(!d) {
			out(2, "FAUX : display_create()\n");
			continue;
		}
		n = d->stride * d->height * (format == DISPLAY_FORMAT_CLUT8 ? 1 : format == DISPLAY_FORMAT_RGBA8888 ? 4 : 2);
		for(k = 0; k < 256 && d->palette; k++)
			((u16*)d->palette)[k] = rnd();
		draw(d, n);
		flip(d); /* le noir autour de l'image n'est dessiné qu'une fois */
		draw(d, n);
		cycles[moved][i] = flip(d) - fixed;
		sums[moved][i] = crc(_lcd_get_frame(), IMAGE);
		display_delete(d);
	}
}

int main(void) {
	u32 i, old = (u32)_lcd_get_frame(), wrong = 0;
	copies();
	scenery();
	if(!screen_find()) {
		out(2, "FAUX : la variable du firmware n'est pas trouvee\n");
		return 1;
	}
	show(0);
	screen_set(screen_room + IMAGE);
	if((u32)_lcd_get_frame() != screen_room + IMAGE)
		out(2, "FAUX : _lcd_get_frame()\n");
	show(1);
	screen_set(old);
	out(2, "display_flip(), l'image de l'ecran a sa place, puis dans le banc du firmware :\n");
	for(i = 0; i < COUNT; i++) {
		both(images[i].name, cycles[0][i], cycles[1][i]);
		wrong += sums[0][i] != sums[1][i];
	}
	out(2, wrong ? "FAUX : images differentes\n" : "Images identiques aux deux endroits : ok\n");
	return 0;
}
