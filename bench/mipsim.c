/* mipsim : simulateur MIPS32 R1 (little-endian) qui compte les cycles du JZ4740.
 *
 * Usage : mipsim [options] programme
 *   -f N   cycles pour charger une ligne de cache (40 par défaut, hypothèse)
 *   -w N   cycles pour réécrire une ligne de cache (36 par défaut, hypothèse)
 *   -b     compte aussi le temps que perd la mémoire vive quand l'application change de page dans un même banc : voir price()
 *   -m N   cycles avant de pouvoir lire le résultat d'une multiplication (4 par défaut)
 *   -n N   arrête le programme après N instructions
 *   -c     comme sur la console : sépare le contenu du cache de données de celui de la mémoire vive, et arrête le programme
 *          s'il lit ou écrit là où il n'y a pas de mémoire, à l'adresse 0 par exemple
 *   -d     ignore pref, sauf pref 30
 *   -l     comme sur la console : l'écran est actif et le contrôleur DMA fait les transferts que demandent ses registres.
 *          L'envoi d'une image à l'écran (canal 0) prend 5 ms, durée supposée, comptée en cycles : il n'avance pas quand
 *          l'application dort. SDL peut donc attendre ici un envoi qui serait fini sur la console : dans le contrôle des
 *          instructions SIMD, la vidéo YV12 passe ainsi de 2,9 à 6,1 ms.
 *   -p     affiche à la fin le temps passé dans les 25 fonctions les plus longues
 *   -P N   pareil, pour N fonctions
 *   -s F   ajoute à ce profil les fonctions d'un second programme : l'application que le premier lance
 *   -z N   vide le cache de données toutes les N instructions en moyenne, au hasard et sans compter de temps, comme quand une
 *          interruption ou une autre tâche prend toute la place : ce que fait le programme ne doit pas en dépendre
 *   -x 1   comme avec un firmware qui n'aurait pas mis en marche l'unité MXU
 *   -x 2   comme avec un firmware qui ne garderait pas les registres de MXU quand il passe d'une tâche à l'autre
 *   -k N   nombre que renvoie l'appel 9018 : un même programme peut ainsi faire plusieurs essais, un par lancement
 *
 * Durée des instructions : manuel de programmation du JZ4740, section 2.3.
 * Caches : 16 Ko chacun, 4 voies, lignes de 32 octets, LRU, write-back. Avec -c, le cache d'instructions garde ce qu'il a lu :
 * du code modifié sans vider les caches n'est pas vu. L'instruction cache agit sur une ligne des deux caches.
 * MXU, les instructions SIMD de la puce : voir la fonction mxu().
 * L'instruction pause, qui ne fait rien sur la console, dit que le programme attend : l'interruption demandée par l'appel 9010
 * arrive tout de suite.
 * Coprocesseur 0 : registres de la TLB et instructions tlbwi, tlbwr, tlbr et tlbp. Les adresses de 0x04000000 à 0x7fffffff
 * passent par la TLB. Config7 : le bit 1 vide la prédiction de branchement.
 * Erreurs du programme (adresse mal alignée ou sans mémoire, division par zéro, instruction inconnue...) : elles arrêtent le
 * simulateur tant que rien n'est écrit en 0x80000000 et en 0x80000180. Ensuite elles mènent là, comme sur la console : voir
 * error(). L'instruction eret en revient.
 * Chien de garde : quand il arrive au bout, le programme reprend à l'adresse donnée par l'appel 9017, comme une console qui
 * redémarre.
 *
 * Appels système : exit (4001) et write (4004), comme sous Linux, plus ceux du banc :
 *   9001  renvoie le nombre de cycles écoulés
 *   9002  vide les caches et la prédiction de branchement
 *   9005  réécrit tout le cache de données, comme __dcache_writeback_all()
 *   9006  remet le profil à zéro
 *   9007  copie des octets comme le DMA, en mémoire vive et sans passer par le cache
 *   9008  renvoie le nombre d'accès aux registres d'une autre largeur que celle prévue par le manuel, puis le remet à zéro
 *   9009  donne une valeur à un registre après un certain nombre de cycles, comme le matériel à la fin d'un travail. Plusieurs
 *         demandes peuvent attendre : la plus ancienne passe toujours la première
 *   9010  appelle une fonction après un certain nombre d'instructions, comme une interruption, ou dès que l'application reprend
 *         la main si le troisième paramètre n'est pas nul. $27 contient l'adresse où reprendre
 *   9011  à chaque écriture à une adresse, recopie ce que d'autres contiennent à ce moment-là. Reçoit cette adresse, et une
 *         liste de paires : adresse à lire, copie
 *   9012  renvoie le nombre de cycles passés dans l'application, c'est-à-dire entre 0x806c0000 et 0x82000000 : le programme du
 *         banc est ailleurs
 *   9013  compte aussi ce que fait le programme du banc comme du temps de l'application (1), ou non (0)
 *   9014  comme les interruptions et les changements de tâche du firmware, sans compter de temps : garde les registres de MXU,
 *         de xr1 à xr16, dans 16 mots (1), ou leur redonne ces valeurs (0)
 *   9015  renvoie 1 si une application peut se servir de MXU, donc sans l'option -x
 *   9016  arrête le simulateur avec le message de la dernière erreur du programme, comme si rien ne l'avait reçue
 *   9017  adresse où reprendre quand le chien de garde redémarre la console
 *   9018  renvoie le nombre donné par l'option -k
 */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef int32_t s32;
typedef uint64_t u64;
typedef int64_t s64;
#define MASK 0x03ffffffu
static uint8_t* mem;
static u32 R[32], HI, LO, pc, npc;
static u64 cyc, icount, rdy[32], mdu, bus_free;
static u32 T_FILL = 40, T_WB = 36, MDU_LAT = 4;
static uint8_t* ram; /* contenu de la mémoire vive avec l'option -c, mem étant alors ce que voit le processeur */
static u32 bad_width;
static int no_prefetch; /* option -d */
static int lcd;         /* option -l */
static int old_mxu;     /* option -x */
static u32 emptied;     /* option -z */
static struct {
	u32 a, v;
	u64 when;
} later[64]; /* appel 9009 */
static u32 later_in, later_out;
static u32 handler;       /* appel 9010 */
static u64 alarm = ~0ull; /* nombre d'instructions où l'appeler */
static int alarm_in_app;  /* attend-on pour cela que l'application ait la main ? */
static u32 watched, watch_list, watch_count; /* appel 9011 */
#define IN_APPLICATION(p) ((p) - 0x806c0000u < 0x82000000u - 0x806c0000u)
static u64 in_app;    /* appel 9012 */
static int count_all; /* appel 9013 */
static int profile;
static u64 budget = 3000000000ull, limit;
static u32 number; /* option -k */

typedef struct {
	u32 tag[128][4];
	uint8_t valid[128][4], dirty[128][4];
	u64 lru[128][4];
	u64 ready[128][4]; /* moment où une ligne chargée en avance par pref devient utilisable */
} cache_t;
static cache_t D, I;
/* Option -c : le cache d'instructions garde ce qu'il a lu en mémoire vive. Du code écrit sans vider les caches reste donc
 * l'ancien, comme sur la console. */
static uint8_t Idata[128][4][32];
static const uint8_t* iline;
static u32 lastline = ~0u;
/* Registres du coprocesseur 0 et table des adresses virtuelles (TLB) : 32 entrées de deux pages chacune */
static u32 cp0[32];
static struct {
	u32 hi, lo[2], mask;
} tlb[32];
static u64 tick;
static struct {
	u32 pc, target;
	int ctr;
} btb[64];

static void die(const char* m, u32 a) {
	fflush(stdout);
	if((pc & 3) || pc < 0x1000)
		fprintf(stderr, "jump to %08x, ra=%08x\n", pc, R[31]);
	fprintf(stderr, "SIM ERROR: %s pc=%08x arg=%08x insn=%08x\n", m, pc, a, *(u32*)(mem + (pc & MASK)));
	exit(99);
}

/* Les registres des périphériques, en 0x10000000, sont dans mem à la même place que le début de la mémoire vive. Les 64 premiers
 * Ko de celle-ci sont donc rangés plus haut : xlat() y mène. */
#define LOW 0x03ff0000u
static jmp_buf trapped;
static struct {
	const char* message;
	u32 arg, pc;
} fault; /* la dernière erreur, pour l'appel 9016 */
static u32 slot; /* la dernière instruction qui suit un branchement */
static u64 slot_at;
/* Une erreur du programme, avec son numéro et l'adresse fautive (manuel du MIPS32, volume III). BadVAddr, EntryHi et Context ne
 * changent que pour une erreur d'adresse. Dans une interruption ou une autre erreur (Status.EXL à 1), EPC et Cause.BD gardent leur
 * valeur, et tout mène en 0x80000180. */
