/* Mini-firmware : lance une vraie application (.app ou .sim) dans le simulateur, comme la console, et résume ce qu'elle a fait.
 * - Il la charge à son adresse, branche les fonctions du firmware qu'elle demande, puis appelle dl_main() et AppMain().
 * - Il fait tourner ses tâches comme µC/OS-II : la plus prioritaire de celles qui n'attendent rien garde le processeur.
 * - Il joue toujours la même partie : les mêmes touches aux mêmes moments. Un fichier touches.txt peut en donner une autre.
 * - Il se comporte comme le firmware officiel (versions 1.20 et 1.22), d'après la lecture de son code : rythme donné par
 *   l'horloge temps réel et non par un compteur, pile et registre gp d'une nouvelle tâche, application dans la tâche de
 *   priorité 23 sur une pile de 64 Ko, modes de fsys_fopen(), son sur deux buffers, touches relues toutes les 20 ms,
 *   cache de données vidé à chaque image et à chaque buffer de son, registres de MXU gardés pour chaque tâche, image de
 *   l'écran au début du tas, et rien d'autre que huit adresses entre la fin de la pile de l'application et ce tas.
 * L'horloge avance avec les appels au firmware, pas avec le temps de calcul : ce que fait l'application ne dépend donc pas de
 * la vitesse du SDK. L'application et les fichiers de son dossier sont inclus dans le programme (voir le Makefile).
 * Avec TIMES, il note les cycles passés dans l'application à chaque image. Ses malloc(), realloc() et free() en font partie, car
 * les deux SDK ne les appellent pas aussi souvent.
 * Avec REAL_TIME, l'horloge suit au contraire les cycles de l'application, à 336 MHz, et les fichiers qu'elle a écrits sont
 * affichés à la fin : c'est pour les applications qui se chronomètrent elles-mêmes.
 * Avec KEEP_FILES, les fichiers que l'application a écrits suivent l'image sur la sortie standard : une ligne donne le nom et la
 * taille de chacun, puis vient son contenu.
 * Avec PREEMPT, les tâches prennent aussi le processeur pendant que l'application calcule : à l'heure, si REAL_TIME est là, et
 * sinon à des moments quelconques, ce qui fait apparaître les fautes entre deux tâches.
 * Sortie 1 : dernière image affichée, au format PPM. Sortie 2 : résumé. */
#include "bench.h"
#include <dingoo/audio.h>
#include <dingoo/fsys.h>
#include <dingoo/jz4740.h>
#include <dingoo/keyboard.h>
#include "erreur.h"
#include "polices.h"
typedef struct {
	const char* name;
	const u8 *start, *end;
} file_t;
extern const file_t files[]; /* le dernier n'a pas de nom */
extern const u8 app[];

static const char* problem; /* premier problème rencontré */
static void check(bool ok, const char* text) {
	if(!ok && !problem)
		problem = text;
}
static bool starts(const char* a, const char* b) {
	while(*b)
		if(*a++ != *b++)
			return false;
	return true;
}
static bool same(const char* a, const char* b) {
	for(; *a && *a == *b; a++, b++) {
	}
	return *a == *b;
}
static const char* after_last(const char* s, char c) {
	const char* last = s;
	for(; *s; s++)
		if(*s == c)
			last = s + 1;
	return last;
}
void* _memcpy(void* d, const void* s, size_t n) {
	u8* a = d;
	const u8* b = s;
	while(n--)
		*a++ = *b++;
	return d;
}
void* _memset(void* d, int v, size_t n) {
	u8* a = d;
	while(n--)
		*a++ = v;
	return d;
}

/* ---- Mémoire : remplie de FILL au départ, avec 8 octets à ne pas modifier derrière chaque bloc ---- */
#ifndef FILL
#define FILL 0xA5
#endif
#ifndef SHIFT /* de combien d'octets chaque bloc est décalé par rapport aux lignes du cache */
#define SHIFT 0
#endif
#ifndef STACK_TOP
#define STACK_TOP 0x806BBEA0 /* la pile de l'application est ce que le firmware 1.22 a de plus haut avant le tas */
#endif
#define SCREEN    ((u16*)0x81000000) /* l'image de l'écran est le premier bloc du tas de la console */
#define HEAP      ((u8*)0x81025820)
#define HEAP_SIZE (15u << 20) /* ce qui reste à l'application : le tas de la console fait 16 Mo, firmware compris */
#define TABLE     ((u32*)0x80E80000) /* huit adresses que le firmware écrit au démarrage */
/* Trois zones que le firmware n'emploie pas pendant une application, là où le firmware 1.22 les a. Il en désigne une adresse par
 * deux instructions, lui et addiu, d'après lesquelles malloc() les reconnaît. Elles sont à zéro depuis l'allumage de la console, et
 * l'application doit les rendre à zéro, sans toucher aux 32 octets qui les entourent. Avec BOOK, le lecteur de livres a déjà servi
 * de la première : elle doit rester telle quelle. */
#if STACK_TOP == 0x806BBEA0
static const struct {
	u32 code, made, start, size;
} idle[] = {{0x8001EFB0, 0x802D6B27, 0x802D6928, 672360},  /* livres lus à voix haute */
            {0x80125328, 0x80445EB0, 0x80445EB0, 327680},  /* écho de la musique */
            {0x8002297C, 0x8052FEDC, 0x804FFEE0, 196608}}; /* piles des deux tâches qui jouent une vidéo */
#define IDLES (sizeof idle / sizeof idle[0])
#else
#define IDLES 0 /* un firmware inconnu */
static const struct {
	u32 code, made, start, size;
} idle[1];
#endif
#ifndef BOOK
#define BOOK 0
#endif
#define USED      0x600DB10Cu
#define FREED     0xF4EEB10Cu
/* Comme le firmware : une table de descripteurs de 8 octets, dans l'ordre des adresses, parcourue depuis le début à chaque
 * appel. malloc() prend le premier bloc libre assez grand et le coupe en deux s'il est plus grand, ou ajoute un bloc au
 * sommet ; free() cherche le bloc dans la table, le réunit à ses voisins libres, et rend le dernier bloc au sommet.
 * Chaque bloc commence par un en-tête du banc de 32 octets : taille demandée, marque, puis des zéros. Un bloc occupe sa taille
 * demandée, plus 40 octets et le décalage, arrondie à 32 octets : un bloc libre « demande » ce qu'il faut pour remplir sa
 * place. Les tests qui parcourent les blocs (src/mod_essai.h) comptent de la même façon, et s'arrêtent au sommet. */
