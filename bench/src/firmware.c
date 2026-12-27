/* Mini-firmware : lance une vraie application (.app ou .sim) dans le simulateur, comme la console, et résume ce qu'elle a fait.
 * - Il la charge à son adresse, branche les fonctions du firmware qu'elle demande, puis appelle dl_main() et AppMain().
 * - Il fait tourner ses tâches comme µC/OS-II : la plus prioritaire de celles qui n'attendent rien garde le processeur.
 * - Il joue toujours la même partie : les mêmes touches aux mêmes moments. Un fichier touches.txt peut en donner une autre.
 * L'horloge avance avec les appels au firmware, pas avec le temps de calcul : ce que fait l'application ne dépend donc pas de
 * la vitesse du SDK. L'application et les fichiers de son dossier sont inclus dans le programme (voir le Makefile).
 * Sortie 1 : dernière image affichée, au format PPM. Sortie 2 : résumé. */
#include "bench.h"
#include <dingoo/audio.h>
#include <dingoo/fsys.h>
#include <dingoo/jz4740.h>
#include <dingoo/keyboard.h>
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
#define HEAP      ((u8*)0x81000000)
#define HEAP_SIZE (28u << 20)
#define USED      0x600DB10Cu
#define FREED     0xF4EEB10Cu
static u32 heap_end, in_use, peak, blocks;
static void fill_heap(void) { /* au départ, pour que malloc() ne coûte rien de plus dans les mesures */
	u32 *p = (u32*)HEAP, *end = (u32*)(HEAP + HEAP_SIZE);
	for(; p < end; p += 8)
		p[0] = p[1] = p[2] = p[3] = p[4] = p[5] = p[6] = p[7] = FILL * 0x01010101u;
}
static void* fw_malloc(u32 n) {
	u32* head = (u32*)(HEAP + heap_end);
	u32 size = (n + 32 + SHIFT + 8 + 31) & ~31u;
	if(n > HEAP_SIZE) /* plus que la mémoire de la console : c'est à l'application de le voir */
		return 0;
	if(heap_end + size > HEAP_SIZE) {
		check(false, "memoire pleine");
		return 0;
	}
	heap_end += size;
	head[0] = n;
	head[1] = USED;
	head[2] = head[3] = head[4] = head[5] = head[6] = head[7] = 0;
	blocks++;
	in_use += n;
	if(in_use > peak)
		peak = in_use;
	return (u8*)(head + 8) + SHIFT;
}
static void fw_free(void* p) {
	u32 *head = (u32*)((u8*)p - SHIFT) - 8, i;
	if(!p)
		return;
	if((u8*)p < HEAP || (u8*)p >= HEAP + heap_end || ((u32)head & 31) || head[1] != USED) {
		check(false, "free() d'un bloc inconnu");
		return;
	}
	for(i = 0; i < 8; i++)
		check(((u8*)p)[head[0] + i] == FILL, "ecriture apres la fin d'un bloc");
	head[1] = FREED;
	blocks--;
	in_use -= head[0];
}
static void* fw_realloc(void* p, u32 n) {
	u8* q = fw_malloc(n);
	if(p && q) {
		u32 old = ((u32*)((u8*)p - SHIFT))[-8];
		_memcpy(q, p, old < n ? old : n);
		fw_free(p);
	}
	return q;
}

/* ---- Tâches ---- */
#define TICK    10000u /* µs */
#define NEVER   0xFFFFFFFFu
#define PLAYER  60 /* priorité de l'application elle-même */
#define TASKS   64
typedef struct {
	u32 count;
	bool used;
} sem_t;
static sem_t sems[16];
static u32 now; /* µs */
static struct {
	u32* sp; /* sa pile, 0 si la tâche n'existe pas */
	void (*run)(void*);
	void* data;
	u32 wake; /* moment où elle repart */
	sem_t* waits;
} task[TASKS]; /* une seule tâche par priorité */
static u32 current = PLAYER, created, alone, *deleted;
extern void switch_to(u32** save, u32* sp);
extern void interrupt(void);
/* interrupt() est appelée par le simulateur quand l'application calcule depuis longtemps sans rien demander au firmware.
 * $27 contient l'adresse où elle en était. */