enum { MOD = 1, TLBL, TLBS, ADEL, ADES, SYS = 8, BP, RI, CPU, OV, TR };
static void error(u32 code, u32 vector, u32 va, const char* m, u32 a) {
	if(cp0[12] & 2)
		vector = 0x180;
	if(!*(u32*)((ram ? ram : mem) + LOW + vector))
		die(m, a);
	fault.message = m;
	fault.arg = a;
	fault.pc = pc;
	if(!(cp0[12] & 2)) {
		u32 after = slot == pc && icount - slot_at <= 1;
		cp0[14] = pc - 4 * after;
		cp0[13] = (cp0[13] & 0x7fffffffu) | after << 31;
	}
	cp0[13] = (cp0[13] & ~0x3000007cu) | (code & 31) << 2 | (code >> 8) << 28; /* numéro du coprocesseur, pour CPU */
	if(code <= ADES)
		cp0[8] = va;
	if(code <= TLBS) {
		cp0[10] = (va & 0xffffe000u) | (cp0[10] & 0xff);
		cp0[4] = (cp0[4] & 0xff800000u) | (va >> 13 << 4);
	}
	cp0[12] |= 2;
	pc = 0x80000000u + vector;
	longjmp(trapped, 1);
}

/* Chien de garde (manuel du JZ4740, chapitre du TCU) : il compte à partir de TCNT et redémarre la console quand il atteint TDR. Les
 * bits 3 à 5 de TCSR divisent son horloge, prise ici à 32 768 Hz. Le bit 16 de TSR l'arrête. */
static u64 reset_at = ~0ull;
static u32 reset_to; /* appel 9017 */
static void watchdog(void) {
	u32 control = *(uint16_t*)(mem + 0x200c), steps = (*(uint16_t*)(mem + 0x2000) - *(uint16_t*)(mem + 0x2008)) & 0xffff;
	reset_at = ~0ull;
	limit = budget;
	if(mem[0x2004] & 1 && control & 7 && !(mem[0x201e] & 1)) {
		reset_at = cyc + ((u64)steps << 2 * (control >> 3 & 7)) * (336000000 / 32768);
		limit = icount;
	}
}

/* Option -b. D'après son réglage, lu dans le firmware, la mémoire vive a quatre bancs de 8 Mo, et chacun garde ouverte la dernière
 * page de 2 Ko employée. T_FILL et T_WB sont le prix dans cette page ; en ouvrir une prend 3 cycles de la mémoire, et en fermer une
 * autre avant, 3 de plus. Le rafraîchissement ferme toutes les pages, tous les 1984 cycles, et en prend 12. Un cycle de la mémoire
 * en vaut 3 du processeur. Ce que lit et écrit le petit firmware du banc garde le même prix. */
static int banks;
static u32 price(u32 a, u32 cycles) {
	static u32 open[4];
	static u64 refresh;
	u64 now = bus_free > cyc ? bus_free : cyc;
	u32 *page = open + (a >> 23 & 3), wanted = 1 + (a >> 11 & 4095);
	if(!banks || !IN_APPLICATION(pc))
		return cycles;
	if(now >= refresh) {
		refresh = now + 3 * 1984;
		memset(open, 0, sizeof open);
		cycles += 3 * 12;
	}
	if(*page != wanted)
		cycles += *page ? 3 * 6 : 3 * 3;
	*page = wanted;
	return cycles;
}
/* La ligne qui doit quitter le cache */
static inline u32 victim(u32 set, int w) { return D.tag[set][w] << 12 | set << 5; }
static inline void bus_fill(u32 a) {
	cyc = (cyc > bus_free ? cyc : bus_free) + price(a, T_FILL);
	bus_free = cyc;
}
static inline int look(cache_t* c, u32 a, int* way) {
	u32 set = (a >> 5) & 127, tag = a >> 12;
	for(int w = 0; w < 4; w++)
		if(c->valid[set][w] && c->tag[set][w] == tag) {
			c->lru[set][w] = ++tick;
			*way = w;
			return 1;
		}
	int v = 0;
	for(int w = 0; w < 4; w++) {
		if(!c->valid[set][w]) {
			v = w;
			break;
		}
		if(c->lru[set][w] < c->lru[set][v])
			v = w;
	}
	*way = v;
	return 0;
}
/* Option -c : une ligne qui quitte le cache est réécrite en mémoire vive, mais seulement si elle a été modifiée */
static inline void leave(u32 set, int w) {
	if(ram && D.valid[set][w]) {
		u32 a = (D.tag[set][w] << 12 | set << 5) & MASK;
		if(D.dirty[set][w])
			memcpy(ram + a, mem + a, 32);
		else
			memcpy(mem + a, ram + a, 32);
	}
}
static inline void dacc(u32 a, int wr) {
	int w;
	u32 set = (a >> 5) & 127;
	if(a >> 29 == 5) { /* adresse sans cache : registres */
		if(bus_free > cyc)
			cyc = bus_free;
		cyc += T_FILL / 2;
		while(later_out != later_in && cyc >= later[later_out % 64].when) {
			*(u32*)(mem + (later[later_out % 64].a & MASK)) = later[later_out % 64].v;
			later_out++;
		}
		return;
	}
	if(!look(&D, a, &w)) {
		bus_fill(a);
		if(D.valid[set][w] && D.dirty[set][w])
			bus_free += price(victim(set, w), T_WB);
		leave(set, w);
		D.valid[set][w] = 1;
		D.dirty[set][w] = 0;
		D.tag[set][w] = a >> 12;
		D.lru[set][w] = ++tick;
		D.ready[set][w] = 0;
	}
	if(D.ready[set][w] > cyc)
		cyc = D.ready[set][w];
	if(wr)
		D.dirty[set][w] = 1;
}
/* pref, sauf 30 : charge une ligne en avance, sans bloquer le processeur. Une seule à la fois. */
static void prefetch(u32 a) {
	static u64 last;
	int w;
	u32 set = (a >> 5) & 127;
	if(!no_prefetch && a >> 29 != 5 && !look(&D, a, &w)) {
		if(last > cyc)
			cyc = last;
		last = (bus_free > cyc ? bus_free : cyc) + price(a, T_FILL);
		bus_free = last;
		if(D.valid[set][w] && D.dirty[set][w])
			bus_free += price(victim(set, w), T_WB);
		leave(set, w);
		D.valid[set][w] = 1;
		D.dirty[set][w] = 0;
		D.tag[set][w] = a >> 12;
		D.lru[set][w] = ++tick;
		D.ready[set][w] = last;
	}
}
/* pref 30 : réserve la ligne sans la lire en mémoire, son contenu passe à zéro */
static void pref30(u32 a) {
	int w;
	u32 set = (a >> 5) & 127;
	if(!look(&D, a, &w)) {
		if(D.valid[set][w] && D.dirty[set][w]) {
			if(bus_free > cyc)
				cyc = bus_free;
			bus_free = cyc + price(victim(set, w), T_WB);
		}
		leave(set, w);
		D.valid[set][w] = 1;
		D.dirty[set][w] = 1;
		D.tag[set][w] = a >> 12;
		D.lru[set][w] = ++tick;
		D.ready[set][w] = 0;
		memset(mem + (a & MASK & ~31u), 0, 32);
	}
}
static void write_back(u32 set, int w) {
	if(D.valid[set][w] && D.dirty[set][w]) {
		if(bus_free > cyc)
			cyc = bus_free;
		bus_free = cyc + price(victim(set, w), T_WB);
	}
}
/* Option -z : une ligne qui revient dans le cache doit être lue de nouveau, ou bien réservée avant d'y écrire quoi que ce soit */
static u64 empty_cache(void) {
	static u32 seed = 1;
	for(int s = 0; s < 128; s++)
		for(int w = 0; w < 4; w++) {
			leave(s, w);
			D.valid[s][w] = D.dirty[s][w] = 0;
		}
	seed = seed * 1103515245 + 12345;
	return 1 + (seed >> 8) % (2 * emptied);
}
/* __dcache_writeback_all() : 512 opérations sur le cache, plus la réécriture des lignes modifiées */
static void wb_all(void) {
	for(int s = 0; s < 128; s++)
		for(int w = 0; w < 4; w++) {
			cyc += 4;
			write_back(s, w);
			leave(s, w);
			D.valid[s][w] = D.dirty[s][w] = 0;
		}
}
/* Instruction cache (manuel du coeur XBurst-1, partie 6.6.1).
 * Cache d'instructions : 0x00 et 0x08 libèrent une ligne désignée par son numéro, 0x10 celle d'une adresse.
 * Cache de données : 0x01 réécrit et libère une ligne désignée par son numéro, 0x09 la libère sans la réécrire. Les autres
 * désignent une adresse. 0x11 : libère la ligne sans la réécrire. 0x15 : la réécrit et la libère. 0x19 : la réécrit. */
