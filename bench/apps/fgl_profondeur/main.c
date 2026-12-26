/* 3D : triangles avec texture devant ou derrière ce qui est déjà dessiné. C'est la partie de la bibliothèque écrite en assembleur :
 * chaque image et chaque profondeur sont comparées, pixel par pixel, à ce que donne une boucle simple. Puis la recherche du
 * premier pixel visible, seule, sur des lignes de toutes les longueurs. */
#include "fgl_essai.h"
#define DESSINS 250
#define LIGNES 2500

static u16 texels[64 * 48], image2[320 * 240], prof2[320 * 240];
static fgl_texture texture = { 64, 48, 0, texels, NULL };

static int entre(int a, int b) { return a + (int)(rnd() % (u32)(b - a + 1)); }

/* Les bords avancent d'une ligne à l'autre, puis x, la profondeur, u et v d'un bord à l'autre : tout est arrondi vers zéro. */
static void triangle_simple(const fgl_vertex_t* s0, const fgl_vertex_t* s1, const fgl_vertex_t* s2) {
	const fgl_vertex_t *s[3], *t;
	int y[3], a[3][4], pas_long[4], pas_court[2][4], i, j, x, ligne, l = ecran.width;
	u32 lon[4], court[4];
	if((long long)(s0->x - s2->x) * (s1->y - s2->y) == (long long)(s0->y - s2->y) * (s1->x - s2->x))
		return;
	if(s1->y < s0->y) {
		t = s0;
		s0 = s1;
		s1 = t;
	}
	s[0] = (s2->y < s0->y ? s2 : s0);
	s[1] = (s2->y < s0->y ? s0 : (s2->y < s1->y ? s2 : s1));
	s[2] = (s2->y < s1->y ? s1 : s2);
	for(i = 0; i < 3; i++) {
		int z = (s[i]->z < 0 ? 0 : (s[i]->z > 0xFFFF ? 0xFFFF : s[i]->z));
		y[i] = s[i]->y >> 16;
		a[i][0] = s[i]->x;
		a[i][1] = (z << 15) + 0x4000;
		a[i][2] = s[i]->u << 16;
		a[i][3] = s[i]->v << 16;
	}
	if(y[0] == y[2])
		return;
	for(j = 0; j < 4; j++) {
		pas_long[j] = (a[2][j] - a[0][j]) / (y[2] - y[0]);
		pas_court[0][j] = (y[1] > y[0] ? (a[1][j] - a[0][j]) / (y[1] - y[0]) : 0);
		pas_court[1][j] = (y[2] > y[1] ? (a[2][j] - a[1][j]) / (y[2] - y[1]) : 0);
		lon[j] = a[0][j];
		court[j] = a[y[1] > y[0] ? 0 : 1][j];
	}
	i = (y[1] > y[0] ? pas_court[0][0] > pas_long[0] : a[1][0] > a[0][0]); /* le grand côté est à gauche */
	for(ligne = y[0]; ligne < y[2] && ligne < ecran.height; ligne++) {
		if(ligne >= 0) {
			u32 *g = (i ? lon : court), *d = (i ? court : lon);
			int x0 = (int)g[0] >> 16, x1 = (int)d[0] >> 16, dz = 0, du = 0, dv = 0;
			if(x1 > x0) {
				dz = (int)(d[1] - g[1]) / (x1 - x0);
				du = (int)(d[2] - g[2]) / (x1 - x0);
				dv = (int)(d[3] - g[3]) / (x1 - x0);
			}
			for(x = (x0 < 0 ? 0 : x0); x < x1 && x < l; x++) {
				u32 z = (g[1] + (u32)(x - x0) * dz) << 1 >> 16;
				if(z <= prof2[ligne * l + x]) {
					prof2[ligne * l + x] = z;
					image2[ligne * l + x] =
						texels[((int)(g[3] + (u32)(x - x0) * dv) >> 16) * texture.width + ((int)(g[2] + (u32)(x - x0) * du) >> 16)];
				}
			}
		}
		for(j = 0; j < 4; j++) {
			lon[j] += pas_long[j];
			court[j] += pas_court[ligne >= y[1]][j];
		}
	}
}