asm(".text\n.set noreorder\n.set noat\n"
    ".globl switch_to\nswitch_to:\n"
    "addiu $29,$29,-40\n sw $16,0($29)\n sw $17,4($29)\n sw $18,8($29)\n sw $19,12($29)\n sw $20,16($29)\n"
    "sw $21,20($29)\n sw $22,24($29)\n sw $23,28($29)\n sw $30,32($29)\n sw $31,36($29)\n sw $29,0($4)\n"
    "move $29,$5\n lw $16,0($29)\n lw $17,4($29)\n lw $18,8($29)\n lw $19,12($29)\n lw $20,16($29)\n"
    "lw $21,20($29)\n lw $22,24($29)\n lw $23,28($29)\n lw $30,32($29)\n lw $31,36($29)\n"
    "jr $31\n addiu $29,$29,40\n"
    ".globl interrupt\ninterrupt:\n"
    "addiu $29,$29,-104\n sw $1,16($29)\n sw $2,20($29)\n sw $3,24($29)\n sw $4,28($29)\n sw $5,32($29)\n sw $6,36($29)\n"
    "sw $7,40($29)\n sw $8,44($29)\n sw $9,48($29)\n sw $10,52($29)\n sw $11,56($29)\n sw $12,60($29)\n sw $13,64($29)\n"
    "sw $14,68($29)\n sw $15,72($29)\n sw $24,76($29)\n sw $25,80($29)\n sw $31,84($29)\n sw $27,88($29)\n mfhi $8\n"
    "mflo $9\n sw $8,92($29)\n jal interrupted\n sw $9,96($29)\n lw $8,92($29)\n lw $9,96($29)\n mthi $8\n mtlo $9\n"
    "lw $1,16($29)\n lw $2,20($29)\n lw $3,24($29)\n lw $4,28($29)\n lw $5,32($29)\n lw $6,36($29)\n lw $7,40($29)\n"
    "lw $8,44($29)\n lw $9,48($29)\n lw $10,52($29)\n lw $11,56($29)\n lw $12,60($29)\n lw $13,64($29)\n lw $14,68($29)\n"
    "lw $15,72($29)\n lw $24,76($29)\n lw $25,80($29)\n lw $31,84($29)\n lw $27,88($29)\n jr $27\n addiu $29,$29,104\n"
    ".set at\n.set reorder\n");