#define OVERHEAD (32 + SHIFT + 8)
#define BLOCKS   16384
static struct {
	u32 at, size; /* bit 0 de size : bloc pris */
} block[BLOCKS];
static u32 in_use, peak, blocks, block_count, top;
static void mark(u32 at, u32 size, u32 kind) {
	u32* head = (u32*)(HEAP + at);
	head[0] = size - OVERHEAD;
	head[1] = kind;
}
/* Au départ, pour que malloc() ne coûte rien de plus dans les mesures. De start à end, multiples de 32. */
static void fill(void* start, void* end, u32 value) {
	u32* p = start;
	for(; p < (u32*)end; p += 8)
		p[0] = p[1] = p[2] = p[3] = p[4] = p[5] = p[6] = p[7] = value;
}
static void idle_begin(void) {
	u32 i, k;
	for(i = 0; i < IDLES; i++) {
		u32* code = (u32*)idle[i].code;
		code[0] = 0x3C050000 | ((idle[i].made + 0x8000) >> 16);
		code[1] = 0x24A50000 | (idle[i].made & 0xFFFF);
		for(k = 1; k <= 8; k++)
			((u32*)idle[i].start)[-k] = ((u32*)(idle[i].start + idle[i].size))[k - 1] = USED + k;
	}
	if(BOOK && IDLES)
		*(u32*)(idle[0].start + idle[0].size - 100 * 4) = BOOK;
}
static void idle_end(void) {
	u32 i, k, used = 0, around = 0, book = 0;
	if(BOOK && IDLES) {
		book = *(u32*)(idle[0].start + idle[0].size - 100 * 4) != BOOK;
		*(u32*)(idle[0].start + idle[0].size - 100 * 4) = 0;
	}
	for(i = 0; i < IDLES; i++) {
		const u32 *p = (const u32*)idle[i].start, *end = (const u32*)(idle[i].start + idle[i].size);
		for(k = 1; k <= 8; k++)
			around += p[-k] != USED + k || end[k - 1] != USED + k;
		for(; p != end; p++)
			used += *p != 0;
	}
	check(!book, "la memoire du lecteur de livres a ete prise alors qu'elle servait");
	check(!used, "memoire du firmware qui n'est pas rendue a zero");
	check(!around, "ecriture autour de la memoire du firmware");
}
static void* fw_malloc(u32 n) {
	u32 size = (n + OVERHEAD + 31) & ~31u, i, k, *head;
	if(n > HEAP_SIZE) /* plus que la mémoire de la console : c'est à l'application de le voir */
		return 0;
	for(i = 0; i < block_count; i++)
		if(!(block[i].size & 1) && block[i].size >= size)
			break;
	if(i == block_count) { /* aucun trou assez grand : un bloc de plus au sommet */
		if(top + size > HEAP_SIZE || block_count == BLOCKS)
			return 0;
		block[i].at = top;
		top += size;
		block_count++;
		if(top < HEAP_SIZE)
			((u32*)(HEAP + top))[1] = 0; /* pas de reste d'un ancien bloc : c'est ici que s'arrêtent les tests qui les parcourent */
	} else if(block[i].size > size) { /* le reste du trou devient un bloc libre : la suite de la table recule */
		if(block_count == BLOCKS)
			return 0;
		for(k = block_count++; k > i + 1; k--)
			block[k] = block[k - 1];
		block[i + 1].at = block[i].at + size;
		block[i + 1].size = block[i].size - size;
		mark(block[i + 1].at, block[i + 1].size, FREED);
	}
	block[i].size = size | 1;
	head = (u32*)(HEAP + block[i].at);
	head[0] = n;
	head[1] = USED;
	head[2] = head[3] = head[4] = head[5] = head[6] = head[7] = 0;
	for(k = 0; k < 8; k++)
		((u8*)(head + 8) + SHIFT)[n + k] = FILL;
	blocks++;
	in_use += n;
	if(in_use > peak)
		peak = in_use;
	return (u8*)(head + 8) + SHIFT;
}
/* Retire de la table les blocs de first à first + n - 1 */
static void drop(u32 first, u32 n) {
	u32 k;
	for(k = first; k + n < block_count; k++)
		block[k] = block[k + n];
	block_count -= n;
}
static void fw_free(void* p) {
	u32 *head = (u32*)((u8*)p - SHIFT) - 8, at = (u8*)head - HEAP, i, k;
	if(!p)
		return;
	for(i = 0; i < block_count && block[i].at != at; i++) {
	}
	if((u8*)p < HEAP || i == block_count || !(block[i].size & 1) || head[1] != USED) {
		check(false, "free() d'un bloc inconnu");
		return;
	}
	for(k = 0; k < 8; k++)
		check(((u8*)p)[head[0] + k] == FILL, "ecriture apres la fin d'un bloc");
	blocks--;
	in_use -= head[0];
	block[i].size &= ~1u;
	if(i + 1 < block_count && !(block[i + 1].size & 1)) { /* le bloc suivant est libre */
		block[i].size += block[i + 1].size;
		drop(i + 1, 1);
	}
	if(i && !(block[i - 1].size & 1)) { /* celui d'avant aussi */
		block[i - 1].size += block[i].size;
		drop(i, 1);
		i--;
	}
	if(i + 1 == block_count) { /* le dernier bloc : le sommet redescend */
		top = block[i].at;
		block_count--;
		((u32*)(HEAP + top))[1] = 0;
	} else
		mark(block[i].at, block[i].size, FREED);
}
/* Comme le firmware : toujours un nouveau bloc, même plus petit, et sa copie de 32 octets par tour, avec les mêmes pref */
static void* fw_realloc(void* p, u32 n) {
	u8* q = fw_malloc(n);
	if(p && q) {
		u32 old = ((u32*)((u8*)p - SHIFT))[-8], left = old < n ? old : n;
		const u32* s = p;
		u32* d = (u32*)q;
		for(; left >= 32; left -= 32, s += 8, d += 8) {
			u32 a = s[0], b = s[1], c = s[2], e = s[3];
			if(left > 348)
				__asm__ __volatile__("pref 0, 96(%0)\n\tpref 30, 96(%1)" : : "r"(s), "r"(d));
			d[0] = a, d[1] = b, d[2] = c, d[3] = e;
			a = s[4], b = s[5], c = s[6], e = s[7];
			d[4] = a, d[5] = b, d[6] = c, d[7] = e;
		}
		_memcpy(d, s, left);
		fw_free(p);
	}
	return q;
}

/* ---- Tâches ---- */
#ifndef TICK
#define TICK    10010u /* µs : l'horloge temps réel de la console donne 99,9 pas par seconde */
#endif
#define NEVER   0xFFFFFFFFu
#define PLAYER  23 /* priorité de la tâche principale du firmware : l'application y tourne */
#define TASKS   64
typedef struct {
	u32 count;
	bool used;
} sem_t;
#define SEMS 20 /* ce que le firmware laisse à peu près à l'application */
static sem_t sems[SEMS];
static u32 now; /* µs */
static struct {
	u32* sp; /* sa pile, 0 si la tâche n'existe pas */
	void (*run)(void*);
	void* data;
	u32 wake; /* moment où elle repart */
	sem_t* waits;
} task[TASKS]; /* une seule tâche par priorité */
static u32 current = PLAYER, created, alone, *deleted;
static u32 mxu[TASKS][16]; /* registres xr1 à xr16 des tâches qui n'ont pas le processeur, si le simulateur les garde */
extern void switch_to(u32** save, u32* sp);
extern int on_stack(void* function, u32 argument, u32* top);
extern void interrupt(void);
static void counters(void);
/* interrupt() est appelée par le simulateur quand l'application calcule depuis longtemps sans rien demander au firmware, ou
 * quand elle exécute l'instruction pause. $27 contient l'adresse où elle en était. */
asm(".text\n.set noreorder\n.set noat\n"
    ".globl switch_to\nswitch_to:\n"
    "addiu $29,$29,-48\n sw $16,0($29)\n sw $17,4($29)\n sw $18,8($29)\n sw $19,12($29)\n sw $20,16($29)\n"
    "sw $21,20($29)\n sw $22,24($29)\n sw $23,28($29)\n sw $30,32($29)\n sw $31,36($29)\n sw $28,40($29)\n sw $29,0($4)\n"
    "move $29,$5\n lw $16,0($29)\n lw $17,4($29)\n lw $18,8($29)\n lw $19,12($29)\n lw $20,16($29)\n"
    "lw $21,20($29)\n lw $22,24($29)\n lw $23,28($29)\n lw $30,32($29)\n lw $31,36($29)\n lw $28,40($29)\n"
    "jr $31\n addiu $29,$29,48\n"
    /* on_stack(fonction, argument, sommet) : appelle une fonction de l'application sur la pile de 64 Ko */
    ".globl on_stack\non_stack:\n"
    /* le registre gp n'est pas celui de l'application */
    "addiu $6,$6,-16\n sw $29,0($6)\n sw $31,4($6)\n move $29,$6\n move $25,$4\n lui $28,0x900d\n ori $28,$28,0xcafe\n"
    "jalr $25\n move $4,$5\n"
    "lw $31,4($29)\n lw $29,0($29)\n jr $31\n nop\n"
    /* le firmware range 192 octets sur la pile de la tâche à chaque interruption */
    ".globl interrupt\ninterrupt:\n"
    "addiu $29,$29,-192\n sw $1,16($29)\n sw $2,20($29)\n sw $3,24($29)\n sw $4,28($29)\n sw $5,32($29)\n sw $6,36($29)\n"
    "sw $7,40($29)\n sw $8,44($29)\n sw $9,48($29)\n sw $10,52($29)\n sw $11,56($29)\n sw $12,60($29)\n sw $13,64($29)\n"
    "sw $14,68($29)\n sw $15,72($29)\n sw $24,76($29)\n sw $25,80($29)\n sw $31,84($29)\n sw $27,88($29)\n mfhi $8\n"
    "mflo $9\n sw $8,92($29)\n jal interrupted\n sw $9,96($29)\n lw $8,92($29)\n lw $9,96($29)\n mthi $8\n mtlo $9\n"
    "lw $1,16($29)\n lw $2,20($29)\n lw $3,24($29)\n lw $4,28($29)\n lw $5,32($29)\n lw $6,36($29)\n lw $7,40($29)\n"
    "lw $8,44($29)\n lw $9,48($29)\n lw $10,52($29)\n lw $11,56($29)\n lw $12,60($29)\n lw $13,64($29)\n lw $14,68($29)\n"
    "lw $15,72($29)\n lw $24,76($29)\n lw $25,80($29)\n lw $31,84($29)\n lw $27,88($29)\n jr $27\n addiu $29,$29,192\n"
    ".set at\n.set reorder\n");