/* Ce qui est déjà dessiné : rien, n'importe quoi, un plan, ou presque tout devant ; avec quelques pixels à part */
static void prepare(int sorte, int base) {
	int i, l = ecran.width, px = entre(-300, 300), py = entre(-300, 300), rare = entre(3, 200);
	for(i = 0; i < l * ecran.height; i++) {
		int d = (sorte == 0 ? 0xFFFF : sorte == 1 ? (int)(rnd() & 0xFFFF) : sorte == 2 ? base >> 1 : base + ((i % l * px + i / l * py) >> 2) + (int)(rnd() & 3));
		if(sorte > 1 && rnd() % rare == 0)
			d = (rnd() & 1 ? 0xFFFF : (int)(rnd() & 0xFFFF));
		prof_[GARDE + i] = prof2[i] = (d < 0 ? 0 : d > 0xFFFF ? 0xFFFF : d);
		zone_[GARDE + i] = image2[i] = FOND;
	}
}

static void dessins(const char* nom, int largeur, int hauteur) {
	fgl_vertex_t v[3];
	int n, i, faux = 0, hors;
	u32 c, total = 0;
	efface(largeur, hauteur, 0xFFFF);
	for(n = 0; n < DESSINS && !faux; n++) {
		int base = rnd() & 0xFFFF, etendue = rnd() % 4, plat = rnd() % 3;
		prepare(rnd() % 5, base);
		for(i = 0; i < 3; i++) {
			int x = (etendue == 3 ? entre(-3000, 3000) : entre(-20, largeur + 20)), y = (etendue == 3 ? entre(-3000, 3000) : entre(-20, hauteur + 20));
			if(etendue == 0 && i) { /* petit */
				x = (v[0].x >> 16) + entre(-12, 12);
				y = (v[0].y >> 16) + entre(-12, 12);
			}
			v[i] = sommet((x << 16) + (rnd() & 0xFFFF), (y << 16) + (rnd() & 0xFFFF), 0xFFFF, rnd() & 63, rnd() % 48);
			v[i].z = (plat == 0 ? entre(-0x2000, 0x12000) : plat == 1 ? base + entre(-0x800, 0x800) : base);
		}
		c = CYC();
		fgl_draw_array(FGL_TRIANGLES, v, 3);
		total += CYC() - c;
		triangle_simple(&v[0], &v[1], &v[2]);
		faux = (memcmp(zone_ + GARDE, image2, largeur * hauteur * 2) || memcmp(prof_ + GARDE, prof2, largeur * hauteur * 2) ? n + 1 : 0);
	}
	hors = dehors(0xFFFF);
	sprintf(texte_, "le dessin %d est different, %d pixels hors de l'image", faux, hors);
	dit(nom, !(faux | hors), texte_);
	sprintf(texte_, "fgl : %s", nom);
	row(texte_, total);
}

/* const u16* _fgl_hidden(premier, fin, profondeur, pas) : le premier pixel, caché, est suivi de combien d'autres ? */
extern const uint16_t* _fgl_hidden(const uint16_t*, const uint16_t*, uint32_t, uint32_t);
static void caches(void) {
	int n, i, faux = 0;
	for(n = 0; n < LIGNES && !faux; n++) {
		int l = (rnd() % 16 ? entre(1, 300) : entre(1, 20000)), rare = entre(8, 3000), marge = 1 << entre(1, 12);
		const u16 *p = prof_ + entre(0, 20), *e = p + l, *r = p, *q;
		u32 z = rnd(), fin = rnd(), pas = (n % 4 ? (u32)(int)(((long long)fin - z) / l) : (u32)((int)rnd() >> entre(8, 16))), y = z;
		for(i = 0; i < l; i++, y += pas) {
			int d = (int)(y >> 16) - 1 - (int)(rnd() % marge);
			if(rnd() % rare == 0)
				d = (y >> 16) + (rnd() & 1);
			((u16*)p)[i] = (d < 0 ? 0 : d > 0xFFFF ? 0xFFFF : d);
		}
		y = z;
		do {
			r++;
			y += pas;
		} while(r != e && *r < (y >> 16));
		q = _fgl_hidden(p, e, z, pas);
		if(q != r)
			faux = n + 1;
	}
	sprintf(texte_, "la ligne %d est differente", faux);
	dit("recherche du premier pixel visible", !faux, texte_);
}

int main() {
	int i;
	for(i = 0; i < 64 * 48; i++)
		texels[i] = rnd();
	fgl_disable(FGL_TRANSFORM);
	fgl_disable(FGL_CLIP);
	efface(100, 80, 0xFFFF); /* fgl_enable(FGL_DEPTH_TEST) ne fait rien sans image de profondeur */
	fgl_enable(FGL_DEPTH_TEST);
	fgl_enable(FGL_TEXTURE_2D);
	fgl_texture_bind(&texture);
	fgl_color_set(0xFFFF);
	dessins("image de 100x80", 100, 80);
	dessins("image de 1000x8", 1000, 8);
	dessins("image de 7x500", 7, 500);
	caches();
	return 0;
}
