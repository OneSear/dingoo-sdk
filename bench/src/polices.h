/* Polices inventées, à la place de celles que la console range dans z:\system\font\, et dont la licence est inconnue. Elles ont les
 * mêmes noms, les mêmes tailles et la même disposition, mais leurs points et leurs largeurs sont quelconques, et se calculent : le
 * petit firmware les donne à lire sans les avoir en mémoire, et un essai connaît ainsi chaque point qu'il doit voir.
 * Chaque fichier a un en-tête de 64 octets, qui commence par « BF », puis ses caractères dans l'ordre de leurs codes : des lignes
 * d'un nombre entier d'octets, après deux octets pour la largeur quand elle change d'un caractère à l'autre. */
#ifndef POLICES_H
#define POLICES_H
#include "bench.h"

typedef struct {
	const char* name;
	u16 page; /* 0 : les codes 0 à 126, les mêmes dans toutes les pages */
	u8 height;
	u8 pitch; /* octets par ligne */
	u8 width; /* 0 : chaque caractère a la sienne */
	u32 count;
} police_t;
static const police_t polices[] = {{"ASC_16x8.bmf", 0, 16, 1, 8, 127}, {"ASC_20x10.bmf", 0, 20, 2, 10, 127},
    {"cp1250_16.bmf", 1250, 16, 2, 0, 128}, {"cp1250_20.bmf", 1250, 20, 3, 0, 128}, {"cp1251_16.bmf", 1251, 16, 2, 0, 128},
    {"cp1251_20.bmf", 1251, 20, 3, 0, 128}, {"cp1252_16.bmf", 1252, 16, 2, 0, 128}, {"cp1252_20.bmf", 1252, 20, 3, 0, 128},
    {"cp1253_16.bmf", 1253, 16, 2, 0, 128}, {"cp1253_20.bmf", 1253, 20, 3, 0, 128}, {"cp1254_16.bmf", 1254, 16, 2, 0, 128},
    {"cp1254_20.bmf", 1254, 20, 3, 0, 128}, {"cp1256_16.bmf", 1256, 16, 2, 0, 128}, {"cp1256_20.bmf", 1256, 20, 3, 0, 128},
    {"cp932_16.bmf", 932, 16, 2, 0, 11583}, {"cp932_20.bmf", 932, 20, 3, 0, 11583}, {"GBK_16x16.bmf", 936, 16, 2, 16, 23940},
    {"GBK_20x20.bmf", 936, 20, 3, 20, 23940}, {"cp949_16.bmf", 949, 16, 2, 16, 24192}, {"cp949_20.bmf", 949, 20, 3, 20, 24192},
    {"BIG5_16x16.bmf", 950, 16, 2, 16, 13973}, {"BIG5_20x20.bmf", 950, 20, 3, 20, 13973}};
#define POLICES (sizeof polices / sizeof *polices)

static u32 police_glyph(const police_t* p) { return p->pitch * p->height + (p->width ? 0 : 2); }
static u32 police_size(const police_t* p) { return 64 + p->count * police_glyph(p); }
static u32 police_noise(const police_t* p, u32 i) {
	i = (i + p->page * 0x10001u + p->height) * 0x9E3779B1u;
	return (i ^ i >> 15) * 0x85EBCA6Bu >> 11;
}
/* Octet i du fichier. Les points au-delà de la largeur d'un caractère ne sont pas à zéro : ils ne doivent pas être dessinés. */
static u8 police_byte(const police_t* p, u32 i) {
	u32 glyph = police_glyph(p), n;
	if(i < 64)
		return i < 2 ? "BF"[i] : police_noise(p, i);
	n = (i - 64) / glyph;
	if(!p->width && i - 64 - n * glyph < 2)
		return i - 64 - n * glyph ? 0 : 3 + police_noise(p, n) % (p->height - 2);
	return police_noise(p, i);
}
#endif
