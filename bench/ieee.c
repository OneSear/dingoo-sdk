/* ieee : refait sur l'ordinateur les calculs flottants de t_float2.c et compte ceux qui s'écartent de la norme.
 * Usage : ieee fichier [fichier...] */
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "src/float_ops.h"

static const char* NAMES[OPS] = {"float  a+b",          "float  a-b",          "float  a*b", "float  a/b",
                                 "float  comparaisons", "double a+b",          "double a-b", "double a*b",
                                 "double a/b",          "double comparaisons", "(int)float", "(double)float",
                                 "(int)double",         "(float)double",       "(float)int", "(double)int"};

static bool is_float(int op) { return op < 4 || op == 13 || op == 14; }
static bool is_double(int op) { return (op >= 5 && op < 9) || op == 11 || op == 15; }

/* même résultat, en bits ; tous les NaN se valent */
static bool same(int op, num_t a, num_t b) {
	if((is_float(op) && isnan(a.f) && isnan(b.f)) || (is_double(op) && isnan(a.d) && isnan(b.d)))
		return true;
	return a.u[0] == b.u[0] && a.u[1] == b.u[1];
}
/* conversion en int que le C ne définit pas : NaN ou valeur hors limites */
static bool undefined(int op, num_t x) {
	double v = op == 10 ? x.f : x.d;
	return (op == 10 || op == 12) && !(v > -2147483649.0 && v < 2147483648.0);
}
/* résultat dénormalisé, ou égal au plus petit nombre normal */
static bool tiny(int op, num_t r) {
	return (is_float(op) && fabsf(r.f) <= FLT_MIN) || (is_double(op) && fabs(r.d) <= DBL_MIN);
}
static void print(bool wide, num_t v) {
	if(wide)
		printf("%08x%08x", v.u[1], v.u[0]);
	else
		printf("%08x", v.u[0]);
}

int main(int ac, char** av) {
	for(int i = 1; i < ac; i++) {
		long n[OPS] = {0}, wrong[OPS] = {0}, small[OPS] = {0}, undef[OPS] = {0};
		calc_t c, first[OPS];
		FILE* f = fopen(av[i], "rb");
		if(!f) {
			perror("ieee");
			return 2;
		}
		while(fread(&c, sizeof c, 1, f) == 1 && c.op < OPS) {
			num_t r = calc(c.op, c.x, c.y);
			n[c.op]++;
			if(undefined(c.op, c.x))
				undef[c.op]++;
			else if(!same(c.op, c.r, r)) {
				if(!wrong[c.op]++)
					first[c.op] = c;
				small[c.op] += tiny(c.op, r);
			}
		}
		fclose(f);
		printf("%s\n", av[i]);
		for(int op = 0; op < OPS; op++) {
			printf("  %-20s %5ld calculs, faux=%ld", NAMES[op], n[op], wrong[op]);
			if(undef[op])
				printf(", sans resultat defini=%ld", undef[op]);
			if(wrong[op]) {
				bool wide = (op >= 5 && op < 10) || op == 12 || op == 13;
				c = first[op];
				printf(", dont resultats minuscules=%ld ; premier : ", small[op]);
				print(wide, c.x);
				printf(" et ");
				print(wide, c.y);
				printf(" donnent ");
				print(is_double(op), c.r);
				printf(" au lieu de ");
				print(is_double(op), calc(op, c.x, c.y));
			}
			printf("\n");
		}
	}
	return 0;
}
