/* Ce que promet sml/scale.h, écrit simplement : quels points de l'image font chaque point de la destination, et comment */
#ifndef MODELE_SCALE_H
#define MODELE_SCALE_H
#include "bench.h"

/* Mélange de deux couleurs, chaque composante à part. ONE : a seule. HALF : la moyenne, arrondie vers le haut. QUARTER : trois
 * quarts de a, arrondis vers le haut, et un quart de b, arrondi vers le bas. HALVES : la moitié de a, arrondie vers le bas, et celle
 * de b, arrondie vers le haut : c'est ainsi que les images de 8 bits sont élargies ou rétrécies. */
enum { ONE, QUARTER, HALF, HALVES };
static u32 blend(int way, u32 a, u32 b) {
	static const u8 shift[3] = {11, 5, 0}, mask[3] = {31, 63, 31};
	u32 i, r = 0;
	for(i = 0; i < 3; i++) {
		u32 x = a >> shift[i] & mask[i], y = b >> shift[i] & mask[i];
		r |= (way == ONE ? x : way == HALF ? (x + y + 1) >> 1 : way == HALVES ? (x >> 1) + ((y + 1) >> 1) : x - (x >> 2) + (y >> 2)) << shift[i];
	}
	return r;
}
/* Les largeurs que scale.h sait lisser */
static bool scale_known(u32 sw, u32 dw) {
	return sw == dw || (sw * 2 == dw && sw % 32 == 0) || (sw * 3 == dw * 2 && sw % 32 == 0) || (sw * 4 == dw * 3 && sw % 48 == 0) ||
	       (sw * 5 == dw * 4 && sw % 64 == 0) || (sw * 5 == dw * 6 && sw % 96 == 0) || (sw * 6 == dw * 7 && sw % 112 == 0) ||
	       (sw * 4 == dw * 5 && sw % 80 == 0);
}
/* Les points *a et *b d'une ligne de sw points qui font le point x d'une ligne de dw points, et leur mélange */
static int scale_point(u32 sw, u32 dw, u32 x, bool linear, u32* a, u32* b) {
	static const u8 w23[3][3] = {{0, 0, ONE}, {0, 1, HALF}, {1, 1, ONE}};
	static const u8 w34[4][3] = {{0, 0, ONE}, {1, 0, QUARTER}, {1, 2, QUARTER}, {2, 2, ONE}};
	static const u8 w45[5][3] = {{0, 0, ONE}, {1, 0, QUARTER}, {1, 2, HALF}, {2, 3, QUARTER}, {3, 3, ONE}};
	static const u8 w65[5][3] = {{0, 1, QUARTER}, {1, 2, QUARTER}, {2, 3, HALF}, {4, 3, QUARTER}, {5, 4, QUARTER}};
	static const u8 w76[6][3] = {{0, 1, QUARTER}, {1, 2, QUARTER}, {2, 3, HALF}, {3, 4, HALF}, {5, 4, QUARTER}, {6, 5, QUARTER}};
	static const u8 w54[4][3] = {{0, 1, QUARTER}, {1, 2, HALF}, {2, 3, HALF}, {4, 3, QUARTER}};
	const u8* w;
	if(sw == dw || !linear) { /* le point sous le centre, position de départ et pas en 16.16, arrondis vers le bas */
		u32 step = (sw << 16) / dw;
		*a = *b = sw == dw ? x : ((step >> 1) + x * step) >> 16;
		return ONE;
	}
	if(sw * 2 == dw) { /* le dernier point d'une ligne est son propre voisin */
		*a = x / 2;
		*b = *a + 1 < sw ? *a + 1 : *a;
		return x & 1 ? HALF : ONE;
	}
	w = sw * 3 == dw * 2 ? w23[x % 3] : sw * 4 == dw * 3 ? w34[x % 4] : sw * 5 == dw * 4 ? w45[x % 5] : sw * 5 == dw * 6 ? w65[x % 5] :
	    sw * 6 == dw * 7 ? w76[x % 6] : w54[x % 4];
	x = sw * 3 == dw * 2 ? x / 3 * 2 : sw * 4 == dw * 3 ? x / 4 * 3 : sw * 5 == dw * 4 ? x / 5 * 4 : sw * 5 == dw * 6 ? x / 5 * 6 :
	    sw * 6 == dw * 7 ? x / 6 * 7 : x / 4 * 5;
	*a = x + w[0];
	*b = x + w[1];
	return w[2];
}
/* Les lignes *a et *b d'une image de sl lignes qui font la ligne y d'une destination de dl lignes, et leur mélange. Lissée : la
 * dernière copie d'une ligne répétée est la moyenne de ses voisines, et une ligne qui n'est pas montrée est mélangée à celle
 * d'avant. */
static int scale_row(u32 sl, u32 dl, u32 y, bool linear, u32* a, u32* b) {
	u32 step = dl == sl ? 0x10000 : (sl << 16) / dl, pos = (dl == sl ? 0 : (step - linear) >> 1) + y * step, next = (pos + step) >> 16;
	*a = pos >> 16;
	*b = *a + 1;
	if(!linear || step == 0x10000)
		return ONE;
	if(step > 0x10000)
		return (y + 1 == dl ? sl : next) > *b ? HALF : ONE;
	return y && y + 1 < dl && (pos - step) >> 16 == *a && next == *b ? HALF : ONE;
}
/* La ligne y d'une image lissée est-elle seulement mélangée à celle d'avant ? Celle d'avant est alors à redonner avec elle : le premier
 * mélange y est encore. */
static bool scale_mixed(u32 sl, u32 dl, u32 y) {
	u32 i, a, b;
	for(i = 0; sl > dl && i < dl; i++)
		if(scale_row(sl, dl, i, true, &a, &b) == HALF && b == y)
			return true;
	return false;
}
#endif