static void finish(const char* why);
static bool masked; /* interruptions coupées par OSCPUSaveSR() : aucune autre tâche ne peut passer */
#ifdef PREEMPT
#define PREEMPTIVE 1 /* interruptions dans l'application seulement : le firmware de la console les coupe aussi */
#else
#define PREEMPTIVE 0
#endif
/* Nombre d'instructions avant la prochaine interruption, si l'application n'appelle pas le firmware d'ici là */
static u32 patience(void) {
#if defined PREEMPT && defined REAL_TIME
	return 168000; /* environ une demi-milliseconde */
#elif defined PREEMPT
	static u32 seed = 1;
	seed = seed * 1103515245u + 12345u;
	return 100 + (seed >> 16) % (seed >> 31 ? 1000 : 30000);
#else
	return 100000000;
#endif
}
/* Passe à la plus prioritaire des tâches prêtes. S'il n'y en a pas, le temps avance jusqu'au prochain réveil. */
static void schedule(void) {
	u32 i, next, first, old = current;
	check(!masked, "attente avec les interruptions coupees");
	do {
		next = TASKS;
		first = NEVER;
		for(i = TASKS; i--;)
			if(task[i].sp && task[i].wake <= now)
				next = i;
			else if(task[i].sp && task[i].wake < first)
				first = task[i].wake;
		if(next == TASKS) {
			if(first == NEVER) {
				while(REG_WDT_TCER & 1) { /* la console va redémarrer */
				}
				finish("toutes les taches attendent");
			}
			now = first;
		}
	} while(next == TASKS);
	current = next;
	counters();
	if(next != old) {
		sc(9014, 1, (long)mxu[old], 0);
		sc(9014, 0, (long)mxu[next], 0);
		switch_to(task[old].sp ? &task[old].sp : &deleted, task[next].sp);
	}
}
/* Le temps passe. Les tâches plus prioritaires se réveillent pendant ce temps : chacune prend le processeur au bon moment. */
static void spend(u32 us) {
#ifdef REAL_TIME
	static u32 seen;
	u32 passed = ((u32)sc(9012, 0, 0, 0) - seen) / 336;
	seen += passed * 336;
	now += passed;
#endif
	alone = 0;
	sc(9010, (long)interrupt, patience(), PREEMPTIVE);
	do {
		u32 i, next = us;
		for(i = 0; i < current; i++)
			if(task[i].sp && task[i].wake > now && task[i].wake - now < next)
				next = task[i].wake - now;
		now += next;
		us -= next;
		schedule();
	} while(us);
}
static void wait(u32 us) {
	task[current].wake = us == NEVER ? NEVER : now + us;
	spend(0);
}
/* Comme OSTimeDly() : jusqu'au énième pas d'horloge à venir, donc moins de n pas entiers */
static void wait_ticks(u32 ticks) { wait((now / TICK + ticks) * TICK - now); }
/* L'application attend sans doute un résultat d'une autre tâche : le temps passe jusqu'au prochain réveil de l'une d'elles. S'il
 * n'y en a pas, elle calcule peut-être : elle a encore droit à 500 millions d'instructions, avec peu d'interruptions, car elles
 * comptent dans les durées. */
void interrupted(void) {
	u32 i, first = NEVER;
#ifdef PREEMPT
	if(masked) { /* elle attend un peu */
		sc(9010, (long)interrupt, 50, 1);
		return;
	}
#ifdef REAL_TIME
	spend(0);
	return;
#endif
#endif
	for(i = 0; i < TASKS; i++)
		if(i != current && task[i].sp && task[i].wake > now && task[i].wake < first)
			first = task[i].wake;
	if(first == NEVER && ++alone > 5)
		finish("l'application attend sans fin");
#ifdef PREEMPT
	alone = 0;
	sc(9010, (long)interrupt, patience(), PREEMPTIVE);
#else
	sc(9010, (long)interrupt, first == NEVER ? 100000000 : 1000000, 0);
#endif
	if(first != NEVER)
		now = first;
	schedule();
}
static void start_task(void) {
	task[current].run(task[current].data);
	finish("une tache s'est terminee sans OSTaskDel()");
}
/* OSTaskCreate() du firmware : ptos est le dernier mot de la pile, et la tâche démarre avec sp = ptos + 4 et gp = 0x900dcafe.
 * Les priorités 2, 36, 62 et 63 sont celles de tâches du firmware. */
static int fw_task_create(void (*run)(void*), void* data, u32* stack, u8 prio) {
	if(prio >= TASKS)
		return 42; /* OS_PRIO_INVALID */
	if(task[prio].sp || prio == 2 || prio == 36 || prio >= 62)
		return 40; /* OS_PRIO_EXIST */
	check(((u32)stack & 7) == 4, "pile d'une tache mal alignee");
	task[prio].sp = (u32*)((u32)stack + 4 - 48);
	task[prio].sp[9] = (u32)start_task;
	task[prio].sp[10] = 0x900dcafe;
	task[prio].run = run;
	task[prio].data = data;
	task[prio].wake = now;
	task[prio].waits = 0;
	_memset(mxu[prio], 0xEE, sizeof mxu[prio]);
	mxu[prio][15] = 3; /* xr16 : l'unité est en marche */
	created++;
	schedule();
	return 0;
}
static int fw_task_del(u8 prio) {
	if(prio == 0xFF)
		prio = current;
	if(prio >= TASKS || !task[prio].sp)
		return 41; /* OS_PRIO_ERR */
	task[prio].sp = 0;
	schedule(); /* ne revient pas si la tâche se supprime elle-même */
	return 0;
}
/* Horloges. Les pas viennent de l'horloge temps réel (RTC) : son compteur de « secondes » compte en fait les pas depuis
 * l'allumage. Aucun compteur du TCU ne tourne tant que l'application n'en lance pas un : il avance alors avec le temps du
 * banc, à partir du quartz de 12 MHz ou de celui de 32 768 Hz. Avec NO_TIMER, ces compteurs restent à zéro. */
static u32 counter_start[8];
static bool counter_on[8];
static u32 keys_at(u32 t);
/* Les broches du port D (3) ou du port C (2) à un moment donné */
static u32 key_pins(u32 t, u32 port) {
	/* Touches : broche du port D pour chaque bit de l'état que donne le firmware (START est sur la broche 17 du port C) */
	static const u8 pin[12][2] = {{0, 31}, {1, 21}, {2, 6}, {19, 16}, {6, 20}, {27, 27},
	                              {5, 28}, {18, 18}, {14, 8}, {15, 29}, {17, 10}, {29, 7}};
	u32 i, held = keys_at(t), d = ~0u;
	if(port == 2)
		return held >> 11 & 1 ? ~(1u << 17) : ~0u;
	for(i = 0; i < 12; i++)
		if(held >> pin[i][1] & 1)
			d &= ~(1u << pin[i][0]); /* une broche est à 0 tant que sa touche est enfoncée */
	return d;
}
static void counters(void) {
	u32 i;
	REG_GPIO_PXPIN(3) = key_pins(now / TICK, 3);
	REG_GPIO_PXPIN(2) = key_pins(now / TICK, 2);
	BENCH_NOW = now;
	REG_RTC_RSR = now / TICK;
#ifndef NO_TIMER
	for(i = 0; i < 8; i++) {
		u32 control = REG_TCU_TCSR(i), steps = (REG_TCU_TDFR(i) & 0xFFFF) + 1, d, count = 0, shift = 2 * (control >> 3 & 7);
		if(!(REG_TCU_TER >> i & 1)) {
			counter_on[i] = false;
			continue;
		}
		if(!counter_on[i]) {
			counter_on[i] = true;
			counter_start[i] = now;
		}
		d = now - counter_start[i];
		if(control & 4) { /* quartz de 12 MHz : 12 pas par microseconde, avant division */
			unsigned long long steps12 = (unsigned long long)d * 12;
			u32 high = steps12 >> 32, low = (u32)steps12;
			count = shift ? low >> shift | high << (32 - shift) : low;
		} else if(control & 2) /* 32 768 Hz : 512 pas pour 15 625 microsecondes */
			count = (d / 15625 * 512 + d % 15625 * 512 / 15625) >> shift;
		REG_TCU_TCNT(i) = count % steps;
	}
#endif
}
static u32 late; /* temps à compter quand les interruptions seront remises en marche */
static u32 fw_save_sr(void) {
	u32 old = masked;
	masked = true;
	return old;
}
static void fw_restore_sr(u32 old) {
	u32 us = late;
	masked = old;
	if(!masked && us) {
		late = 0;
		spend(us);
	}
}
static void fw_time_dly(u32 ticks) {
	if(ticks)
		wait_ticks(ticks);
}
/* Lire l'heure prend un peu de temps : une application qui attend en la relisant sans arrêt finit par la voir changer */
#ifndef READING
#define READING 20
#endif
static u32 fw_time_get(void) {
	if(masked)
		late += READING;
	else
		spend(READING);
	return now / TICK;
}
static u32 fw_tick_count(void) { /* GetTickCount() : des microsecondes, mais par pas de 10 ms */
	spend(READING);
	return now / TICK * 10000;
}
static void fw_delay_ms(u32 ms) { spend(ms * 1000); }
static void fw_delay_us(u32 us) { spend(us); }
static sem_t* fw_sem_create(u16 count) {
	u32 i;
	for(i = 0; i < SEMS; i++)
		if(!sems[i].used) {
			sems[i].used = true;
			sems[i].count = count;
			return &sems[i];
		}
	check(false, "trop de semaphores");
	return 0;
}
static void* fw_sem_del(sem_t* sem, u8 option, u8* error) {
	(void)option;
	check(sem != 0 && sem->used, "OSSemDel() d'un semaphore inconnu");
	if(sem)
		sem->used = false;
	*error = 0;
	return 0;
}
static void fw_sem_pend(sem_t* sem, u16 timeout, u8* error) {
	check(sem != 0 && sem->used, "semaphore nul ou supprime");
	*error = 0;
	if(sem->count) {
		sem->count--;
		return;
	}
	task[current].waits = sem;
	if(timeout)
		wait_ticks(timeout);
	else
		wait(NEVER);
	if(task[current].waits)
		*error = 10; /* OS_TIMEOUT */
	task[current].waits = 0;
}
static int fw_sem_post(sem_t* sem) {
	u32 i;
	check(sem != 0 && sem->used, "semaphore nul ou supprime");
	for(i = 0; i < TASKS && !(task[i].sp && task[i].waits == sem); i++) {
	}
	if(i == TASKS) {
		sem->count++;
		return 0;
	}
	task[i].waits = 0;
	task[i].wake = now;
	schedule();
	return 0;
}