static void finish(const char* why);
static bool masked; /* interruptions coupées par OSCPUSaveSR() : aucune autre tâche ne peut passer */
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
			if(first == NEVER)
				finish("toutes les taches attendent");
			now = first;
		}
	} while(next == TASKS);
	current = next;
	if(next != old)
		switch_to(task[old].sp ? &task[old].sp : &deleted, task[next].sp);
}
/* Le temps passe. Les tâches plus prioritaires se réveillent pendant ce temps : chacune prend le processeur au bon moment. */
static void spend(u32 us) {
	alone = 0;
	sc(9010, (long)interrupt, 100000000, 0);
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
/* L'application attend sans doute un résultat d'une autre tâche : le temps passe jusqu'au prochain réveil de l'une d'elles. */
void interrupted(void) {
	u32 i, first = NEVER;
	for(i = 0; i < TASKS; i++)
		if(i != current && task[i].sp && task[i].wake > now && task[i].wake < first)
			first = task[i].wake;
	if(first == NEVER && ++alone > 20)
		finish("l'application attend sans fin");
	sc(9010, (long)interrupt, 1000000, 0);
	if(first != NEVER)
		now = first;
	schedule();
}
static void start_task(void) {
	task[current].run(task[current].data);
	finish("une tache s'est terminee sans OSTaskDel()");
}
static int fw_task_create(void (*run)(void*), void* data, u32* stack, u8 prio) {
	if(prio >= TASKS)
		return 42; /* OS_PRIO_INVALID */
	if(task[prio].sp)
		return 40; /* OS_PRIO_EXIST */
	task[prio].sp = (u32*)((u32)(stack - 32) & ~7u);
	task[prio].sp[9] = (u32)start_task;
	task[prio].run = run;
	task[prio].data = data;
	task[prio].wake = now;
	task[prio].waits = 0;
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
/* Compteur du TCU qui fait les ticks. L'horloge de 32 768 Hz donne 328 pas par tick, donc un tick de 10,01 ms : la durée mesurée
 * sur la console par les auteurs du portage de SDL. Le compteur ne reste jamais sur sa dernière valeur : ici, le temps n'avance
 * pas pendant qu'une application attend la suivante (voir t_clock.c). Avec NO_TIMER, il n'y a pas de compteur. */
#define STEPS 328
static void start_timer(void) {
	REG_TCU_TDFR(0) = STEPS - 1;
	REG_TCU_TCSR(0) = TCU_TCSR_RTC_EN;
	REG_TCU_TER = 1;
}
static u32 late; /* temps à compter quand les interruptions seront remises en marche */
static u32 fw_save_sr(void) {
	u32 old = masked, count = now % TICK * STEPS / TICK;
	REG_TCU_TCNT(0) = count < STEPS - 1 ? count : STEPS - 2;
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
static void fw_time_dly(u16 ticks) { wait(ticks * TICK); }
static u32 fw_time_get(void) {
	if(masked)
		late += TICK / 20;
	else
		spend(TICK / 20);
	return now / TICK;
}
static u32 fw_tick_count(void) {
	spend(TICK / 20);
	return now;
}
static void fw_delay_ms(u32 ms) { spend(ms * 1000); }
static void fw_delay_us(u32 us) { spend(us); }
static sem_t* fw_sem_create(u16 count) {
	u32 i;
	for(i = 0; i < 16; i++)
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
	wait(timeout ? timeout * TICK : NEVER);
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
static u16 lcd[320 * 240] __attribute__((aligned(32))), shown[320 * 240] __attribute__((aligned(32)));
static u32 images, images_sum;
static void* fw_lcd_get(void) { return lcd; }
static void fw_lcd_set(void) {
	u32 i;
	for(i = 0; i < sizeof shown; i += 32)
		asm volatile(".set push\n.set mips32\ncache 0x11, 0(%0)\n.set pop" : : "r"((u8*)shown + i));
	sc(9007, (long)shown, (long)lcd, sizeof lcd);
	images++;
	images_sum = (images_sum ^ crc(shown, sizeof shown)) * 16777619u;
	spend(2 * TICK);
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
static u32 keys(void) {
	u32 t = now / TICK, i, status = 0;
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
static void check_end(void) {
	if(now > (last_tick + 400) * TICK)
		finish("l'application ne se termine pas");
}
static void fw_keys(KEY_STATUS* k) {
	static u32 last;
	u32 status = keys();
	k->pressed = status & ~last;
	k->released = last & ~status;
	k->status = last = status;
	spend(TICK / 20);
	check_end();
}
static int fw_judge(void* event) {
	(void)event;
	spend(TICK / 20);
	check_end();
	return now > last_tick * TICK ? -1 : 0;
}

/* ---- Son : le temps de le jouer passe, avec 60 ms d'avance au plus ---- */
#define AHEAD 60000u
static waveout_args sound;
static u32 sound_bytes, sound_sum = 2166136261u, sound_end;
static bool sound_open;
static void* fw_wave_open(waveout_args* args) {
	check(!sound_open, "sortie audio deja ouverte");
	check(args->sample_rate >= 8000 && args->sample_rate <= 48000 && args->channel - 1u < 2 && args->volume <= 30 &&
	      (args->format == 8 || args->format == 16), "format audio inconnu");
	sound = *args;
	sound_open = true;
	return &sound;
}
static int fw_wave_close(void* inst) {
	check(inst == &sound && sound_open, "fermeture d'une sortie audio qui n'est pas ouverte");
	sound_open = false;
	return 0;
}
static int fw_wave_can_write(void) { return sound_end < now + AHEAD; }
static int fw_wave_write(void* inst, const u8* data, int bytes) {
	int i;
	check(inst == &sound && sound_open, "son joue sans sortie audio");
	for(i = 0; i < bytes; i++)
		sound_sum = (sound_sum ^ data[i]) * 16777619u;
	sound_bytes += bytes;
	if(sound_end < now)
		sound_end = now;
	sound_end += bytes / (sound.channel * sound.format / 8) * 1000u / (sound.sample_rate / 50) * 20;
	wait(sound_end > now + AHEAD ? sound_end - now - AHEAD : 0);
	return bytes;
}

/* ---- Fichiers : ceux du dossier de l'application, et ceux qu'elle crée. Tous les dossiers se confondent. ---- */
#define CARD      ((u8*)0x82C00000)
#define CARD_SIZE (1u << 20) /* place pour chaque fichier créé : au-delà, la carte est pleine */
#define NEW_FILES 16
static struct {
	char name[64]; /* vide si la place est libre */
	u32 size;
	bool shown;            /* un message l'a annoncé, avec cette taille et cette somme */
	u32 shown_size, shown_crc;
} new_file[NEW_FILES];
static struct handle {
	const u8* data; /* 0 si le fichier est fermé */
	u32 size, pos;
	int number; /* dans new_file, ou -1 */
	bool read, write, append;
} handle[16];
static u32 files_read;
static struct handle* new_handle(void) {
	u32 i;
	for(i = 0; i < 16; i++)
		if(!handle[i].data)
			return &handle[i];
	check(false, "trop de fichiers ouverts");
	return 0;
}
static const file_t* find(const char* path) {
	const file_t* f;
	const char* name = after_last(path, '\\');
	for(f = files; f->name && !same(f->name, name); f++) {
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
		if(new_file[i].name[0] && same(new_file[i].name, after_last(path, '\\')))
			return i;
	return -1;
}
/* Modes de fopen(). Un fichier du dossier de l'application n'est jamais modifié : l'écriture se fait dans une copie. */
static void* fw_open(const char* path, const char* mode) {
	const file_t* f = find(path);
	struct handle* h = new_handle();
	bool both = false;
	int i, n = find_new(path);
	for(i = 0; mode[i]; i++)
		both |= mode[i] == '+';
	if(!h || (mode[0] == 'r' && !f && n < 0))
		return 0;
	h->read = mode[0] == 'r' || both;
	h->write = mode[0] != 'r' || both;
	h->append = mode[0] == 'a';
	if(h->write && n < 0) {
		for(n = 0; n < NEW_FILES - 1 && new_file[n].name[0]; n++) {
		}
		check(!new_file[n].name[0], "trop de fichiers crees");
		set_name(n, path);
		new_file[n].size = f && mode[0] != 'w' ? f->end - f->start : 0;
		_memcpy(CARD + n * CARD_SIZE, f ? f->start : 0, new_file[n].size);
	}
	if(mode[0] == 'w')
		new_file[n].size = 0;
	files_read += mode[0] == 'r';
	h->number = n;
	h->pos = 0;
	h->data = n < 0 ? f->start : CARD + n * CARD_SIZE;
	h->size = n < 0 ? f->end - f->start : 0;
	return h;
}
static u32 size_of(struct handle* h) { return h->number < 0 ? h->size : new_file[h->number].size; }
/* Annonce le fichier qui vient d'être écrit, sauf s'il est resté le même depuis la dernière fois */
static void show(int n) {
	u32 size = new_file[n].size, sum = crc(CARD + n * CARD_SIZE, size);
	if(new_file[n].shown && new_file[n].shown_size == size && new_file[n].shown_crc == sum)
		return;
	new_file[n].shown = true;
	new_file[n].shown_size = size;
	new_file[n].shown_crc = sum;
	out(2, "  fichier cree : ");
	out(2, new_file[n].name);
	out(2, " ");
	outu(2, size, 0);
	out(2, " octets ");
	outx(2, sum);
	out(2, "\n");
}
static int fw_close(struct handle* h) {
	check(h->data != 0, "fclose() d'un fichier deja ferme");
	if(h->write)
		show(h->number);
	h->data = 0;
	return 0;
}
static u32 fw_read(void* p, u32 size, u32 n, struct handle* h) {
	check(h->data != 0 && h->read, "lecture d'un fichier ferme ou ouvert en ecriture");
	if(!size || h->pos >= size_of(h))
		return 0;
	if(n > (size_of(h) - h->pos) / size)
		n = (size_of(h) - h->pos) / size;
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
	if(h->pos > size_of(h))
		new_file[h->number].size = h->pos;
	return n;
}
static int fw_seek(struct handle* h, int offset, int from) {
	check(h->data != 0, "fseek() dans un fichier ferme");
	h->pos = offset + (from == FSYS_SEEK_SET ? 0 : from == FSYS_SEEK_CUR ? h->pos : size_of(h));
	return h->pos;
}
static int fw_tell(struct handle* h) { return h->pos; }
static int fw_eof(struct handle* h) { return h->pos >= size_of(h); }
static int fw_remove(const char* path) {
	int n = find_new(path);
	if(n >= 0)
		new_file[n].name[0] = 0;
	return n >= 0 || find(path) ? 0 : -1;
}
static int fw_rename(const char* from, const char* to) {
	int n = find_new(from);
	if(n < 0)
		return -1;
	set_name(n, to);
	return 0;
}
/* Recherche avec * ou *.ext : les fichiers du dossier, puis les autres. Le texte cherché peut disparaître entre deux appels. */
static char extension[16];
static u32 searches; /* recherches ouvertes */
static int fw_find_next(fsys_file_info_t* info) {
	u32 i, k, count;
	for(count = 0; files[count].name; count++) {
	}
	for(k = info->handle; k < count + NEW_FILES; k++) {
		const char* name = k < count ? files[k].name : new_file[k - count].name;
		info->handle++;
		if(!name[0] || (extension[0] && !same(after_last(name, '.'), extension)))
			continue;
		for(i = 0; (info->name[i] = name[i]); i++) {
		}
		info->size = k < count ? files[k].end - files[k].start : new_file[k - count].size;
		info->attributes = FSYS_ATTR_FILE;
		return 0;
	}
	return -1;
}
static int fw_find_first(const char* path, int kind, fsys_file_info_t* info) {
	const char* end = after_last(path, '*');
	u32 i;
	(void)kind;
	end = end != path && *end ? after_last(end, '.') : "";
	for(i = 0; i < sizeof extension - 1 && (extension[i] = end[i]); i++) {
	}
	extension[i] = 0;
	info->handle = 0;
	if(fw_find_next(info) != 0)
		return -1;
	searches++;
	return 0;
}
static int fw_find_close(fsys_file_info_t* info) {
	(void)info;
	check(searches != 0, "fsys_findclose() sans recherche ouverte");
	searches--;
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
static u16* fw_unicode(const char* s) {
	static u16 text[256];
	int i;
	for(i = 0; i < 255 && s[i]; i++)
		text[i] = s[i];
	text[i] = 0;
	return text;
}
static int fw_removeW(const u16* path) { return fw_remove(fw_ansi(path)); }
static int fw_nothing(void) { return 0; }
static void fw_write_back(void) { sc(9005, 0, 0, 0); }
static void fw_abort(void) { finish("abort()"); }

static const struct {
	const char* name;
	void* function;
} firmware[] = {{"malloc", fw_malloc}, {"free", fw_free}, {"realloc", fw_realloc}, {"memcpy", _memcpy}, {"memset", _memset},
    {"_lcd_get_frame", fw_lcd_get}, {"lcd_get_frame", fw_lcd_get}, {"_lcd_set_frame", fw_lcd_set},
    {"lcd_set_frame", fw_lcd_set}, {"_kbd_get_status", fw_keys}, {"_sys_judge_event", fw_judge},
    {"sys_judge_event", fw_judge}, {"OSTimeGet", fw_time_get}, {"OSTimeDly", fw_time_dly}, {"GetTickCount", fw_tick_count},
    {"delay_ms", fw_delay_ms}, {"mdelay", fw_delay_ms}, {"udelay", fw_delay_us}, {"OSTaskCreate", fw_task_create},
    {"OSTaskDel", fw_task_del}, {"OSCPUSaveSR", fw_save_sr}, {"OSCPURestoreSR", fw_restore_sr},
    {"OSSemCreate", fw_sem_create}, {"OSSemDel", fw_sem_del}, {"OSSemPend", fw_sem_pend},
    {"OSSemPost", fw_sem_post}, {"waveout_open", fw_wave_open}, {"waveout_close", fw_wave_close},
    {"waveout_write", fw_wave_write}, {"waveout_can_write", fw_wave_can_write}, {"waveout_set_volume", fw_nothing},
    {"fsys_fopen", fw_open}, {"fsys_fclose", fw_close}, {"fsys_fread", fw_read}, {"fsys_fwrite", fw_write},
    {"fsys_fseek", fw_seek}, {"fsys_ftell", fw_tell}, {"fsys_feof", fw_eof}, {"fsys_ferror", fw_nothing},
    {"fsys_clearerr", fw_nothing}, {"fsys_flush_cache", fw_nothing}, {"fsys_remove", fw_remove},
    {"fsys_removeW", fw_removeW}, {"fsys_rename", fw_rename}, {"fsys_mkdir", fw_nothing},
    {"fsys_findfirst", fw_find_first}, {"fsys_findnext", fw_find_next}, {"fsys_findclose", fw_find_close},
    {"get_dl_handle", fw_dl}, {"dl_res_open", fw_res_open}, {"dl_res_get_size", fw_res_size},
    {"dl_res_get_data", fw_res_data}, {"dl_res_close", fw_res_close}, {"__to_locale_ansi", fw_ansi},
    {"__to_unicode_le", fw_unicode}, {"__dcache_writeback_all", fw_write_back}, {"__icache_invalidate_all", fw_nothing},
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
static void finish(const char* why) {
	static u8 rgb[320 * 240 * 3];
	u32 i;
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
	out(2, " blocs\n  ");
	out(2, why ? why : problem ? problem : "fin normale");
	out(2, "\n");
	for(i = 0; i < 320 * 240; i++) {
		rgb[3 * i] = (shown[i] >> 11) * 255 / 31;
		rgb[3 * i + 1] = (shown[i] >> 5 & 63) * 255 / 63;
		rgb[3 * i + 2] = (shown[i] & 31) * 255 / 31;
	}
	out(1, "P6 320 240 255\n");
	sc(4004, 1, (long)rgb, sizeof rgb);
	sc(4001, why || problem, 0, 0);
}
int main(void) {
	const u32* imports = (const u32*)(app + head[0x28 / 4]);
	u8* base = (u8*)head[0x78 / 4];
	u32 size = head[0x6C / 4], total = head[0x7C / 4], i;
	int (*load)(void*, int) = (void*)head[0x74 / 4];
	int (*run)(const u16*) = exported("AppMain");
	int (*extension)(char*) = exported("getext");
	bool viewer = exported("GetFileType") != 0;
	static char path[64] = "A:\\GAME\\", text[4] = "???";
	static u32 dummy;

#ifndef NO_TIMER
	start_timer();
#endif
	fill_heap();
	_memset(base, FILL, total + 64);
	_memcpy(base, app + head[0x68 / 4], size);
	for(i = 0; i < imports[0]; i++)
		link_import(imports, i);
	task[PLAYER].sp = &dummy;
	if(find("touches.txt"))
		read_keys((const char*)find("touches.txt")->start);

	check((void*)load == exported("dl_main"), "dl_main n'est pas le point d'entree");
	check(extension(text) == 1 && !text[0] && !extension(0), "getext()");
	if(load(0, 0) != 0)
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
	check(run(0) == 0, "AppMain(NULL)");
	check(run(fw_unicode(path)) == 1, "AppMain()");
	for(i = 0; i < TASKS; i++)
		check(i == PLAYER || !task[i].sp, "une tache tourne encore");
	check(!sound_open, "la sortie audio est restee ouverte");
	for(i = 0; i < 16; i++)
		check(!handle[i].data, "un fichier est reste ouvert");
	check(!searches, "une recherche de fichiers est restee ouverte");
	for(i = 0; i < 16; i++)
		check(!sems[i].used, "un semaphore n'est pas supprime");
	load(0, 1);
	check(!blocks, "memoire non liberee");
	finish(0);
	return 0;
}
