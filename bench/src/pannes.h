/* Refuse une demande à la fois : la première, puis la deuxième, jusqu'à ce que la fonction essayée n'en fasse plus autant. Elle
 * ne doit alors ni planter, ni rien garder, ni dire qu'elle a réussi avec des données fausses, et réussir dès que plus rien n'est
 * refusé. « carte » : la carte est retirée, donc tous les accès aux fichiers qui suivent échouent, comme avec le vrai firmware.
 * L'application est liée avec APP_LD_<nom>, qui fait passer les demandes de toutes les bibliothèques par les fonctions __wrap_
 * ci-dessous. */
#ifndef PANNES_H
#define PANNES_H
#include "memoire.h"
#include <stdlib.h>
#include <string.h>
#include <dingoo/audio.h>
#include <dingoo/fsys.h>
#include <dingoo/ucos2.h>

enum { MEMOIRE, SEMAPHORE, TACHE, SON, FICHIER, LECTURE, ECRITURE, CARTE, SORTES };
static const char* const pannes_noms[SORTES] = {"memoire", "semaphore", "tache", "sortie audio", "fichier", "lecture", "ecriture",
	"carte"};
static volatile int pannes_sorte = -1, pannes_rang, pannes_vues[SORTES + 1], pannes_retiree;
static void* volatile pannes_adresse; /* de qui a fait la demande refusée */
static int pannes_tenus[SORTES]; /* sauf pour la mémoire, que memory() compte */
static u32 pannes_somme;
static int pannes_sans; /* la fonction essayée réussit exprès sans ce qui manque : 1, dans un fichier ; 2, en mémoire aussi */
/* À appeler avec ce que la fonction essayée a chargé : quand elle rend 1, la somme doit être celle d'un essai sans refus. */
static void __attribute__((unused)) charge(const void* p, u32 n) { pannes_somme = pannes_somme * 31 + crc(p, n) + n; }

static int refuse(int sorte, void* adresse) {
	if(++pannes_vues[sorte] != pannes_rang || sorte != pannes_sorte)
		return 0;
	pannes_adresse = adresse;
	return 1;
}
static int refuse_fichier(int sorte, void* adresse) {
	if(refuse(CARTE, adresse))
		pannes_retiree = 1;
	return refuse(sorte, adresse) || pannes_retiree;
}

#define ENVELOPPE(type, nom, parametres, arguments, refuse, sorte, refus, reussi)   \
	extern type __real_##nom parametres;                                        \
	type __wrap_##nom parametres {                                              \
		type r;                                                             \
		if(refuse(sorte, __builtin_return_address(0)))                      \
			return refus;                                               \
		r = __real_##nom arguments;                                         \
		if(reussi)                                                          \
			pannes_tenus[sorte]++;                                      \
		return r;                                                           \
	}
/* Le bloc est rempli : ce que la fonction essayée n'a pas pu lire ne doit pas s'y retrouver par chance, laissé par l'essai d'avant */
extern void* __real__malloc(size_t);
void* __wrap__malloc(size_t n) {
	void* r = refuse(MEMOIRE, __builtin_return_address(0)) ? NULL : __real__malloc(n);
	return r ? memset(r, 0xAA, n) : NULL;
}
ENVELOPPE(void*, _realloc, (void* p, size_t n), (p, n), refuse, n ? MEMOIRE : SORTES, NULL, 0) /* realloc(p, 0) rend la mémoire */
ENVELOPPE(void*, calloc, (size_t n, size_t t), (n, t), refuse, MEMOIRE, NULL, 0)
ENVELOPPE(void*, memalign, (size_t a, size_t n), (a, n), refuse, MEMOIRE, NULL, 0)
ENVELOPPE(OS_EVENT*, OSSemCreate, (uint16_t n), (n), refuse, SEMAPHORE, NULL, r != NULL)
ENVELOPPE(uint8_t, OSTaskCreate, (void (*f)(void*), void* d, OS_STK* s, uint8_t p), (f, d, s, p), refuse, TACHE, 70, 0) /* 70 : trop de
	tâches */
ENVELOPPE(void*, waveout_open, (waveout_args* a), (a), refuse, SON, NULL, r != NULL)
ENVELOPPE(void*, fsys_fopen, (const char* n, const char* m), (n, m), refuse_fichier, FICHIER, NULL, r != NULL)
ENVELOPPE(int, fsys_fread, (void* p, size_t t, size_t n, FSYS_FILE* f), (p, t, n, f), refuse_fichier, LECTURE, 0, 0)
ENVELOPPE(int, fsys_fwrite, (const void* p, size_t t, size_t n, FSYS_FILE* f), (p, t, n, f), refuse_fichier, ECRITURE, 0, 0)
ENVELOPPE(int, fsys_fseek, (FSYS_FILE* f, long int d, int o), (f, d, o), refuse_fichier, SORTES, -1, 0)