static void cache_op(u32 op, u32 a) {
	u32 set = (a >> 5) & 127;
	int w = (a >> 12) & 3;
	if(op == 0x00 || op == 0x08 || op == 0x10) {
		if(op != 0x10 || look(&I, a, &w))
			I.valid[set][w] = 0;
		lastline = ~0u;
		return;
	}
	if(op != 0x01 && op != 0x09 && op != 0x11 && op != 0x15 && op != 0x19)
		return;
	if((op != 0x01 && op != 0x09 && !look(&D, a, &w)) || !D.valid[set][w])
		return;
	if(op == 0x11 || op == 0x09)
		D.dirty[set][w] = 0;
	write_back(set, w);
	leave(set, w);
	D.dirty[set][w] = 0;
	if(op != 0x19)
		D.valid[set][w] = 0;
}
/* Copie faite par le DMA : le processeur ne la voit que si la destination n'est pas en cache */
static void dma_copy(u32 d, u32 s, u32 n) {
	for(; n; n--, d++, s++) {
		int w, hit = 0;
		u32 set = (d >> 5) & 127;
		u8 v = (ram ? ram : mem)[s & MASK];
		for(w = 0; w < 4; w++)
			hit |= D.valid[set][w] && ((D.tag[set][w] << 12) & MASK) == (d & MASK & ~0xfffu);
		if(ram)
			ram[d & MASK] = v;
		if(!ram || !hit)
			mem[d & MASK] = v;
	}
}
/* Option -l, après chaque accès aux registres : fait les transferts demandés, puis signale leur fin quand leur durée est passée */
static void dma_channels(void) {
	static const u8 unit[8] = {4, 1, 2, 16, 32};
	static u64 end[6];
	for(int n = 0; n < 6 && lcd; n++) {
		u32* r = (u32*)(mem + 0x03020000 + 32 * n); /* DSAR, DTAR, DTCR, DRSR, DCCSR, DCMD */
		u32 size = r[2] * unit[r[5] >> 8 & 7];
		if((r[4] & 9) != 1) /* canal arrêté, ou transfert terminé */
			end[n] = 0;
		else if(!end[n]) {
			end[n] = cyc + (n ? size / 32 * 80 : 1680000);
			if(n)
				dma_copy(r[1], r[0], size);
		} else if(cyc >= end[n])
			r[4] |= 8;
	}
}
/* Largeur des registres d'après le manuel : 32 bits pour les horloges, le DMA et DMCR, 16 pour le rafraîchissement */
static inline void check_width(u32 op, u32 a) {
	static const u8 size[64] = {[32] = 1, [33] = 2, [35] = 4, [36] = 1, [37] = 2, [40] = 1, [41] = 2, [43] = 4};
	a &= 0x1fffffff;
	if(a >> 12 == 0x10000 || a >> 12 == 0x13020 || (a & ~3u) == 0x13010080)
		bad_width += size[op] != 4;
	else if(a >= 0x13010084 && a < 0x13010090)
		bad_width += size[op] != 2;
}
/* Registres du TCU qui mettent des bits à 1 ou à 0 dans un autre (manuel du JZ4740, partie 8) : marche des compteurs,
 * drapeaux, masques d'interruption, arrêt des horloges */
static void tcu_registers(u32 a) {
	static const u8 target[16] = {[5] = 0x10, [6] = 0x10, [9] = 0x20, [10] = 0x20, [13] = 0x30, [14] = 0x30, [11] = 0x1c,
	                              [15] = 0x1c};
	u32 off = a & 0x3c, *from = (u32*)(mem + 0x2000 + off), *to = (u32*)(mem + 0x2000 + target[off >> 2]);
	if(!target[off >> 2])
		return;
	if(off == 0x14 || off == 0x24 || off == 0x34 || off == 0x2c)
		*to |= *from;
	else
		*to &= ~*from;
	*from = 0;
}
static void cold(void) {
	for(int s = 0; s < 128 && ram; s++)
		for(int w = 0; w < 4; w++)
			leave(s, w);
	memset(&D, 0, sizeof D);
	memset(&I, 0, sizeof I);
	memset(btb, 0, sizeof btb);
	lastline = ~0u;
	bus_free = cyc;
}

static inline void fetch(u32 a) {
	u32 l = a >> 5;
	if(l == lastline)
		return;
	lastline = l;
	int w;
	u32 set = (a >> 5) & 127;
	if(!look(&I, a, &w)) {
		bus_fill(a);
		I.valid[set][w] = 1;
		I.tag[set][w] = a >> 12;
		I.lru[set][w] = ++tick;
		if(ram)
			memcpy(Idata[set][w], ram + (a & MASK & ~31u), 32);
	}
	iline = Idata[set][w];
}
static inline void branch(u32 p, int taken, u32 target, int likely) {
	int i = (p >> 2) & 63, hit = btb[i].pc == p;
	if(!hit) {
		if(taken) {
			cyc += 3;
			btb[i].pc = p;
			btb[i].target = target;
			btb[i].ctr = 2;
		} else if(likely)
			cyc += 1;
		return;
	}
	int pt = btb[i].ctr >= 2;
	if(pt && taken && btb[i].target == target)
		;
	else if(!pt && !taken)
		;
	else
		cyc += (likely && pt && !taken) ? 4 : 3;
	if(taken) {
		if(btb[i].ctr < 3)
			btb[i].ctr++;
		btb[i].target = target;
	} else if(btb[i].ctr > 0)
		btb[i].ctr--;
}
static int nbits(u32 x) { return x ? 32 - __builtin_clz(x) : 0; }

typedef struct {
	u32 a, sz;
	char* n;
	u64 c, ic;
} sym_t;
static sym_t* S;
static int nS;
static uint16_t* owner;
static u32 tbase, tend;
static int cmp(const void* x, const void* y) {
	const sym_t *a = x, *b = y;
	return a->a < b->a ? -1 : a->a > b->a;
}
static int cmpc(const void* x, const void* y) {
	const sym_t *a = x, *b = y;
	return a->c > b->c ? -1 : a->c < b->c;
}

/* Lit un programme et ajoute ses fonctions à la liste */
static uint8_t* read_program(const char* f) {
	FILE* fp = fopen(f, "rb");
	if(!fp) {
		perror(f);
		exit(2);
	}
	fseek(fp, 0, 2);
	long n = ftell(fp);
	rewind(fp);
	uint8_t* b = malloc(n);
	if(fread(b, 1, n, fp) != (size_t)n)
		exit(2);
	fclose(fp);
	u32 shoff = *(u32*)(b + 32);
	int shn = *(uint16_t*)(b + 48);
	for(int i = 0; i < shn; i++) {
		u32* h = (u32*)(b + shoff + 40 * i);
		if(h[1] != 2)
			continue;
		u32* st = (u32*)(b + shoff + 40 * h[6]);
		char* str = (char*)b + st[4];
		int c = h[5] / 16;
		S = realloc(S, (nS + c + 1) * sizeof *S);
		memset(S + nS, 0, (c + 1) * sizeof *S);
		for(int k = 0; k < c; k++) {
			uint8_t* y = b + h[4] + 16 * k;
			if((y[12] & 15) == 2) {
				S[nS].n = str + *(u32*)y;
				S[nS].a = *(u32*)(y + 4);
				S[nS].sz = *(u32*)(y + 8);
				nS++;
			}
		}
	}
	return b;
}
static u32 load(const char* f, const char* second) {
	uint8_t* b = read_program(f);
	u32 phoff = *(u32*)(b + 28);
	int phn = *(uint16_t*)(b + 44);
	for(int i = 0; i < phn; i++) {
		u32* p = (u32*)(b + phoff + 32 * i);
		if(p[0] == 1)
			memcpy(mem + (p[2] & MASK), b + p[1], p[4]);
	}
	if(second)
		read_program(second);
	qsort(S, nS, sizeof *S, cmp);
	if(nS) {
		tbase = S[0].a;
		tend = S[nS - 1].a + S[nS - 1].sz + 4096;
		owner = calloc((tend - tbase) / 4 + 1, 2);
		for(int i = 0; i < nS; i++) {
			u32 e = i + 1 < nS ? S[i + 1].a : tend;
			for(u32 a = S[i].a; a < e && a - S[i].a < 1 << 20; a += 4)
				owner[(a - tbase) / 4] = i + 1;
		}
	}
	return *(u32*)(b + 24);
}
static void report(void) {
	if(!profile)
		return;
	u64 t = 0;
	for(int i = 0; i < nS; i++)
		t += S[i].c;
	qsort(S, nS, sizeof *S, cmpc);
	fprintf(stderr, "-- profile (%llu cycles)\n", (unsigned long long)t);
	for(int i = 0; i < nS && i < profile; i++)
		if(S[i].c)
			fprintf(stderr, "%5.1f%% %12llu cyc %12llu insn  %s\n", 100.0 * S[i].c / t, (unsigned long long)S[i].c,
			    (unsigned long long)S[i].ic, S[i].n);
}
#define USE(r)          \
	do {                \
		if(rdy[r] > t)  \
			t = rdy[r]; \
	} while(0)