/* ---- Écran : lu en mémoire vive comme le fait le DMA, donc sans ce qui est resté dans le cache ---- */
static u16 shown[320 * 240] __attribute__((aligned(32)));
static u32 images, images_sum;
/* L'écran d'erreur du SDK travaille avec les interruptions coupées (Status.EXL ou Status.IE) : plus rien d'autre ne tourne. Le simulateur
 * change alors les touches aux moments voulus, pendant 12 secondes, et l'heure suit les cycles de l'application. */
static u32 errors, error_now, error_cycles;
static bool interrupts_on(void) {
	u32 status;
	asm volatile("mfc0 %0, $12" : "=r"(status));
	return (status & 7) == 1;
}
static void error_shown(void) {
	u32 t, changes = 0;
	if(errors++) {
		now = error_now + ((u32)sc(9012, 0, 0, 0) - error_cycles) / 336;
		return;
	}
	error_now = now;
	error_cycles = sc(9012, 0, 0, 0);
	for(t = now / TICK + 1; t < now / TICK + 1200 && changes < 32; t++)
		if(keys_at(t) != keys_at(t - 1)) {
			u32 wait = (t * TICK - now) * 336;
			sc(9009, GPIO_PXPIN(3) & 0x1FFFFFFF, key_pins(t, 3), wait);
			sc(9009, GPIO_PXPIN(2) & 0x1FFFFFFF, key_pins(t, 2), wait);
			changes++;
		}
}
/* Le vrai firmware garde l'adresse de l'image dans une variable. L'application peut la retrouver : lcd_get_frame() appelle, à sa
 * onzième instruction, une fonction qui ne fait que la lire, et la fonction qui suit lcd_get_cframe() donne l'adresse de la mémoire
 * de la sortie télé. Celles-ci ont la même forme. */
u32 screen_at = (u32)SCREEN;
#define TELEVISION 0x8026A000 /* 393 216 octets, là où le firmware 1.22 les a */
void *fw_lcd_get(void), *fw_lcd_get_cframe(void);
asm("	.text\n	.set push\n	.set noreorder\n	.globl fw_lcd_get\n	.globl fw_lcd_get_cframe\n"
    "fw_lcd_get:\n	addiu $29, $29, -24\n	sw $31, 16($29)\n	.rept 8\n	nop\n	.endr\n	jal 1f\n	nop\n"
    "	lw $31, 16($29)\n	jr $31\n	addiu $29, $29, 24\n"
    "1:	lui $2, %hi(screen_at)\n	jr $31\n	lw $2, %lo(screen_at)($2)\n"
    "fw_lcd_get_cframe:\n	jr $31\n	move $2, $0\n	.rept 4\n	nop\n	.endr\n"
    "	lui $2, 0x8027\n	jr $31\n	addiu $2, $2, -0x6000\n	.set pop\n");
#ifdef TIMES
#define SHOWN_TIMES 1024
static u32 when[SHOWN_TIMES];
#endif
/* Le firmware vide tout le cache de données avant de lancer le transfert : l'application n'a pas à le faire */
static void fw_lcd_set(void) {
	u32 i;
#ifdef TIMES
	if(images < SHOWN_TIMES)
		when[images] = sc(9012, 0, 0, 0);
#endif
	sc(9005, 0, 0, 0);
	for(i = 0; i < sizeof shown; i += 32)
		asm volatile(".set push\n.set mips32\ncache 0x11, 0(%0)\n.set pop" : : "r"((u8*)shown + i));
	sc(9007, (long)shown, screen_at, sizeof shown);
	REG_DMAC_DSAR(0) = (screen_at & 0x1FFFFFFF) + sizeof shown; /* comme à la fin du transfert */
	if(!interrupts_on()) {
		error_shown();
		return;
	}
	images++;
	images_sum = (images_sum ^ crc(shown, sizeof shown)) * 16777619u;
#ifdef REAL_TIME
	spend(0);
#else
	spend(2 * TICK);
#endif
}

/* ---- Touches : A au bout d'une seconde, puis les autres. Ensuite, de quoi quitter l'application : START et SELECT deux fois,
 * puis A trois fois pour fermer des messages, et ainsi de suite. ---- */
#define KEY(n) (1u << (n))
static u32 last_tick = 800; /* le joueur éteint la console : _sys_judge_event() rend -1 */
/* Lignes de touches.txt : un moment, en ticks, et ce que le joueur appuie pendant 10 ticks. S : START. Q : START et SELECT.
 * F : le joueur éteint la console. */
static struct {
	u32 when, status;
} press[32];
static u32 presses;
static void read_keys(const char* s) {
	static const char names[] = "ABXYLRSQ^v<>";
	static const u32 status[] = {KEY(31), KEY(21), KEY(16), KEY(6),  KEY(8),  KEY(29), KEY(11), KEY(11) | KEY(10),
	                             KEY(20), KEY(27), KEY(28), KEY(18)};
	u32 i, t = 0;
	for(; *s; s++) {
		if(*s >= '0' && *s <= '9')
			t = 10 * t + *s - '0';
		else if(*s == '\n')
			t = 0;
		else if(*s == 'F')
			last_tick = t;
		else
			for(i = 0; names[i]; i++)
				if(*s == names[i] && presses < 32) {
					press[presses].when = t;
					press[presses++].status = status[i];
				}
	}
}
static u32 keys_at(u32 t) {
	u32 i, status = 0;
	if(presses) {
		for(i = 0; i < presses; i++)
			if(t - press[i].when < 10)
				status |= press[i].status;
		return status;
	}
	if(t < 100)
		return 0;
	if(t < 110)
		return KEY(31); /* A */
	if(t < 150)
		return KEY(20) | KEY(18); /* haut, droite */
	if(t < 160)
		return KEY(16); /* X */
	if(t < 200)
		return KEY(27) | KEY(28); /* bas, gauche */
	if(t < 210)
		return KEY(29); /* R */
	if(t < 250 || (t - 250) % 70 >= 10) /* plus d'une demi-seconde entre deux touches : la SML peut les ignorer aussi longtemps */
		return 0;
	return (t - 250) / 70 % 5 < 2 ? KEY(11) | KEY(10) : KEY(31);
}
/* Le firmware relit les touches 20 ms après le premier appui, puis toutes les 20 ms tant que l'une d'elles est enfoncée.
 * « pressed » et « released » ne valent que pour la dernière lecture. X tenu 0,92 s : _sys_judge_event() renvoie -2, puis de
 * nouveau toutes les 100 ms. */