/* Sans la carte, le vrai firmware se dit à la fin de chaque fichier, au début aussi, et en erreur. Il ne dit rien, par contre,
 * d'une lecture ou d'une écriture qui a échoué. */
extern int __real_fsys_feof(FSYS_FILE*), __real_fsys_ferror(FSYS_FILE*), __real_fsys_ftell(FSYS_FILE*);
int __wrap_fsys_feof(FSYS_FILE* f) { return pannes_retiree || __real_fsys_feof(f); }
int __wrap_fsys_ferror(FSYS_FILE* f) { return pannes_retiree || __real_fsys_ferror(f); }
int __wrap_fsys_ftell(FSYS_FILE* f) { return pannes_retiree ? 0 : __real_fsys_ftell(f); }

extern OS_EVENT* __real_OSSemDel(OS_EVENT*, uint8_t, uint8_t*);
OS_EVENT* __wrap_OSSemDel(OS_EVENT* e, uint8_t option, uint8_t* erreur) {
	pannes_tenus[SEMAPHORE]--;
	return __real_OSSemDel(e, option, erreur);
}
extern int __real_waveout_close(waveout_inst*);
int __wrap_waveout_close(waveout_inst* w) {
	pannes_tenus[SON]--;
	return __real_waveout_close(w);
}
extern int __real_fsys_fclose(void*);
int __wrap_fsys_fclose(void* f) {
	pannes_tenus[FICHIER]--;
	return __real_fsys_fclose(f);
}

static void pannes_faute(int sorte, int rang) {
	out(2, ", "), out(2, pannes_noms[sorte]), out(2, " "), outu(2, rang, 0), out(2, " demande en ");
	outx(2, (u32)pannes_adresse), out(2, " ;");
}

static int pannes_essai(int (*f)(void)) {
	int i, bon;
	for(i = 0; i <= SORTES; i++)
		pannes_vues[i] = 0;
	pannes_somme = 0;
	bon = f();
	pannes_retiree = 0;
	return bon;
}

/* f() rend 1 si tout a marché. pas : une demande de mémoire sur combien est refusée, pour les plus longues. Une trentaine de
 * lectures et de retraits de la carte suffisent, répartis du début à la fin. */
static void pannes(const char* nom, int (*f)(void), int pas) {
	static void* premier;
	int sorte, rang, i, bon, refus, supportes, faux, avant[SORTES], entre[SORTES];
	u32 memoire, somme;
	for(i = premier ? 40 : 0; i < 40; i++) { /* malloc() ne découpe ses pages qu'après 32 petits blocs, qui comptent autrement */
		free(premier);
		premier = malloc(8);
	}
	out(2, nom);
	out(2, " :");
	pannes_sorte = -1;
	if(!pannes_essai(f) || !pannes_essai(f)) /* ce que la première fois garde exprès n'est pas une perte */
		out(2, " FAUX, meme sans refus");
	somme = pannes_somme;
	for(i = 0; i < SORTES; i++)
		entre[i] = i == MEMOIRE ? pas : i < LECTURE ? 1 : pannes_vues[i] / 30 + 1;
	for(sorte = 0; sorte < SORTES; sorte++) {
		refus = supportes = faux = 0;
		for(rang = 1;; rang += entre[sorte]) {
			OSTimeDly(1); /* le petit firmware arrête une application qui calcule sans jamais attendre */
			memoire = memory();
			for(i = 0; i < SORTES; i++)
				avant[i] = pannes_tenus[i];
			pannes_rang = rang;
			pannes_sorte = sorte;
			supportes += bon = pannes_essai(f);
			pannes_sorte = -1;
			if(pannes_vues[sorte] < rang) {
				supportes--; /* rien n'a été refusé cette fois */
				break;
			}
			refus++;
			if(bon && pannes_somme != somme && pannes_sans < (sorte < LECTURE ? 2 : 1)) {
				faux++;
				out(2, "\n   donnees fausses"), pannes_faute(sorte, rang);
			}
			if(memory() != memoire) {
				faux++;
				out(2, "\n   "), outu(2, memory() - memoire, 0), out(2, " octets perdus"), pannes_faute(sorte, rang);
			}
			for(i = 1; i < SORTES; i++)
				if(pannes_tenus[i] != avant[i]) {
					faux++;
					out(2, "\n   "), out(2, pannes_noms[i]), out(2, " perdu"), pannes_faute(sorte, rang);
				}
			if(!pannes_essai(f) || pannes_somme != somme) {
				faux++;
				out(2, "\n   ne remarche plus"), pannes_faute(sorte, rang);
			}
		}
		if(!refus)
			continue;
		out(2, " "), out(2, pannes_noms[sorte]), out(2, " "), outu(2, refus, 0);
		if(supportes)
			out(2, " dont "), outu(2, supportes, 0), out(2, " sans effet");
		out(2, faux ? " FAUX" : " ok");
		out(2, sorte < SORTES - 1 ? "," : "");
	}
	out(2, "\n");
}
#endif
