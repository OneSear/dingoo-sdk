/* Outils communs aux programmes de test : appels au simulateur, affichage, nombres aléatoires, mesures.
 * Sortie 1 (stdout) : résultats des calculs, comparables avec QEMU. Sortie 2 (stderr) : durées.
 * Chaque programme est compilé avec les deux SDK. ORIGINAL est défini pour celui d'origine. */
#ifndef BENCH_H
#define BENCH_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;

#ifdef CONSOLE
/* Sur la console, sans simulateur : vitesse/banc.c fait ce qu'il peut de ces appels */
extern long console_call(long n, long a, long b, long c);
#define sc console_call
#define ALONE 0 /* d'autres applications partagent le programme, sa mémoire et son dossier */
#else
#define ALONE 1
/* Appel système, voir la liste au début de mipsim.c */
static inline long sc(long n, long a, long b, long c) {
	register long v0 asm("$2") = n;
	register long a0 asm("$4") = a;
	register long a1 asm("$5") = b;
	register long a2 asm("$6") = c;
	register long a3 asm("$7") = 0;
	asm volatile(
	    "syscall"
	    : "+r"(v0), "+r"(a3)
	    : "r"(a0), "r"(a1), "r"(a2)
	    : "memory", "$1", "$3", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi", "lo");
	return v0;
}
#endif
#define CYC() ((u32)sc(9001, 0, 0, 0))
/* Heure exacte du petit firmware (src/firmware.c), en microsecondes. Elle n'avance que pendant ses fonctions : celles qui
 * attendent, et un peu chaque lecture de l'heure. Les calculs de l'application ne durent rien. */
#define BENCH_NOW (*(volatile u32*)0xB00F0000)
#define COLD() sc(9002, 0, 0, 0)

static inline void out(int fd, const char* s) {
	u32 n = 0;
	while(s[n])
		n++;
	sc(4004, fd, (long)s, n);
}
static inline void outu(int fd, u32 v, int w) {
	char b[16];
	int i = 15;
	b[15] = 0;
	do {
		b[--i] = '0' + v % 10;
		v /= 10;
	} while(v);
	while(15 - i < w && i > 0)
		b[--i] = ' ';
	out(fd, b + i);
}
static inline void outx(int fd, u32 v) {
	char b[9];
	int i;
	for(i = 7; i >= 0; i--, v >>= 4)
		b[i] = "0123456789abcdef"[v & 15];
	b[8] = 0;
	out(fd, b);
}

/* Suite pseudo-aléatoire, toujours identique d'une exécution à l'autre */
static u32 rs_ = 0x12345678;
static inline u32 rnd(void) {
	rs_ ^= rs_ << 13;
	rs_ ^= rs_ >> 17;
	rs_ ^= rs_ << 5;
	return rs_;
}

/* Somme de contrôle (FNV-1a) */
static inline u32 crc(const void* p, u32 n) {
	const u8* b = (const u8*)p;
	u32 h = 2166136261u;
	while(n--)
		h = (h ^ *b++) * 16777619u;
	return h;
}

/* Durée de code en cycles, caches vides */
#define COLDRUN(var, code) \
	do {                   \
		u32 c0_;           \
		COLD();            \
		c0_ = CYC();       \
		code;              \
		var = CYC() - c0_; \
	} while(0)
/* Durée de code en cycles, au troisième passage : ses données sont déjà en cache */
#define WARMRUN(var, code) \
	do {                   \
		u32 c0_;           \
		COLD();            \
		code;              \
		code;              \
		c0_ = CYC();       \
		code;              \
		var = CYC() - c0_; \
	} while(0)

/* Durée d'une opération : merge.awk réunit ensuite les valeurs des deux SDK */
static inline void row(const char* n, u32 cycles) {
	out(2, "ROW|");
	out(2, n);
	out(2, "|");
	outu(2, cycles, 0);
	out(2, "\n");
}
#endif