static u32 key_state, key_down, key_up, scanned, x_held;
static bool x_event;
static void scan_keys(void) {
	u32 last = now / TICK / 2;
	if(last - scanned > 1000)
		scanned = last - 1000;
	while(scanned < last) {
		u32 status = (scanned++, keys_at(scanned * 2 - (key_state ? 0 : 2)));
		if(status || key_state) {
			key_down = status & ~key_state;
			key_up = key_state & ~status;
			key_state = status;
		}
		x_held = status & KEY(16) ? x_held + 1 : 0;
		if(x_held >= 46 && (x_held - 46) % 5 == 0)
			x_event = true;
	}
}
static void check_end(void) {
	if(now > (last_tick + 400) * TICK)
		finish("l'application ne se termine pas");
}
static void fw_keys(KEY_STATUS* k) {
	scan_keys();
	k->pressed = key_down;
	k->released = key_up;
	k->status = key_state;
	spend(TICK / 20);
	check_end();
}
static int fw_judge(void) {
	spend(TICK / 20);
	check_end();
	scan_keys();
	if(now > last_tick * TICK)
		return -1;
	if(x_event) {
		x_event = false;
		return -2;
	}
	return 0;
}

/* ---- Son, comme le firmware : deux buffers, de 8 192 échantillons au plus. waveout_write() en remplit un par morceau et
 * attend qu'il y en ait un de libre. Neuf fréquences existent : toute autre est jouée à 8 000 Hz. Le 8 bits est inaudible. ---- */
static waveout_args sound;
static u32 sound_bytes, sound_sum = 2166136261u, sound_end[2]; /* fin des deux derniers morceaux reçus */
static bool sound_open;
static void* fw_wave_open(waveout_args* args) {
	static const u32 rates[9] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000};
	u32 i;
	check(!sound_open, "sortie audio deja ouverte");
	check(args->channel - 1u < 2 && args->volume <= 30, "format audio inconnu");
	check(args->format == 16, "son en 8 bits : inaudible sur la console");
	sound = *args;
	for(i = 0; i < 9 && rates[i] != args->sample_rate; i++) {
	}
	if(i == 9) {
		check(false, "frequence audio inconnue du firmware : son joue a 8000 Hz");
		sound.sample_rate = 8000;
	}
	sound_open = true;
	return (void*)1; /* toujours 1 : il n'y a qu'une sortie */
}
static int fw_wave_can_write(void) { return sound_end[0] <= now; } /* un des deux buffers est libre */
static int fw_wave_close_now(void) {
	check(sound_open, "fermeture d'une sortie audio qui n'est pas ouverte");
	sound_open = false;
	return 1;
}
static int fw_wave_close(void) { /* attend la fin du son déjà donné */
	if(sound_end[1] > now)
		wait(sound_end[1] - now);
	return fw_wave_close_now();
}
static int fw_wave_write(void* inst, const u8* data, int bytes) {
	u32 frame = sound.channel * 2, most = 8192 * frame;
	int i, done = 0;
	(void)inst;
	check(sound_open, "son joue sans sortie audio");
	if(bytes <= 0)
		return -1;
	for(i = 0; i < bytes; i++)
		sound_sum = (sound_sum ^ data[i]) * 16777619u;
	sound_bytes += bytes;
	while(done < bytes) {
		u32 part = (u32)(bytes - done) < most ? (u32)(bytes - done) : most, us;
		if(sound_end[0] > now)
			wait(sound_end[0] - now);
		us = part / frame * 40000u / (sound.sample_rate / 25);
		sound_end[0] = sound_end[1];
		sound_end[1] = (sound_end[1] > now ? sound_end[1] : now) + us;
		sc(9005, 0, 0, 0); /* le firmware vide le cache de données à chaque morceau */
		done += part;
	}
	return bytes;
}

/* ---- Fichiers : ceux du dossier de l'application, et ceux qu'elle crée. Tous les dossiers se confondent, mais ceux que crée
 * fsys_mkdir() existent, et sont vides. ---- */
#define CARD      ((u8*)0x82C00000)
#ifndef CARD_SIZE
#define CARD_SIZE (1u << 20) /* place pour chaque fichier créé : au-delà, la carte est pleine */
#endif
#define NEW_FILES ((16u << 20) / CARD_SIZE)
static struct {
	char name[64]; /* vide si la place est libre */
	u32 size;
	bool shown;            /* un message l'a annoncé, avec cette taille et cette somme */
	u32 shown_size, shown_crc;
} new_file[NEW_FILES];
static struct handle {
	const u8* data; /* 0 si le fichier est fermé */
	const police_t* font; /* dans le lecteur z: */
	u32 size, pos;
	int number; /* dans new_file, ou -1 */
	bool read, write, append;
	bool changed; /* sa taille n'est pas encore dans le dossier */
} handle[16];
static u32 files_read;
/* Un seul verrou pour tous les fichiers, comme le firmware : après une erreur dans l'une de ces fonctions, les autres attendent sans fin.
 * Pendant l'écran d'erreur, la carte prend du temps, et les autres tâches tournent. */
static bool card_busy;
static void card_take(void) {
	while(card_busy)
		wait(NEVER);
	card_busy = true;
	if(errors)
		wait_ticks(2);
}
static void card_give(void) { card_busy = false; }
static struct handle* new_handle(void) {
	u32 i;
	for(i = 0; i < 16; i++)
		if(!handle[i].data) {
			handle[i].font = 0;
			return &handle[i];
		}
	check(false, "trop de fichiers ouverts");
	return 0;
}
/* Sur la carte, les noms ne distinguent pas les majuscules */
static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool same_name(const char* a, const char* b) {
	for(; *a && lower(*a) == lower(*b); a++, b++) {
	}
	return lower(*a) == lower(*b);
}
static const file_t* find(const char* path) {
	const file_t* f;
	const char* name = after_last(path, '\\');
	for(f = files; f->name && !same_name(f->name, name); f++) {
	}
	return f->name ? f : 0;
}
static void set_name(u32 i, const char* path) {
	u32 k;
	path = after_last(path, '\\');
	for(k = 0; k < sizeof new_file[i].name - 1 && (new_file[i].name[k] = path[k]); k++) {
	}
	new_file[i].name[k] = 0;
	new_file[i].shown = false;
}
static int find_new(const char* path) {
	int i;
	for(i = 0; i < NEW_FILES; i++)
		if(new_file[i].name[0] && same_name(new_file[i].name, after_last(path, '\\')))
			return i;
	return -1;
}
/* Le lecteur caché z:, où la console garde ce qu'il lui faut pour démarrer. Il n'a ici que les polices, inventées : voir polices.h */
static bool hidden(const char* path) { return lower(path[0]) == 'z'; } /* même sans les deux-points */
static const police_t* find_font(const char* path) {
	static const char start[] = "z:\\system\\font\\";
	u32 i;
	for(i = 0; start[i]; i++)
		if(lower(path[i]) != start[i])
			return 0;
	for(path += i, i = 0; i < POLICES; i++)
		if(same_name(polices[i].name, path))
			return &polices[i];
	return 0;
}
/* Modes de fsys_fopen(), comme le firmware : r, w ou a, puis b, t, f ou +. Avec +, le fichier n'est PAS vidé, même après w.
 * Le firmware recopie le mode dans 10 octets et le chemin dans 260 caractères, sans contrôle : au-delà, il écrase sa mémoire.
 * Il renvoie -1, et non NULL, quand la mémoire lui manque : ici, pour un nom qui contient « sans_memoire ».
 * Un fichier du dossier de l'application n'est jamais modifié : l'écriture se fait dans une copie. */
static void* fw_open(const char* path, const char* mode) {
	const file_t* f = find(path);
	struct handle* h;
	bool both = false, empty;
	int i, n = find_new(path);
	for(i = 0; path[i]; i++) {
	}
	check(i <= 260, "chemin de plus de 260 caracteres donne au firmware");
	for(i = 0; mode[i]; i++)
		both |= mode[i] == '+';
	check(i < 10, "mode de fopen() de 10 caracteres ou plus donne au firmware");
	if(mode[0] != 'r' && mode[0] != 'w' && mode[0] != 'a')
		return 0;
	for(i = 0; path[i]; i++)
		if(starts(path + i, "sans_memoire"))
			return (void*)-1;
	h = new_handle();
	if(h && hidden(path)) {
		check(mode[0] == 'r' && !both, "fichier de z: ouvert en ecriture : la console ne demarrerait peut-etre plus");
		h->font = find_font(path);
		h->data = (const u8*)h->font;
		h->size = h->font ? police_size(h->font) : 0;
		h->pos = 0;
		h->read = true;
		h->write = h->changed = false;
		files_read += h->data != 0;
		return h->data ? h : 0;
	}
	if(!h || (mode[0] == 'r' && !f && n < 0))
		return 0;
	empty = mode[0] == 'w' && !both;
	h->read = mode[0] == 'r' || both;
	h->write = mode[0] != 'r' || both;
	h->append = mode[0] == 'a';
	if(h->write && n < 0) {
		for(n = 0; n < NEW_FILES - 1 && new_file[n].name[0]; n++) {
		}
		check(!new_file[n].name[0], "trop de fichiers crees");
		set_name(n, path);
		new_file[n].size = f && !empty ? f->end - f->start : 0;
		_memcpy(CARD + n * CARD_SIZE, f ? f->start : 0, new_file[n].size);
	}
	if(empty)
		new_file[n].size = 0;
	files_read += mode[0] == 'r';
	h->number = n;
	h->pos = 0;
	h->data = n < 0 ? f->start : CARD + n * CARD_SIZE;
	h->size = n < 0 ? f->end - f->start : new_file[n].size;
	h->changed = false;
	return h;
}
/* Comme le firmware : un fichier ouvert connaît sa taille du moment où il a été ouvert et de ses propres écritures. Le dossier,
 * que lisent les autres, ne la reçoit qu'à la fermeture ou avec fsys_flush_cache(). */