#define SETR(r, v)      \
	do {                \
		if(r)           \
			R[r] = (v); \
	} while(0)
#define ISSUE()      \
	do {             \
		cyc = t + 1; \
	} while(0)

/* Option -c : la console n'a rien à cette adresse. Le banc met ses propres programmes à 0x00400000. */
static void check_memory(const char* m, u32 a, int wr) {
	if(ram && (a < 0x00100000u || a >= 0xc0000000u))
		error(wr ? TLBS : TLBL, 0, a, m, a);
}
/* Adresses virtuelles de 0x04000000 à 0x7fffffff : elles passent par la TLB, comme sur la console. Le résultat est l'adresse
 * correspondante du segment kseg0. Plus bas, le banc garde ses propres programmes, sans traduction. « align » vaut la taille lue
 * ou écrite moins un : une adresse mal alignée passe avant une adresse sans page. */
static u32 tlb_find(u32 a, int wr, u32 align) {
	if(a >= 0x80000000u) /* les 64 premiers Ko de la mémoire vive */
		return a + LOW;
	if(a & align)
		return a; /* l'erreur vient juste après */
	for(int i = 0; i < 32; i++) {
		u32 pair = tlb[i].mask | 0x1fff; /* masque des deux pages de l'entrée */
		if(((a ^ tlb[i].hi) & ~pair) != 0)
			continue;
		if(!(tlb[i].lo[0] & tlb[i].lo[1] & 1) && ((tlb[i].hi ^ cp0[10]) & 0xff)) /* ni globale, ni du même ASID */
			continue;
		u32 page = (pair + 1) >> 1, lo = tlb[i].lo[(a & page) != 0];
		if(!(lo & 2))
			error(wr ? TLBS : TLBL, 0x180, a, "TLB : page invalide", a);
		if(wr && !(lo & 4))
			error(MOD, 0x180, a, "TLB : page en lecture seule", a);
		return 0x80000000u | ((((lo >> 6) << 12) & ~(page - 1)) & 0x1fffffffu) | (a & (page - 1));
	}
	error(wr ? TLBS : TLBL, 0, a, "TLB : adresse sans page", a);
	return 0;
}
static inline u32 xlat(u32 a, int wr, u32 align) {
	return (u32)(a - 0x04000000u) < 0x7c010000u ? tlb_find(a, wr, align) : a;
}

/* MXU : les instructions SIMD du JZ4740 (« release I »), rangées dans SPECIAL2. Leurs registres vont de xr1 à xr15 ; xr0 vaut
 * toujours 0. xr16 règle l'unité : bit 0, en marche ; bit 1, arrondi de D16MULF et D16MACF ; bit 2, une moitié juste va toujours
 * vers le haut. Le firmware lui donne la valeur 3. D32ADD range ses retenues dans les bits 31 (xra) et 30 (xrd) : c'est ce que dit
 * le manuel de ces instructions, mais une seule les relit, et cette puce ne l'a pas. La console les laisse donc peut-être à 0.
 * Une instruction que cette puce n'a pas, comme celles ajoutées dans le JZ4755, arrête le programme.
 * Durées : manuel de programmation, section 2.3. Il ne cite ni Q8MUL, Q8MAC, Q8MADL, D16MADL et S16MAD, comptées ici comme les
 * autres multiplications, ni Q8ACCE, Q8MAX, Q8MIN et Q8SLT, comptées comme les autres accumulations et comparaisons. */
static u32 X[17] = {[16] = 3};
static u64 xrdy[17];
#define CARRIES (3u << 30)
#define USEX(r)          \
	do {                 \
		if(xrdy[r] > t)  \
			t = xrdy[r]; \
	} while(0)

static u32 pair(u32 high, u32 low) { return high << 16 | (low & 0xffff); }
static u32 add32(u32 b, u32 c, int minus) { return minus ? b - c : b + c; }
/* Retenue. Pour une soustraction, le manuel ne dit pas si elle vaut 1 avec ou sans emprunt : ici, sans */
static u32 carry(u32 b, u32 c, int minus) { return minus ? b >= c : b + c < b; }
static u32 add16(u32 b, u32 c, int minus) { return pair(add32(b >> 16, c >> 16, minus), add32(b, c, minus)); }
static u32 sat8(s32 v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
/* Décalages : 0, à gauche ; 1, à droite ; 3, à droite avec le signe */
static u32 shift32(u32 v, int kind, int n) { return kind == 0 ? v << n : kind == 1 ? v >> n : (u32)((s32)v >> n); }
static u32 shift16(u32 v, int kind, int n) {
	return kind == 3 ? pair((s32)v >> 16 >> n, (int16_t)v >> n) : pair(shift32(v >> 16, kind, n), shift32(v & 0xffff, kind, n));
}
/* Arrondi au nombre le plus proche ; au nombre pair pour une moitié juste */
static u32 round16(u32 v) { return !(X[16] & 2) || (!(X[16] & 4) && (v & 0x1ffff) == 0x8000) ? v : v + 0x8000; }
/* Opération sur quatre octets, désignée par son code et sa variante */
static u32 bytes(int op, u32 b, u32 c, int minus) {
	u32 r = 0;
	for(int i = 0; i < 4; i++, b >>= 8, c >>= 8) {
		s32 x = b & 255, y = c & 255, sx = (int8_t)b, sy = (int8_t)c, v = 0;
		switch(op) {
		case 0x34: v = sx > sy ? sx : sy; break;                           /* Q8MAX */
		case 0x35: v = sx < sy ? sx : sy; break;                           /* Q8MIN */
		case 0x36: v = sx < sy; break;                                     /* Q8SLT */
		case 0x64: v = (x + y) >> 1; break;                                /* Q8AVG */
		case 0x65: v = (x + y + 1) >> 1; break;                            /* Q8AVGR */
		case 0x67: v = (s32)add32(x, y, minus >> (i / 2) & 1); break;      /* Q8ADD */
		case 0x74: v = x > y ? x - y : y - x; break;                       /* Q8ABD */
		default: die("MXU, instruction absente de cette puce", op);
		}
		r |= (u32)(v & 255) << 8 * i;
	}
	return r;
}
/* Exécute une instruction MXU, sauf les lectures et les écritures en mémoire. Renvoie le moment où elle commence. */
static u64 mxu(u32 x, u64 t) {
	enum { RA = 1, RB = 2, RC = 4, RD = 8, WA = 16, WD = 32, RR = 64 }; /* registres lus et écrits ; RR : registre ordinaire */
	static const u8 regs[64] = {
	    [0x03] = RB | RC | WA,           [0x06] = RB | RC | WA,
	    [0x07] = RB | RC | WA,           [0x08] = RB | RC | WA | WD,
	    [0x09] = RB | RC | WA,           [0x0a] = RA | RB | RC | RD | WA | WD,
	    [0x0b] = RA | RB | RC | RD | WA, [0x0c] = RA | RB | RC | WD,
	    [0x0d] = RA | RB | RC | WD,      [0x0e] = RB | RC | WA | WD,
	    [0x18] = RB | RC | WA | WD,      [0x19] = RA | RB | RC | RD | WA | WD,
	    [0x1b] = RA | RB | RC | RD | WA | WD, [0x1c] = RB | RC | WA | WD,
	    [0x1d] = RA | RB | RC | RD | WA | WD, [0x27] = RB | RC | WA | RR,
	    [0x30] = RB | RC | WA | WD,      [0x31] = RB | RC | WA | WD,
	    [0x32] = RB | RC | WA,           [0x33] = RB | RC | WA | WD,
	    [0x34] = RB | RC | WA | WD,      [0x35] = RB | RC | WA | WD,
	    [0x36] = RB | RC | WA | WD | RR, [0x37] = RB | RC | WA | WD,
	    [0x38] = RB | RC | WA | WD,      [0x3a] = RA | RB | RC | RD | WA | WD,
	    [0x3c] = RA | RB | RC | WD,      [0x3d] = RB | RC | WA | WD,
	    [0x3e] = RB | RC | RD | WA | WD};
	static const u32 order[4] = {0x73625140, 0x75316420, 0x73516240, 0x76325410}; /* S32SFL : octets de xrb (7 à 4) et xrc */
	int fn = x & 63, use = regs[fn], minor = x >> 18 & 7, choice = x >> 22 & 3, minus = x >> 24 & 3, n = x >> 22 & 15;
	u32 a = x >> 6 & 15, b = x >> 10 & 15, c = x >> 14 & 15, d = x >> 18 & 15, g = x >> 21 & 31, wait = 1;
	if(!(X[16] & 1))
		die("MXU arretee", x);
	if(use & RA)
		USEX(a);
	if(use & RD)
		USEX(d);
	if((use & RR) && rdy[g] > t)
		t = rdy[g];
	USEX(b);
	USEX(c);
	u32 A = X[a], B = X[b], C = X[c], D = X[d];
	u32 left = (int16_t)(choice & 1 ? B : B >> 16) * (int16_t)(C >> 16); /* choice : WW, LW, HW ou XW */
	u32 right = (int16_t)(choice & 2 ? B >> 16 : B) * (int16_t)C;
	/* xra prend la première opération, xrd la seconde : AA, AS, SA ou SS */
	int first = minus >> 1, second = minus & 1, known = 1;
	switch(fn) {
	case 0x03: /* S32MAX, S32MIN, D16MAX, D16MIN, Q8MAX, Q8MIN, Q8SLT */
		if(minor < 2)
			A = ((s32)B > (s32)C) == (minor == 0) ? B : C;
		else if(minor < 4)
			A = pair((((s32)B >> 16 > (s32)C >> 16) == (minor == 2) ? B : C) >> 16,
			    ((int16_t)B > (int16_t)C) == (minor == 2) ? B : C);
		else
			A = bytes(0x30 + minor, B, C, 0);
		wait = 2;
		known = !g;
		break;
	case 0x06: /* D16AVG, D16AVGR, Q8AVG, Q8AVGR, Q8ADD */
		if(minor == 2 || minor == 3)
			A = pair((((s32)B >> 16) + ((s32)C >> 16) + minor - 2) >> 1, ((int16_t)B + (int16_t)C + minor - 2) >> 1);
		else
			A = bytes(0x60 + minor, B, C, minus);
		known = minor == 7 ? !(g & 7) : !g;
		break;
	case 0x07: /* S32CPS, D16CPS, Q8ABD, Q16SAT */
		if(minor == 0)
			A = (s32)C < 0 ? -B : B;
		else if(minor == 2)
			A = pair((s32)C < 0 ? -(B >> 16) : B >> 16, (int16_t)C < 0 ? -B : B);
		else if(minor == 6)
			A = sat8((s32)B >> 16) << 24 | sat8((int16_t)B) << 16 | sat8((s32)C >> 16) << 8 | sat8((int16_t)C);
		else
			A = bytes(0x70 + minor, B, C, 0);
		known = !g;
		break;
	case 0x08: /* D16MUL */
		A = left;
		D = right;
		wait = 3;
		known = !minus;
		break;
	case 0x09: /* D16MULF */
		A = pair(round16(left << 1) >> 16, round16(right << 1) >> 16);
		wait = 3;
		known = !minus;
		break;
	case 0x0a: /* D16MAC */
		A = add32(A, left, first);
		D = add32(D, right, second);
		wait = 3;
		break;
	case 0x0b: /* D16MACF */
		A = pair(round16(add32(A, left << 1, first)) >> 16, round16(add32(D, right << 1, second)) >> 16);
		wait = 3;
		break;
	case 0x0c: /* D16MADL */
		D = pair(add32(A >> 16, left, first), add32(A, right, second));
		wait = 3;
		break;
	case 0x0d: /* S16MAD ; choice : HH, LL, HL ou LH */
		D = add32(A, (int16_t)(choice & 1 ? B : B >> 16) * (int16_t)(choice == 1 || choice == 2 ? C : C >> 16), second);
		wait = 3;
		known = !first;
		break;
	case 0x0e: /* Q16ADD */
		B = pair(choice & 1 ? B : B >> 16, choice & 2 ? B >> 16 : B);
		A = add16(B, C, first);
		D = add16(B, C, second);
		break;
	case 0x18: /* D32ADD */
		A = add32(B, C, first);
		D = add32(B, C, second);
		if(a)
			X[16] = (X[16] & ~(1u << 31)) | carry(B, C, first) << 31;
		if(d)
			X[16] = (X[16] & ~(1u << 30)) | carry(B, C, second) << 30;
		known = !choice;
		break;
	case 0x19: /* D32ACC */
		A += add32(B, C, first);
		D += add32(B, C, second);
		wait = 2;
		known = !choice;
		break;
	case 0x1b: /* Q16ACC */
		A = add16(A, add16(B, C, first), 0);
		D = add16(D, add16(B, C, second), 0);
		wait = 2;
		known = !choice;
		break;
	case 0x1c: /* Q8ADDE, Q8ACCE : quatre octets de plus ou de moins, sur 16 bits */
	case 0x1d: {
		u32 high = add16(pair(B >> 24, B >> 16 & 255), pair(C >> 24, C >> 16 & 255), first);
		u32 low = add16(pair(B >> 8 & 255, B & 255), pair(C >> 8 & 255, C & 255), second);
		A = fn == 0x1d ? add16(A, high, 0) : high;
		D = fn == 0x1d ? add16(D, low, 0) : low;
		wait = fn == 0x1d ? 2 : 1;
		known = !choice;
		break;
	}
	case 0x27: /* D32SARW, S32ALN */
		n = R[g] & (minor ? 7 : 15);
		A = !minor ? pair((s32)B >> n, (s32)C >> n) : n == 0 ? B : n == 4 ? C : B << 8 * n | C >> (32 - 8 * n);
		known = !minor || (minor == 1 && n < 5);
		break;
	case 0x32: A = pair((s32)B >> n, (s32)C >> n); break; /* D32SARL */
	case 0x30: /* D32SLL, D32SLR, D32SAR */
	case 0x31:
	case 0x33:
		A = shift32(B, fn & 3, n);
		D = shift32(C, fn & 3, n);
		break;
	case 0x34: /* Q16SLL, Q16SLR, Q16SAR */
	case 0x35:
	case 0x37:
		A = shift16(B, fn & 3, n);
		D = shift16(C, fn & 3, n);
		break;
	case 0x36: /* D32SLLV, D32SLRV, D32SARV, Q16SLLV, Q16SLRV, Q16SARV : décalent deux registres sur place */
		n = R[g] & 15;
		A = minor & 4 ? shift16(B, minor & 3, n) : shift32(B, minor & 3, n);
		D = minor & 4 ? shift16(C, minor & 3, n) : shift32(C, minor & 3, n);
		known = (minor & 3) != 2 && !a;
		a = b;
		d = c;
		break;
	case 0x38: /* Q8MUL, Q8MAC, Q8MADL : produits d'octets sans signe */
	case 0x3a:
	case 0x3c: {
		u32 p[4];
		for(int i = 0; i < 4; i++)
			p[i] = add32(0, (B >> 8 * i & 255) * (C >> 8 * i & 255), minus >> (i / 2) & 1);
		if(fn == 0x3c)
			D = ((A >> 24) + p[3]) << 24 | (((A >> 16) + p[2]) & 255) << 16 | (((A >> 8) + p[1]) & 255) << 8 | ((A + p[0]) & 255);
		else {
			A = add16(fn == 0x3a ? A : 0, pair(p[3], p[2]), 0);
			D = add16(fn == 0x3a ? D : 0, pair(p[1], p[0]), 0);
		}
		wait = 3;
		known = !choice && (fn != 0x38 || !minus);
		break;
	}
	case 0x3d: /* S32SFL */
		A = D = 0;
		for(int i = 0; i < 4; i++) {
			u64 both = (u64)B << 32 | C;
			A |= (u32)(both >> 8 * (order[minus] >> (16 + 4 * i) & 7) & 255) << 8 * i;
			D |= (u32)(both >> 8 * (order[minus] >> 4 * i & 7) & 255) << 8 * i;
		}
		known = !choice;
		break;
	case 0x3e: /* Q8SAD */
		A = bytes(0x74, B, C, 0);
		A = (A >> 24) + (A >> 16 & 255) + (A >> 8 & 255) + (A & 255);
		D += A;
		wait = 2;
		known = !(x >> 22 & 15);
		break;
	default: known = 0;
	}
	if(!known)
		die("MXU, instruction absente de cette puce", x);
	if((use & WA) && (use & WD) && a && a == d)
		die("MXU, deux resultats dans le meme registre", x);
	if((use & WA) && a) {
		X[a] = A;
		xrdy[a] = t + wait;
	}
	if((use & WD) && d) {
		X[d] = D;
		xrdy[d] = t + wait;
	}
	return t;
}

int main(int ac, char** av) {
	const char* second = 0;
	int i = 1;
	for(; i < ac && av[i][0] == '-'; i++) {
		switch(av[i][1]) {
		case 'f': T_FILL = atoi(av[++i]); break;
		case 'w': T_WB = atoi(av[++i]); break;
		case 'b': banks = 1; break;
		case 'm': MDU_LAT = atoi(av[++i]); break;
		case 'd': no_prefetch = 1; break;
		case 'l': lcd = 1; break;
		case 'p': profile = 25; break;
		case 'P': profile = atoi(av[++i]); break;
		case 's': second = av[++i]; break;
		case 'c': ram = calloc(1, MASK + 1 + 64); break;
		case 'x': old_mxu = atoi(av[++i]); break;
		case 'z': emptied = atoi(av[++i]); break;
		case 'n': budget = strtoull(av[++i], 0, 10); break;
		case 'k': number = atoi(av[++i]); break;
		}
	}
	if(i >= ac) {
		fprintf(stderr, "usage : mipsim [-f N] [-w N] [-b] [-m N] [-n N] [-x N] [-z N] [-k N] [-c] [-l] [-p | -P N] "
		                "[-s programme] "
		                "programme\n");
		return 2;
	}
	mem = calloc(1, MASK + 1 + 64);
	pc = load(av[i], second);
	if(ram)
		memcpy(ram, mem, MASK + 1);
	npc = pc + 4;
	R[29] = 0x03f00000;
	if(old_mxu == 1)
		X[16] = 0;
	if(lcd) {
		*(u32*)(mem + 0x03050000) = 1u << 31;       /* LCD_CFG : écran de la console, et non sortie TV */
		*(u32*)(mem + 0x03020010) = 1u << 31 | 8 | 1; /* DCCSR(0) : le firmware a déjà envoyé une image */
	}
	cp0[12] = 0x10000401; /* Status, comme le firmware le laisse : interruptions permises */
	limit = budget;
	static u64 when;
	when = emptied ? 0 : ~0ull;
	if(setjmp(trapped)) {
		npc = pc + 4;
		cyc += 3;
	}
	for(;;) {
		u32 p = pc;
		if(icount >= when)
			when = icount + empty_cache();
		if((p & 3) || p < 0x1000) {
			error(p & 3 ? ADEL : TLBL, p & 3 ? 0x180 : 0, p, "bad pc (unresolved symbol?)", p);
		}
		if(icount > limit) {
			if(icount > budget)
				die("instruction budget exceeded", 0);
			if(cyc >= reset_at) {
				if(!reset_to)
					die("le chien de garde a redemarre la console", 0);
				reset_at = ~0ull;
				limit = budget;
				cp0[12] = 0x10000400;
				p = pc = reset_to;
				npc = p + 4;
			}
		}
		/* pas entre un branchement et l'instruction qui le suit */
		if(icount >= alarm && npc == p + 4 && (cp0[12] & 7) == 1 && (!alarm_in_app || IN_APPLICATION(p))) {
			alarm = ~0ull;
			R[27] = p;
			p = pc = handler;
			npc = p + 4;
		}
		u64 c0 = cyc;
		u32 q = xlat(p, 0, 0);
		fetch(q);
		u32 x = ram ? *(const u32*)(iline + (p & 28)) : *(u32*)(mem + (q & MASK));
		u32 op = x >> 26, rs = (x >> 21) & 31, rt = (x >> 16) & 31, rd = (x >> 11) & 31, sh = (x >> 6) & 31,
		    fn = x & 63;
		s32 im = (int16_t)x;
		u32 ui = x & 0xffff;
		u64 t = cyc;
		u32 nn = npc + 4;
		int br = 0, taken = 0, likely = 0;
		u32 tgt = 0;
		icount++;
		if(x == 0x00000140 && alarm != ~0ull) /* pause */
			alarm = icount;
		switch(op) {
		case 0:
			switch(fn) {
			case 0:
				USE(rt);
				SETR(rd, R[rt] << sh);
				ISSUE();
				break;
			case 2:
				USE(rt);
				SETR(rd, R[rt] >> sh);
				ISSUE();
				if(rs)
					die("rotr", x);
				break;
			case 3:
				USE(rt);
				SETR(rd, (u32)((s32)R[rt] >> sh));
				ISSUE();
				break;
			case 4:
				USE(rt);
				USE(rs);
				SETR(rd, R[rt] << (R[rs] & 31));
				ISSUE();
				break;
			case 6:
				USE(rt);
				USE(rs);
				SETR(rd, R[rt] >> (R[rs] & 31));
				ISSUE();
				break;
			case 7:
				USE(rt);
				USE(rs);
				SETR(rd, (u32)((s32)R[rt] >> (R[rs] & 31)));
				ISSUE();
				break;
			case 8:
				USE(rs);
				ISSUE();
				br = taken = 1;
				tgt = R[rs];
				break;
			case 9:
				USE(rs);
				ISSUE();
				br = taken = 1;
				tgt = R[rs];
				SETR(rd, p + 8);
				break;
			case 10:
				USE(rs);
				USE(rt);
				USE(rd);
				if(!R[rt])
					SETR(rd, R[rs]);
				ISSUE();
				break;
			case 11:
				USE(rs);
				USE(rt);
				USE(rd);
				if(R[rt])
					SETR(rd, R[rs]);
				ISSUE();
				break;
			case 12: {
				u32 n = R[2];
				ISSUE();
				R[7] = 0;
				if(n == 4001) {
					fflush(stdout);
					report();
					return (int)R[4];
				} else if(n == 4004) {
					fwrite(mem + (R[5] & MASK), 1, R[6], R[4] == 2 ? stderr : stdout);
					R[2] = R[6];
				} else if(n == 9001) {
					R[2] = (u32)cyc;
					R[3] = (u32)(cyc >> 32);
				} else if(n == 9002) {
					cold();
					lastline = ~0u;
					R[2] = 0;
				} else if(n == 9005) {
					wb_all();
					R[2] = 0;
				} else if(n == 9006) {
					for(int k = 0; k < nS; k++)
						S[k].c = S[k].ic = 0;
					R[2] = 0;
				} else if(n == 9007) {
					dma_copy(R[4], R[5], R[6]);
					R[2] = 0;
				} else if(n == 9008) {
					R[2] = bad_width;
					bad_width = 0;
				} else if(n == 9009) {
					if(later_in - later_out == 64)
						die("trop de demandes a l'appel 9009", 0);
					later[later_in % 64].a = R[4];
					later[later_in % 64].v = R[5];
					later[later_in++ % 64].when = cyc + R[6];
					R[2] = 0;
				} else if(n == 9010) {
					handler = R[4];
					alarm = icount + R[5];
					alarm_in_app = R[6] != 0;
					R[2] = 0;
				} else if(n == 9012) {
					R[2] = (u32)in_app;
					R[3] = (u32)(in_app >> 32);
				} else if(n == 9013) {
					count_all = R[4] != 0;
					R[2] = 0;
				} else if(n == 9014) {
					if(!old_mxu)
						for(u32 i = 1; i <= 16; i++) {
							u32* word = (u32*)(mem + ((R[5] + 4 * i - 4) & MASK));
							if(R[4])
								*word = X[i];
							else
								X[i] = *word;
						}
					R[2] = 0;
				} else if(n == 9015) {
					R[2] = !old_mxu;
				} else if(n == 9016) {
					pc = fault.pc;
					die(fault.message, fault.arg);
				} else if(n == 9017) {
					reset_to = R[4];
					R[2] = 0;
				} else if(n == 9018) {
					R[2] = number;
				} else if(n == 9011) {
					watched = R[4];
					watch_list = R[5];
					watch_count = R[6];
					R[2] = 0;
				} else {
					if(IN_APPLICATION(p))
						error(SYS, 0x180, 0, "appel systeme inconnu", x);
					R[2] = 89;
					R[7] = 1;
				}
				break;
			}
			case 13: error(BP, 0x180, 0, "break", x); break;
			case 15: ISSUE(); break;
			case 16:
				if(mdu > t)
					t = mdu;
				SETR(rd, HI);
				ISSUE();
				rdy[rd] = t + 4;
				break;
			case 18:
				if(mdu > t)
					t = mdu;
				SETR(rd, LO);
				ISSUE();
				rdy[rd] = t + 4;
				break;
			case 17:
				USE(rs);
				if(mdu > t)
					t = mdu;
				HI = R[rs];
				ISSUE();
				break;
			case 19:
				USE(rs);
				if(mdu > t)
					t = mdu;
				LO = R[rs];
				ISSUE();
				break;
			case 24: {
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				s64 r = (s64)(s32)R[rs] * (s32)R[rt];
				HI = (u32)(r >> 32);
				LO = (u32)r;
				ISSUE();
				mdu = t + MDU_LAT;
				break;
			}
			case 25: {
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				u64 r = (u64)R[rs] * R[rt];
				HI = (u32)(r >> 32);
				LO = (u32)r;
				ISSUE();
				mdu = t + MDU_LAT;
				break;
			}
			case 26: {
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				s32 a = R[rs], b = R[rt];
				int q;
				if(b == 0) {
					LO = HI = 0;
					q = 33;
				} else {
					if(a == INT32_MIN && b == -1) {
						LO = a;
						HI = 0;
					} else {
						LO = a / b;
						HI = a % b;
					}
					q = nbits(a < 0 ? -(u32)a : (u32)a) - nbits(b < 0 ? -(u32)b : (u32)b) + 1;
				}
				if(q < 1)
					q = 1;
				if(q > 33)
					q = 33;
				ISSUE();
				mdu = t + 1 + q;
				break;
			}
			case 27: {
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				u32 a = R[rs], b = R[rt];
				int q;
				if(!b) {
					LO = HI = 0;
					q = 33;
				} else {
					LO = a / b;
					HI = a % b;
					q = nbits(a) - nbits(b) + 1;
				}
				if(q < 1)
					q = 1;
				if(q > 33)
					q = 33;
				ISSUE();
				mdu = t + 1 + q;
				break;
			}
			case 32:
			case 33:
				USE(rs);
				USE(rt);
				if(fn == 32 && (~(R[rs] ^ R[rt]) & (R[rs] ^ (R[rs] + R[rt]))) >> 31)
					error(OV, 0x180, 0, "add, resultat trop grand", x);
				SETR(rd, R[rs] + R[rt]);
				ISSUE();
				break;
			case 34:
			case 35:
				USE(rs);
				USE(rt);
				if(fn == 34 && ((R[rs] ^ R[rt]) & (R[rs] ^ (R[rs] - R[rt]))) >> 31)
					error(OV, 0x180, 0, "sub, resultat trop grand", x);
				SETR(rd, R[rs] - R[rt]);
				ISSUE();
				break;
			case 36:
				USE(rs);
				USE(rt);
				SETR(rd, R[rs] & R[rt]);
				ISSUE();
				break;
			case 37:
				USE(rs);
				USE(rt);
				SETR(rd, R[rs] | R[rt]);
				ISSUE();
				break;
			case 38:
				USE(rs);
				USE(rt);
				SETR(rd, R[rs] ^ R[rt]);
				ISSUE();
				break;
			case 39:
				USE(rs);
				USE(rt);
				SETR(rd, ~(R[rs] | R[rt]));
				ISSUE();
				break;
			case 42:
				USE(rs);
				USE(rt);
				SETR(rd, (s32)R[rs] < (s32)R[rt]);
				ISSUE();
				break;
			case 43:
				USE(rs);
				USE(rt);
				SETR(rd, R[rs] < R[rt]);
				ISSUE();
				break;
			case 52:
				USE(rs);
				USE(rt);
				ISSUE();
				if(R[rs] == R[rt])
					error(TR, 0x180, 0, "teq trap", x);
				break;
			case 1: error(CPU | 1 << 8, 0x180, 0, "movf ou movt, sans unite flottante", x); break;
			case 48: /* les autres « trap » existent, mais aucun programme ne s'en sert */
			case 49:
			case 50:
			case 51:
			case 54: die("SPECIAL", fn); break;
			default: error(RI, 0x180, 0, "SPECIAL", fn);
			}
			break;
		case 1:
			USE(rs);
			ISSUE();
			br = 1;
			tgt = p + 4 + (im << 2);
			{
				s32 v = R[rs];
				switch(rt) {
				case 0: taken = v < 0; break;
				case 1: taken = v >= 0; break;
				case 2:
					taken = v < 0;
					likely = 1;
					break;
				case 3:
					taken = v >= 0;
					likely = 1;
					break;
				case 16:
					taken = v < 0;
					R[31] = p + 8;
					break;
				case 17:
					taken = v >= 0;
					R[31] = p + 8;
					break;
				default: die("REGIMM", rt);
				}
			}
			break;
		case 2:
			ISSUE();
			br = taken = 1;
			tgt = ((p + 4) & 0xf0000000) | ((x & 0x3ffffff) << 2);
			break;
		case 3:
			ISSUE();
			br = taken = 1;
			tgt = ((p + 4) & 0xf0000000) | ((x & 0x3ffffff) << 2);
			R[31] = p + 8;
			break;
		case 4:
		case 20:
			USE(rs);
			USE(rt);
			ISSUE();
			br = 1;
			likely = op > 15;
			taken = R[rs] == R[rt];
			tgt = p + 4 + (im << 2);
			break;
		case 5:
		case 21:
			USE(rs);
			USE(rt);
			ISSUE();
			br = 1;
			likely = op > 15;
			taken = R[rs] != R[rt];
			tgt = p + 4 + (im << 2);
			break;
		case 6:
		case 22:
			USE(rs);
			ISSUE();
			br = 1;
			likely = op > 15;
			taken = (s32)R[rs] <= 0;
			tgt = p + 4 + (im << 2);
			break;
		case 7:
		case 23:
			USE(rs);
			ISSUE();
			br = 1;
			likely = op > 15;
			taken = (s32)R[rs] > 0;
			tgt = p + 4 + (im << 2);
			break;
		case 8:
		case 9:
			USE(rs);
			if(op == 8 && (~(R[rs] ^ im) & (R[rs] ^ (R[rs] + im))) >> 31)
				error(OV, 0x180, 0, "addi, resultat trop grand", x);
			SETR(rt, R[rs] + im);
			ISSUE();
			break;
		case 10:
			USE(rs);
			SETR(rt, (s32)R[rs] < im);
			ISSUE();
			break;
		case 11:
			USE(rs);
			SETR(rt, R[rs] < (u32)im);
			ISSUE();
			break;
		case 12:
			USE(rs);
			SETR(rt, R[rs] & ui);
			ISSUE();
			break;
		case 13:
			USE(rs);
			SETR(rt, R[rs] | ui);
			ISSUE();
			break;
		case 14:
			USE(rs);
			SETR(rt, R[rs] ^ ui);
			ISSUE();
			break;
		case 15:
			SETR(rt, ui << 16);
			ISSUE();
			break;
		case 28:
			switch(fn) {
			case 0:
			case 1:
			case 4:
			case 5: {
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				u64 a = ((u64)HI << 32) | LO, r = (fn & 1) ? (u64)R[rs] * R[rt] : (u64)((s64)(s32)R[rs] * (s32)R[rt]);
				a = fn < 4 ? a + r : a - r;
				HI = (u32)(a >> 32);
				LO = (u32)a;
				ISSUE();
				mdu = t + MDU_LAT;
				break;
			}
			case 2:
				USE(rs);
				USE(rt);
				if(mdu > t)
					t = mdu;
				SETR(rd, R[rs] * R[rt]);
				ISSUE();
				rdy[rd] = t + 4;
				mdu = t + MDU_LAT;
				break;
			case 32:
				USE(rs);
				SETR(rd, R[rs] ? __builtin_clz(R[rs]) : 32);
				ISSUE();
				break;
			case 16: /* S32LDD, S32STD, S32LDDV, S32STDV, puis les mêmes qui avancent aussi l'adresse de base : S32LDI... */
			case 17:
			case 18:
			case 19:
			case 20:
			case 21:
			case 22:
			case 23: {
				USE(rs);
				if(fn & 2)
					USE(rt);
				if(fn & 1)
					USEX(sh & 15);
				if(!(X[16] & 1) || (fn & 2 ? (x >> 10 & 15) || (x >> 14 & 3) == 3 : x >> 20 & 1))
					die("MXU, instruction absente de cette puce", x);
				u32 v = R[rs] + (fn & 2 ? R[rt] << (x >> 14 & 3) : (u32)((s32)(x << 12) >> 22) * 4), a = xlat(v, fn & 1, 3);
				ISSUE();
				if(a & 3)
					error(fn & 1 ? ADES : ADEL, 0x180, v, "ADDRESS ERROR MXU", a);
				check_memory("TLB ERROR MXU", a, fn & 1);
				dacc(a, fn & 1);
				if(fn & 1)
					*(u32*)(mem + (a & MASK)) = X[sh & 15];
				else if(sh & 15) {
					X[sh & 15] = *(u32*)(mem + (a & MASK));
					xrdy[sh & 15] = cyc + 1;
				}
				if(fn & 4)
					SETR(rs, v);
				break;
			}
			case 46: /* S32M2I */
				if(sh > 16)
					die("MXU, instruction absente de cette puce", x);
				USEX(sh);
				SETR(rt, X[sh]);
				ISSUE();
				rdy[rt] = t + 4;
				break;
			case 47: /* S32I2M */
				if(sh > 16)
					die("MXU, instruction absente de cette puce", x);
				USE(rt);
				if(sh)
					X[sh] = sh == 16 ? (X[16] & CARRIES) | (R[rt] & ~CARRIES) : R[rt]; /* les retenues ne s'écrivent pas */
				ISSUE();
				xrdy[sh] = sh ? t + 2 : 0;
				break;
			default:
				t = mxu(x, t);
				ISSUE();
			}
			break;
		case 32:
		case 33:
		case 34:
		case 35:
		case 36:
		case 37:
		case 38:
		case 48: {
			USE(rs);
			if(op == 34 || op == 38)
				USE(rt);
			u32 align = op == 33 || op == 37 ? 1 : op == 35 || op == 48 ? 3 : 0, a = xlat(R[rs] + im, 0, align);
			ISSUE();
			if(a >> 29 == 5)
				check_width(op, a);
			if(!(a & align))
				check_memory("TLB ERROR load", a, 0);
			dacc(a, 0);
			if(a >> 29 == 5)
				dma_channels();
			uint8_t* m = mem + (a & MASK);
			u32 v = 0;
			switch(op) {
			case 32: v = (s32)(int8_t)*m; break;
			case 36: v = *m; break;
			case 33:
				if(a & 1)
					error(ADEL, 0x180, R[rs] + im, "ADDRESS ERROR lh", a);
				v = (s32) * (int16_t*)m;
				break;
			case 37:
				if(a & 1)
					error(ADEL, 0x180, R[rs] + im, "ADDRESS ERROR lhu", a);
				v = *(uint16_t*)m;
				break;
			case 35:
			case 48:
				if(a & 3)
					error(ADEL, 0x180, R[rs] + im, "ADDRESS ERROR lw", a);
				v = *(u32*)m;
				break;
			case 34: {
				u32 w = *(u32*)(mem + (a & MASK & ~3u));
				int k = a & 3;
				v = k == 3 ? w : (R[rt] & (0x00ffffffu >> (8 * k))) | (w << (24 - 8 * k));
				break;
			}
			case 38: {
				u32 w = *(u32*)(mem + (a & MASK & ~3u));
				int k = a & 3;
				v = k == 0 ? w : (R[rt] & (0xffffff00u << (24 - 8 * k))) | (w >> (8 * k));
				break;
			}
			}
			SETR(rt, v);
			if(rt)
				rdy[rt] = cyc + 3;
			break;
		}
		case 40:
		case 41:
		case 42:
		case 43:
		case 46:
		case 56: {
			USE(rs);
			USE(rt);
			u32 align = op == 41 ? 1 : op == 43 || op == 56 ? 3 : 0, a = xlat(R[rs] + im, 1, align);
			ISSUE();
			if(a >> 29 == 5)
				check_width(op, a);
			if(!(a & align))
				check_memory("TLB ERROR store", a, 1);
			dacc(a, 1);
			uint8_t* m = mem + (a & MASK);
			u32 v = R[rt];
			switch(op) {
			case 40: *m = v; break;
			case 41:
				if(a & 1)
					error(ADES, 0x180, R[rs] + im, "ADDRESS ERROR sh", a);
				*(uint16_t*)m = v;
				break;
			case 43:
			case 56:
				if(a & 3)
					error(ADES, 0x180, R[rs] + im, "ADDRESS ERROR sw", a);
				*(u32*)m = v;
				if(op == 56)
					SETR(rt, 1);
				break;
			case 42: {
				u32* w = (u32*)(mem + (a & MASK & ~3u));
				int k = a & 3;
				*w = k == 3 ? v : (*w & (0xffffff00u << (8 * k))) | (v >> (24 - 8 * k));
				break;
			}
			case 46: {
				u32* w = (u32*)(mem + (a & MASK & ~3u));
				int k = a & 3;
				*w = k == 0 ? v : (*w & (0x00ffffffu >> (24 - 8 * k))) | (v << (8 * k));
				break;
			}
			}
			if(a >> 29 == 5) {
				if((a & 0x1fffffc0u) == 0x10002000u) {
					tcu_registers(a);
					watchdog();
				}
				dma_channels();
			}
			if((a & ~3u) == watched)
				for(u32 i = 0; i < watch_count; i++) {
					u32* pair = (u32*)(mem + (watch_list & MASK)) + 2 * i;
					pair[1] = *(u32*)(mem + (pair[0] & MASK));
				}
			break;
		}
		case 47:
			USE(rs);
			ISSUE();
			cyc++;
			cache_op(rt, rt & 0x10 ? xlat(R[rs] + im, 0, 0) : R[rs] + im);
			break;
		case 51:
			USE(rs);
			ISSUE();
			if((u32)(R[rs] + im - 0x04000000u) < 0x7c010000u) /* adresse virtuelle : pref ne fait rien, pour simplifier */
				break;
			if(rt == 30)
				pref30(R[rs] + im);
			else
				prefetch(R[rs] + im);
			break;
		case 16: /* coprocesseur 0 : seuls les registres dont le SDK se sert existent */
			if(rs == 0) { /* mfc0 */
				ISSUE();
				SETR(rt, rd == 16 && (x & 7) ? 0 : cp0[rd]);
				rdy[rt] = 0;
			} else if(rs == 4) { /* mtc0 */
				USE(rt);
				ISSUE();
				if(rd == 16 && (x & 7) == 7) { /* Config7, bit 1 : oublie les branchements appris */
					if(R[rt] & 2)
						memset(btb, 0, sizeof btb);
				} else if(!(x & 7))
					cp0[rd] = R[rt];
			} else if(rs == 16 && (fn == 2 || fn == 6)) { /* tlbwi, tlbwr : celle-ci n'écrit jamais une entrée réservée */
				u32 i = fn == 2 ? cp0[0] & 31 : cp0[6] < 32 ? 31 - (u32)(icount % (32 - cp0[6])) : 31;
				ISSUE();
				tlb[i].hi = cp0[10];
				tlb[i].lo[0] = cp0[2];
				tlb[i].lo[1] = cp0[3];
				tlb[i].mask = cp0[5] & 0x1fffe000u;
				/* Deux entrées pour la même adresse traduite : le processeur s'arrêterait sur une erreur */
				for(u32 j = 0; j < 32 && tlb[i].hi < 0x80000000u; j++) {
					u32 both = tlb[i].mask | tlb[j].mask | 0x1fff;
					if(j != i && !((tlb[i].hi ^ tlb[j].hi) & ~both) && (tlb[j].lo[0] | tlb[j].lo[1]) & 2)
						die("TLB : deux entrees pour la meme adresse", tlb[i].hi);
				}
			} else if(rs == 16 && fn == 1) { /* tlbr */
				u32 i = cp0[0] & 31;
				ISSUE();
				cp0[10] = tlb[i].hi;
				cp0[2] = tlb[i].lo[0];
				cp0[3] = tlb[i].lo[1];
				cp0[5] = tlb[i].mask;
			} else if(rs == 16 && fn == 8) { /* tlbp */
				ISSUE();
				cp0[0] = 0x80000000u;
				for(u32 i = 0; i < 32; i++)
					if(!((cp0[10] ^ tlb[i].hi) & ~(tlb[i].mask | 0x1fff)))
						cp0[0] = i;
			} else if(rs == 16 && fn == 24) { /* eret : pas d'instruction exécutée après lui */
				ISSUE();
				cp0[12] &= ~2u;
				pc = cp0[14];
				npc = pc + 4;
				cyc += 3;
				continue;
			} else
				die("COP0", x);
			break;
		case 17: /* instructions à virgule flottante : ce processeur n'en a aucune */
		case 49:
		case 53:
		case 57:
		case 61: error(CPU | 1 << 8, 0x180, 0, "instruction a virgule flottante", x); break;
		default: error(RI, 0x180, 0, "opcode", op);
		}
		if(rd && op == 0 && fn != 16 && fn != 18)
			rdy[rd] = 0;
		if(op >= 8 && op <= 15)
			rdy[rt] = 0;
		if(owner && p >= tbase && p < tend) {
			int o = owner[(p - tbase) / 4];
			if(o) {
				S[o - 1].c += cyc - c0;
				S[o - 1].ic++;
			}
		}
		pc = npc;
		if(br) {
			u64 b0 = cyc;
			slot = p + 4;
			slot_at = icount;
			branch(p, taken, tgt, likely);
			if(owner && p >= tbase && p < tend) {
				int o = owner[(p - tbase) / 4];
				if(o)
					S[o - 1].c += cyc - b0;
			}
			if(taken) {
				npc = tgt;
				if(tgt == p && ((cp0[12] & 7) != 1 || alarm == ~0ull)) { /* boucle vide, que rien d'autre ne peut interrompre */
					if(reset_at == ~0ull)
						die("boucle sans fin", p);
					if(cyc < reset_at)
						cyc = reset_at;
				}
			} else if(likely) {
				pc = p + 8;
				npc = p + 12;
			} else
				npc = nn;
		} else
			npc = nn;
		if(count_all || IN_APPLICATION(p))
			in_app += cyc - c0;
	}
}