static u32 size_of(struct handle* h) { return h->size; }
static void write_entry(struct handle* h) {
	if(h->changed)
		new_file[h->number].size = h->size;
	h->changed = false;
}
static int fw_flush(void) {
	u32 i;
	for(i = 0; i < 16; i++)
		if(handle[i].data)
			write_entry(&handle[i]);
	return 0;
}
/* Annonce le fichier qui vient d'être écrit, sauf s'il est resté le même depuis la dernière fois */
static void show(int n) {
	u32 size = new_file[n].size, sum = crc(CARD + n * CARD_SIZE, size);
	if(new_file[n].shown && new_file[n].shown_size == size && new_file[n].shown_crc == sum)
		return;
	new_file[n].shown = true;
	new_file[n].shown_size = size;
	new_file[n].shown_crc = sum;
	if(starts(new_file[n].name, "muet")) /* écrit des centaines de fois : voir pannes.h */
		return;
	out(2, "  fichier cree : ");
	out(2, new_file[n].name);
	if(errors) { /* crash.txt : il contient des adresses, qui changent avec chaque version du SDK */
		out(2, "\n");
		return;
	}
	out(2, " ");
	outu(2, size, 0);
	out(2, " octets ");
	outx(2, sum);
	out(2, "\n");
}
static int fw_close(struct handle* h) {
	if(!h || h == (void*)-1) {
		check(false, "fsys_fclose() sans fichier");
		return -1;
	}
	check(h->data != 0, "fclose() d'un fichier deja ferme");
	write_entry(h);
	if(h->write)
		show(h->number);
	h->data = 0;
	return 0;
}
static u32 fw_read(void* p, u32 size, u32 n, struct handle* h) {
	check(h->data != 0 && h->read, "lecture d'un fichier ferme ou ouvert en ecriture");
	check(!h->font || h->pos <= size_of(h), "lecture hors d'un fichier de z: : le vrai firmware copierait sans fin");
	if(!size || !n || h->pos >= size_of(h))
		return 0;
	if(h->font) { /* rend des octets, et non des éléments */
		u32 i, bytes = size * n < size_of(h) - h->pos ? size * n : size_of(h) - h->pos;
		for(i = 0; i < bytes; i++)
			((u8*)p)[i] = police_byte(h->font, h->pos++);
		return bytes;
	}
	if(size * n > size_of(h) - h->pos) { /* le firmware compte comme lu un dernier élément incomplet */
		u32 bytes = size_of(h) - h->pos;
		_memcpy(p, h->data + h->pos, bytes);
		h->pos += bytes;
		return n - (size * n - bytes) / size;
	}
	_memcpy(p, h->data + h->pos, size * n);
	h->pos += size * n;
	return n;
}
static u32 fw_write(const void* p, u32 size, u32 n, struct handle* h) {
	check(h->data != 0 && h->write, "ecriture dans un fichier ferme ou en lecture");
	if(!h->write)
		return 0;
	if(h->append)
		h->pos = size_of(h);
	if(h->pos + size * n > CARD_SIZE)
		return 0;
	_memcpy((u8*)h->data + h->pos, p, size * n);
	h->pos += size * n;
	if(h->pos > h->size)
		h->size = h->pos;
	h->changed = true;
	return n;
}
#ifdef REAL_TIME /* la copie faite par le firmware compte aussi : sans elle, une lecture ne prendrait presque aucun temps */
static u32 timed_read(void* p, u32 size, u32 n, struct handle* h) {
	sc(9013, 1, 0, 0);
	n = fw_read(p, size, n, h);
	sc(9013, 0, 0, 0);
	return n;
}
#define fw_read timed_read
#endif
static void* locked_open(const char* path, const char* mode) {
	void* h;
	card_take();
	h = fw_open(path, mode);
	card_give();
	return h;
}
static int locked_close(struct handle* h) {
	int result;
	card_take();
	result = fw_close(h);
	card_give();
	return result;
}
static u32 locked_read(void* p, u32 size, u32 n, struct handle* h) {
	card_take();
	n = fw_read(p, size, n, h);
	card_give();
	return n;
}
static u32 locked_write(const void* p, u32 size, u32 n, struct handle* h) {
	card_take();
	n = fw_write(p, size, n, h);
	card_give();
	return n;
}
static int fw_seek(struct handle* h, int offset, int from) {
	check(h->data != 0, "fseek() dans un fichier ferme");
	if(from != FSYS_SEEK_SET && from != FSYS_SEEK_CUR && from != FSYS_SEEK_END)
		return -1;
	h->pos = offset + (from == FSYS_SEEK_SET ? 0 : from == FSYS_SEEK_CUR ? h->pos : size_of(h));
	if(h->font && from == FSYS_SEEK_END) /* dans z:, rien n'arrête un déplacement compté depuis la fin */
		return h->pos;
	if(h->pos > size_of(h)) /* au-delà de la fin ou avant le début : le firmware s'arrête à la fin */
		h->pos = size_of(h);
	return h->pos; /* la nouvelle position, et non 0 */
}
static int fw_tell(struct handle* h) { return h->pos; }
/* Le firmware n'y reconnaît pas les fichiers de z:, dont la structure est plus petite : il lit, et écrit même, dans le bloc suivant */
static void not_hidden(struct handle* h) {
	check(!h->font, "fsys_feof(), fsys_ferror() ou fsys_clearerr() sur un fichier de z:");
}
static int fw_eof(struct handle* h) {
	not_hidden(h);
	return h->pos >= size_of(h);
}
static int fw_error(struct handle* h) {
	not_hidden(h);
	return 0;
}
static int fw_remove(const char* path) {
	int n = find_new(path);
	if(n >= 0)
		new_file[n].name[0] = 0;
	return n >= 0 || find(path) ? 0 : -1;
}
/* Refuse un nom déjà pris, comme le firmware */
static int fw_rename(const char* from, const char* to) {
	int n = find_new(from);
	if(n < 0 || find_new(to) >= 0 || find(to))
		return -1;
	set_name(n, to);
	return 0;
}
/* Dossiers créés par l'application */
#define FOLDERS 8
static char folder[FOLDERS][64];
static int find_folder(const char* name) {
	int i;
	for(i = 0; i < FOLDERS; i++)
		if(folder[i][0] && same_name(folder[i], name))
			return i;
	return -1;
}
static int fw_mkdir(const char* path) {
	const char* name = after_last(path, '\\');
	int i, k;
	if(!*name || find_folder(name) >= 0 || find(path) || find_new(path) >= 0)
		return -1;
	for(i = 0; i < FOLDERS && folder[i][0]; i++) {
	}
	check(i < FOLDERS, "trop de dossiers crees");
	for(k = 0; k < 63 && (folder[i][k] = name[k]); k++) {
	}
	return 0;
}
/* Recherche d'un nom, de * ou de *.ext : les fichiers du dossier de l'application, ceux qu'elle a créés, puis ses dossiers. Rien dans
 * un dossier qui n'existe pas. Le texte cherché peut disparaître entre deux appels. */
#define SEARCHES 4
static struct {
	bool open, all;
	char name[64]; /* nom, ou ce qui suit le point avec all */
	int kind;
} search[SEARCHES];
static int fw_find_next(fsys_file_info_t* info) {
	u32 i, k, count, s = info->handle >> 16;
	for(count = 0; files[count].name; count++) {
	}
	for(k = info->handle & 0xFFFF; k < count + NEW_FILES + FOLDERS; k++) {
		bool in = k >= count + NEW_FILES;
		const char* name = k < count ? files[k].name : in ? folder[k - count - NEW_FILES] : new_file[k - count].name;
		info->handle++;
		if(!name[0] || (search[s].kind >= 0 && in != (search[s].kind == FSYS_FIND_DIRECTORY)))
			continue;
		if(search[s].name[0] && !same_name(search[s].all ? after_last(name, '.') : name, search[s].name))
			continue;
		for(i = 0; (info->name[i] = name[i]); i++) {
		}
		info->size = in ? 0 : k < count ? files[k].end - files[k].start : new_file[k - count].size;
		info->attributes = in ? FSYS_ATTR_DIR : FSYS_ATTR_FILE;
		return 0;
	}
	return -1;
}
static int fw_find_first(const char* path, int kind, fsys_file_info_t* info) {
	const char *name = after_last(path, '\\'), *star = after_last(name, '*');
	char parent[64];
	u32 i, s;
	/* Le dossier où l'on cherche : le lecteur, celui de l'application, ou l'un de ceux qu'elle a créés, qui sont vides */
	for(i = 0; i < 63 && path + i < name - 1; i++)
		parent[i] = path[i];
	parent[i] = 0;
	if(i > 2 && !same_name(after_last(parent, '\\'), "GAME"))
		return -1;
	for(s = 0; s < SEARCHES && search[s].open; s++) {
	}
	check(s < SEARCHES, "trop de recherches ouvertes");
	search[s].all = star != name;
	search[s].kind = kind;
	if(search[s].all)
		name = *star ? star + 1 : "";
	for(i = 0; i < 63 && (search[s].name[i] = name[i]); i++) {
	}
	info->handle = s << 16;
	if(fw_find_next(info) != 0)
		return -1;
	search[s].open = true;
	return 0;
}
static int fw_find_close(fsys_file_info_t* info) {
	u32 s = info->handle >> 16;
	check(s < SEARCHES && search[s].open, "fsys_findclose() sans recherche ouverte");
	search[s % SEARCHES].open = false;
	return 0;
}

/* ---- Fichiers rangés dans l'application (doc/CCDL_APP_Format.txt, partie 1.3.4) ---- */
static u32 word(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static void* fw_dl(void) { return (void*)app; }
static struct handle* fw_res_open(const u8* dl, const char* folder, const char* name, int language) {
	const u8* entry = app + 0x80;
	const u8* block;
	u32 i, k;
	(void)language;
	check(dl == app && !folder, "dl_res_open() : application ou dossier inconnu");
	if(word(entry) != 0x54505245) /* ERPT */
		return 0;
	block = app + word(entry + 8);
	for(i = 0; i < word(block); i++) {
		const u8* e = block + 4 + 508 * i;
		for(k = 0; name[k] && name[k] == (char)e[k]; k++) {
		}
		if(name[k] == e[k]) {
			struct handle* h = new_handle();
			if(h) {
				h->data = block + word(e + 504);
				h->size = word(e + 500);
				h->number = -1;
				h->read = true;
				h->write = false;
				files_read++;
			}
			return h;
		}
	}
	return 0;
}
static u32 fw_res_size(struct handle* h) { return h->size; }
static int fw_res_close(struct handle* h) {
	h->data = 0;
	return 0;
}
static u32 fw_res_data(struct handle* h, u8* p, u32 size, u32 n) {
	u32 i;
	check(h->data != 0 && size * n == h->size, "dl_res_get_data() : fichier ferme ou taille fausse");
	for(i = 0; i < size * n; i++)
		p[i] = h->data[i] ^ 0x40;
	return n;
}

/* ---- Divers ---- */
static char* fw_ansi(const u16* s) {
	static char text[256];
	int i;
	for(i = 0; i < 255 && s[i]; i++)
		text[i] = s[i];
	text[i] = 0;
	return text;
}
/* __to_unicode_le() : le firmware n'a de place que pour ses propres tâches. Dans une autre, il ne convertit que deux
 * caractères. */
static u16* fw_unicode(const char* s) {
	static u16 text[256];
	int i, most = current == PLAYER ? 255 : 2;
	for(i = 0; i < most && s[i]; i++)
		text[i] = s[i];
	text[i] = 0;
	return text;
}
static int fw_removeW(const u16* path) { return fw_remove(fw_ansi(path)); }
static int fw_nothing(void) { return 0; }
static void fw_write_back(void) { sc(9005, 0, 0, 0); }
/* __icache_invalidate_all() : libère les 512 lignes du cache d'instructions */
static void fw_icache_all(void) {
	u32 a;
	for(a = 0x80000000; a < 0x80004000; a += 32)
		asm volatile(".set push\n.set mips32\ncache 0x08, 0(%0)\n.set pop" : : "r"(a));
}
static void fw_abort(void) { finish("abort()"); }

#if defined TIMES || defined REAL_TIME
static void* timed_malloc(u32 n) {
	void* p;
	sc(9013, 1, 0, 0);
	p = fw_malloc(n);
	sc(9013, 0, 0, 0);
	return p;
}
static void timed_free(void* p) {
	sc(9013, 1, 0, 0);
	fw_free(p);
	sc(9013, 0, 0, 0);
}
static void* timed_realloc(void* p, u32 n) {
	sc(9013, 1, 0, 0);
	p = fw_realloc(p, n);
	sc(9013, 0, 0, 0);
	return p;
}
#define fw_malloc  timed_malloc
#define fw_free    timed_free
#define fw_realloc timed_realloc
#endif

static const struct {
	const char* name;
	void* function;
} firmware[] = {{"malloc", fw_malloc}, {"free", fw_free}, {"realloc", fw_realloc}, {"memcpy", _memcpy}, {"memset", _memset},
    {"_lcd_get_frame", fw_lcd_get}, {"lcd_get_frame", fw_lcd_get}, {"_lcd_set_frame", fw_lcd_set},
    {"lcd_set_frame", fw_lcd_set}, {"ap_lcd_set_frame", fw_lcd_set}, {"lcd_get_cframe", fw_lcd_get_cframe},
    {"isTVON", fw_nothing}, {"lcd_flip", fw_nothing}, {"_kbd_get_status", fw_keys}, {"_sys_judge_event", fw_judge},
    {"sys_judge_event", fw_judge}, {"OSTimeGet", fw_time_get}, {"OSTimeDly", fw_time_dly}, {"GetTickCount", fw_tick_count},
    {"delay_ms", fw_delay_ms}, {"mdelay", fw_delay_ms}, {"udelay", fw_delay_us}, {"OSTaskCreate", fw_task_create},
    {"OSTaskDel", fw_task_del}, {"OSCPUSaveSR", fw_save_sr}, {"OSCPURestoreSR", fw_restore_sr},
    {"OSSemCreate", fw_sem_create}, {"OSSemDel", fw_sem_del}, {"OSSemPend", fw_sem_pend},
    {"OSSemPost", fw_sem_post}, {"waveout_open", fw_wave_open}, {"waveout_close", fw_wave_close},
    {"waveout_write", fw_wave_write}, {"waveout_can_write", fw_wave_can_write}, {"waveout_set_volume", fw_nothing},
    {"waveout_close_at_once", fw_wave_close_now}, {"pcm_can_write", fw_wave_can_write},
    {"fsys_fopen", locked_open}, {"fsys_fclose", locked_close}, {"fsys_fread", locked_read}, {"fsys_fwrite", locked_write},
    {"fsys_fseek", fw_seek}, {"fsys_ftell", fw_tell}, {"fsys_feof", fw_eof}, {"fsys_ferror", fw_error},
    {"fsys_clearerr", fw_error}, {"fsys_flush_cache", fw_flush}, {"fsys_remove", fw_remove},
    {"fsys_removeW", fw_removeW}, {"fsys_rename", fw_rename}, {"fsys_mkdir", fw_mkdir},
    {"fsys_findfirst", fw_find_first}, {"fsys_findnext", fw_find_next}, {"fsys_findclose", fw_find_close},
    {"get_dl_handle", fw_dl}, {"dl_res_open", fw_res_open}, {"dl_res_get_size", fw_res_size},
    {"dl_res_get_data", fw_res_data}, {"dl_res_close", fw_res_close}, {"__to_locale_ansi", fw_ansi},
    {"__to_unicode_le", fw_unicode}, {"__dcache_writeback_all", fw_write_back}, {"__icache_invalidate_all", fw_icache_all},
    {"detect_clock", fw_nothing}, {"abort", fw_abort}, {0, 0}};

/* ---- Lancement ---- */
static const u32* const head = (const u32*)app;
static u32 unknown[256][4]; /* à la place des fonctions que ce fichier ne connaît pas : garde leur nom */
void unknown_call(const char* name) {
	out(2, "  fonction du firmware inconnue : ");
	out(2, name);
	out(2, "\n");
	finish("fonction inconnue");
}
static u32 jump(const void* target) { return 0x08000000 | ((u32)target >> 2 & 0x3FFFFFF); }
static const char* import_name(const u32* table, u32 i) { return (const char*)(table + 4 + 4 * table[0]) + table[4 + 4 * i]; }
static void link_import(const u32* table, u32 i) {
	const char* name = import_name(table, i);
	u32 *place = (u32*)table[4 + 4 * i + 3], k;
	if(place[0] != jump(place) || place[1])
		finish("la table des fonctions du firmware n'est pas a sa place");
	for(k = 0; firmware[k].name && !same(firmware[k].name, name); k++) {
	}
	if(firmware[k].name) {
		place[0] = jump(firmware[k].function);
		return;
	}
	unknown[i][0] = 0x3C040000 | (u32)name >> 16;    /* lui $4 */
	unknown[i][1] = jump(unknown_call);
	unknown[i][2] = 0x34840000 | ((u32)name & 0xFFFF); /* ori $4 */
	place[0] = jump(unknown[i]);
}
static void* exported(const char* name) {
	const u32* table = (const u32*)(app + head[0x48 / 4]);
	u32 i;
	for(i = 0; i < table[0]; i++)
		if(same(import_name(table, i), name))
			return (void*)table[4 + 4 * i + 3];
	return 0;
}
static void say(const char* text, u32 v) {
	out(2, text);
	outu(2, v, 0);
}
/* L'erreur d'une application : voir erreur.h. Le chien de garde mène à restarted(), sans rien garder des registres. */
extern void stopped(void), restarted(void);
u32 restart_stack[1024];
asm(".text\n.set noreorder\n.globl stopped\nstopped:\n li $2, 9016\n syscall\n"
    ".globl restarted\nrestarted:\n la $29, restart_stack + 4080\n jal restart\n nop\n.set reorder\n");
void restart(void) {
	REG_WDT_TCER = 0;
	finish("la console redemarre");
}
static void show_end_of_error(void) {
	int wanted = find_new("muet_attendu.txt"), file = find_new("crash.txt");
	show_error(shown, wanted < 0 ? "" : (const char*)CARD + wanted * CARD_SIZE, wanted < 0 ? 0 : new_file[wanted].size,
	           file < 0 ? 0 : (const char*)CARD + file * CARD_SIZE, file < 0 ? 0 : new_file[file].size);
}
static void show_summary(void) {
	say("  ", images);
	out(2, " images ");
	outx(2, images_sum);
	if(sound_bytes) {
		say(", son : ", sound_bytes);
		out(2, " octets ");
		outx(2, sound_sum);
	}
	say(", ", files_read);
	say(" fichiers lus, ", created);
	say(" taches\n  memoire : ", head[0x7C / 4]);
	say(" octets de code et de variables, ", peak);
	say(" reserves au plus, ", in_use);
	say(" a la fin en ", blocks);
	out(2, " blocs\n");
}
static void finish(const char* why) {
	static u8 rgb[320 * 240 * 3];
	u32 i;
	if(errors)
		show_end_of_error();
	else
		show_summary();
	out(2, "  ");
	out(2, why ? why : problem ? problem : "fin normale");
	out(2, "\n");
#ifdef TIMES
	out(2, "  temps :");
	for(i = 0; i < images && i < SHOWN_TIMES; i++)
		say(" ", when[i]);
	say(" fin ", sc(9012, 0, 0, 0));
	out(2, "\n");
#endif
#ifdef REAL_TIME
	for(i = 0; i < NEW_FILES; i++)
		if(new_file[i].name[0])
			sc(4004, 2, (long)(CARD + i * CARD_SIZE), new_file[i].size);
#endif
	for(i = 0; i < 320 * 240; i++) {
		rgb[3 * i] = (shown[i] >> 11) * 255 / 31;
		rgb[3 * i + 1] = (shown[i] >> 5 & 63) * 255 / 63;
		rgb[3 * i + 2] = (shown[i] & 31) * 255 / 31;
	}
	out(1, "P6 320 240 255\n");
	sc(4004, 1, (long)rgb, sizeof rgb);
#ifdef KEEP_FILES
	for(i = 0; i < NEW_FILES; i++)
		if(new_file[i].name[0]) {
			out(1, "FICHIER ");
			out(1, new_file[i].name);
			out(1, " ");
			outu(1, new_file[i].size, 0);
			out(1, "\n");
			sc(4004, 1, (long)(CARD + i * CARD_SIZE), new_file[i].size);
		}
#endif
	sc(4001, problem || (why && !errors && find_new("muet_redemarre.txt") < 0), 0, 0); /* l'application a pu prévoir ce redémarrage */
}
int main(void) {
	const u32* imports = (const u32*)(app + head[0x28 / 4]);
	u8* base = (u8*)head[0x78 / 4];
	u32 size = head[0x6C / 4], total = head[0x7C / 4], i;
	void* load = (void*)head[0x74 / 4];
	void* run = exported("AppMain");
	void* extension = exported("getext");
	/* pile de la tâche principale : 64 Ko, au-dessus des tables du système, figurées ici par 1 Ko à ne pas toucher */
	u32 *const top = (u32*)STACK_TOP, *const stack = top - (1024 + 65536) / 4;
	extern u8 _end[]; /* de ce programme, avec l'application et ses fichiers */
	bool viewer = exported("GetFileType") != 0;
	static char path[64] = "A:\\GAME\\", text[4] = "???";
	static u32 dummy;
	bool table;

	for(i = 0; i < 256; i++)
		stack[i] = FILL * 0x01010101u;
	check((u32)_end <= ((u32)CARD & 0x1FFFFFFF), "trop de fichiers pour la memoire du simulateur");
	check((u32)base >= (u32)top && (u32)base + total <= (u32)SCREEN, "l'application depasse la place entre la pile et le tas");
	fill(top, SCREEN, FILL * 0x01010101u);
	fill(SCREEN, HEAP, 0);
	fill(HEAP, HEAP + HEAP_SIZE, FILL * 0x01010101u);
	fill((void*)TELEVISION, (void*)(TELEVISION + 0x60000), 0);
	low_begin(stopped);
	sc(9017, (long)restarted, 0, 0);
	table = (u32*)(base + total) <= TABLE; /* sinon, l'application l'a remplacée en se chargeant */
	for(i = 0; table && i < 8; i++)
		TABLE[i] = 0x80123450 + 4 * i;
	idle_begin();
	_memcpy(base, app + head[0x68 / 4], size);
	for(i = 0; i < imports[0]; i++)
		link_import(imports, i);
	sc(9002, 0, 0, 0); /* comme dl_load() : le nouveau code quitte le cache de données, et les deux caches sont vidés */
	task[PLAYER].sp = &dummy;
	counters();
	REG_CPM_CPCCR = 0x40222220; /* mêmes réglages que dans t_hw.c : 336 MHz, et 112 MHz pour la mémoire et les bus */
	REG_CPM_CPPCR = 0x1B000520;
	REG_CPM_LPCDR = 19;
	REG_CPM_MSCCDR = 13;
	if(find("touches.txt"))
		read_keys((const char*)find("touches.txt")->start);

	check((void*)load == exported("dl_main"), "dl_main n'est pas le point d'entree");
	check(on_stack(extension, (u32)text, top) == 1 && !text[0] && !on_stack(extension, 0, top), "getext()");
	if(on_stack(load, 0, top) != 0) /* le firmware ignore ce résultat ; le SDK d'origine ne renvoie rien d'autre que 0 */
		finish("dl_main() a refuse le lancement");
	for(i = size; i < total - 15; i++) /* la taille indiquée par elf2app peut dépasser de 15 octets */
		check(!base[i], "variables non mises a zero");
	for(i = 0; i < 64; i++)
		check(base[total + i] == FILL, "ecriture apres les variables");
	if(in_use) {
		say("  reserve au lancement : ", in_use);
		out(2, " octets\n");
	}
	/* une application .sim reçoit le chemin du fichier choisi par le joueur, une .app reçoit le sien */
	for(i = 0; (path[8 + i] = (viewer ? files[0].name : "ESSAI.APP")[i]); i++) {
	}
	check(on_stack(run, 0, top) == 0, "AppMain(NULL)");
	check(on_stack(run, (u32)fw_unicode(path), top) == 1, "AppMain()");
	for(i = 0; i < 256; i++)
		check(stack[i] == FILL * 0x01010101u, "pile de 64 Ko depassee");
	for(i = 0; i < TASKS; i++)
		check(i == PLAYER || !task[i].sp, "une tache tourne encore");
	check(!sound_open, "la sortie audio est restee ouverte");
	for(i = 0; i < 16; i++)
		check(!handle[i].data, "un fichier est reste ouvert");
	check(!search[0].open && !search[1].open && !search[2].open && !search[3].open, "une recherche de fichiers est restee ouverte");
	for(i = 0; i < SEMS; i++)
		check(!sems[i].used, "un semaphore n'est pas supprime");
	{
		int (*unload)(void*, int) = load;
		unload(0, 1);
	}
	check(!blocks, "memoire non liberee");
	for(i = 0; table && i < 8; i++)
		check(TABLE[i] == 0x80123450 + 4 * i, "adresses du firmware en 0x80E80000 perdues");
	idle_end();
	check(!low_problem(), low_problem());
	finish(0);
	return 0;
}
