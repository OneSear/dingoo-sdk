/* Contrôle, sur la console, de la mémoire que le SDK emploie en plus de celle du firmware : le banc ne l'a vue que dans un
 * simulateur, d'après la lecture des firmwares. Ce programme :
 * 1. emplit la mémoire qui va du firmware au début de l'application, celle qui suit l'application, et trois zones que le firmware
 *    garde pour ses livres, sa musique et ses vidéos, sauf celles qui ont déjà servi depuis que la console est allumée. Il fait
 *    alors travailler le firmware pendant quelques secondes : écran, son, fichiers, dossier, touches, blocs de mémoire. Puis il
 *    regarde si une valeur a changé. Il recommence avec les valeurs contraires ;
 * 2. mesure ce que coûte la mémoire vive, que le simulateur ne fait que supposer : lire et écrire une ligne du cache, la demander
 *    en avance, la lire pendant qu'une image part vers l'écran, et les modes du cache que le manuel du processeur décrit, choisis
 *    par la table des adresses (TLB). Il note aussi les réglages laissés par le firmware, dont la mise en veille de la mémoire :
 *    sur batterie, le firmware la met en marche dès que l'application attend, et ne l'arrête plus. Lire avec et sans elle dit ce
 *    qu'elle coûte ;
 * 3. compare des copies dans un même banc de la mémoire et entre deux bancs. D'après son réglage, la mémoire vive a quatre bancs de
 *    8 Mo, et chacun garde ouverte la dernière page de 2 Ko employée : une copie qui va et vient entre deux pages du même banc devrait
 *    être plus lente, sauf si elle réserve d'un coup plusieurs lignes de la destination ;
 * 4. montre l'image de l'écran depuis un autre endroit : le firmware garde son adresse dans une variable, qu'il relit à chaque envoi.
 *    Ce programme la trouve par les instructions qui la lisent, y écrit l'adresse d'une mémoire que le firmware réserve à la sortie
 *    télé, dans son propre banc, puis remet tout en place. Si ces instructions ne sont pas celles attendues, il ne touche à rien.
 * Il dure une minute environ. Le Makefile en fait deux programmes : essai_memoire.app est chargé à l'adresse habituelle, et
 * essai_grande.app juste après le firmware, comme une application liée avec dingoo-large.xn.
 * Dans le simulateur, SECONDS et TURNS raccourcissent les essais. */
#include "rapport.h"
#include "../../dingoo_sdk/src/jz4740/tlb.c"  /* pour _tlb_write() : tlb_map() ne donne pas le choix du mode */
#include "../../dingoo_sdk/src/libc/malloc.c" /* pour la liste des trois zones ; malloc() est ensuite celui du firmware */
#include "../src/ecran.h"
#include <dirent.h>
#include <malloc.h>
#include <dingoo/cache.h>
#include <dingoo/jz4740.h>
#include <dingoo/slcd.h>
#include <dingoo/tvout.h>
#include <jz4740/cpu.h>
#include <sml/sound.h>

#ifndef SECONDS
#define SECONDS 20 /* durée de chacun des deux contrôles */
#define TURNS   32 /* tours de chaque mesure */
#endif
extern uint8_t _ftext[], _end[];
extern uintptr_t _start_stack;
#define LOW   0x806C0000u /* fin du firmware */
#define TABLE 0x80E80000u /* 32 octets que le firmware écrit quand la console s'allume : ce programme n'y touche pas */
#define HEAP  0x81000000u /* mémoire de malloc() */
#define SIZE  (1u << 20)  /* ce que parcourt chaque mesure */
#define PAGE  (1u << 18)  /* pages de la table des adresses */

/* ---- Contrôle ---- */
static uint32_t flip;
static void fill(uint32_t from, uint32_t to) {
	for(; from != to; from += 4)
		if(from - TABLE >= 32)
			*(volatile uint32_t*)from = from * 0x9E3779B1u ^ flip;
}
static uint32_t changed(uint32_t from, uint32_t to) {
	uint32_t count = 0;
	for(; from != to; from += 4) {
		uint32_t v = *(volatile uint32_t*)from;
		if(from - TABLE >= 32 && v != (from * 0x9E3779B1u ^ flip) && ++count <= 4)
			say("  %08lx : %08lx au lieu de %08lx", (unsigned long)from, (unsigned long)v,
			    (unsigned long)(from * 0x9E3779B1u ^ flip));
	}
	return count;
}

static int16_t tone[2 * 441];
static uint8_t block[20000], again[20000];
static uint32_t files, wrong_files;
static void write_and_read(uint32_t n) {
	uint32_t i;
	FILE* f = fopen("essai_memoire.tmp", "wb");
	for(i = 0; i < sizeof block; i++)
		block[i] = i * 7 + n;
	memset(again, 0, sizeof again);
	if(f) {
		fwrite(block, 1, sizeof block, f);
		fclose(f);
	}
	f = fopen("essai_memoire.tmp", "rb");
	if(f) {
		fread(again, 1, sizeof again, f);
		fclose(f);
	}
	remove("essai_memoire.tmp");
	files++;
	wrong_files += memcmp(block, again, sizeof block) != 0;
}
/* Fait travailler le firmware */
static void work(uint32_t seconds) {
	uint32_t n, since = clock_us();
	for(n = 0; clock_us() - since < seconds * 1000000; n++) {
		void* p = malloc(1000 + n % 64 * 5000);
		DIR* dir;
		gfx_rect_fill_draw(0, 236, n % WIDTH, 3, n & 256 ? COLOR_BLACK : COLOR_WHITE);
		display_flip(screen);
		sound_volume_set(10 + n % 20);
		if(n % 16 == 0)
			write_and_read(n);
		if(n % 16 == 8 && (dir = opendir(".")) != NULL) {
			while(readdir(dir)) { /* rien */
			}
			closedir(dir);
		}
		free(p);
		if(stopped())
			break;
		OSTimeDly(1);
	}
}

/* ---- Mesures : des boucles qui vont de l'adresse from à l'adresse to ---- */
static uint32_t zone; /* 1 Mo que rien n'emploie */
#define LINES(p) for(volatile uint32_t* p = (uint32_t*)from; p != (uint32_t*)to; p += 8)
#define COMPUTE asm volatile(".rept 64\n	addiu	$8, $8, 1\n.endr" : : : "$8") /* 64 cycles qui ne lisent rien */
static void read_line(uint32_t from, uint32_t to) {
	LINES(p)
		(void)*p;
}
static void write_line(uint32_t from, uint32_t to) {
	LINES(p)
		*p = 1;
}
static void read_words(uint32_t from, uint32_t to) {
	LINES(p)
		(void)p[0], (void)p[1], (void)p[2], (void)p[3], (void)p[4], (void)p[5], (void)p[6], (void)p[7];
}
static void write_words(uint32_t from, uint32_t to) {
	LINES(p)
		p[0] = p[1] = p[2] = p[3] = p[4] = p[5] = p[6] = p[7] = 1;
	asm volatile("sync");
}
static void prepare_words(uint32_t from, uint32_t to) {
	LINES(p) {
		__dcache_line_prepare((uint32_t*)p);
		p[0] = p[1] = p[2] = p[3] = p[4] = p[5] = p[6] = p[7] = 1;
	}
}
static void compute(uint32_t from, uint32_t to) {
	LINES(p)
		COMPUTE;
}
static void compute_read(uint32_t from, uint32_t to) {
	LINES(p) {
		COMPUTE;
		(void)*p;
	}
}
static void compute_fetch(uint32_t from, uint32_t to) {
	LINES(p) {
		__dcache_line_fetch((uint32_t*)p + 32);
		COMPUTE;
		(void)*p;
	}
}
static uint32_t megahertz(void) {
	uintptr_t core, memory;
	cpu_clock_get(&core, &memory);
	return core / 1000000;
}
static bool awake; /* arrête la mise en veille de la mémoire avant de mesurer */
/* Durée d'une boucle, en dixièmes de cycle du processeur par ligne de 32 octets. Une petite taille, recommencée, tient dans le
 * cache : c'est alors la durée de la boucle elle-même. */
static uint32_t cost(void (*loop)(uint32_t, uint32_t), uint32_t from, uint32_t size) {
	uint32_t i, since;
	__dcache_writeback_all();
	loop(from, from + size);
	OSTimeDly(2);
	if(awake)
		REG_EMC_DMCR &= ~EMC_DMCR_PDM;
	since = clock_us();
	for(i = 0; i < TURNS * (SIZE / size); i++)
		loop(from, from + size);
	since = clock_us() - since;
	return (uint64_t)since * megahertz() * 10 / (TURNS * (SIZE / 32));
}
static void tell(const char* name, void (*loop)(uint32_t, uint32_t)) {
	uint32_t far = cost(loop, zone, SIZE), near = cost(loop, zone, 8192);
	say("%-26s %4lu,%lu  dans le cache %3lu,%lu", name, (unsigned long)(far / 10), (unsigned long)(far % 10),
	    (unsigned long)(near / 10), (unsigned long)(near % 10));
}
/* Une image part vers l'écran par le DMA, qui lit la mémoire en même temps que le processeur */
static void sending(void) {
	const uint32_t part = SIZE / 8; /* lue bien avant la fin de l'envoi */
	uint32_t i, since, total = 0;
	for(i = 0; i < 4 * TURNS; i++) {
		OSTimeDly(2);
		_lcd_set_frame();
		since = clock_us();
		read_line(zone + i % 8 * part, zone + i % 8 * part + part);
		total += clock_us() - since;
	}
	total = (uint64_t)total * megahertz() * 10 / (4 * TURNS * (part / 32));
	say("%-26s %4lu,%lu", "  pendant l'envoi d'image", (unsigned long)(total / 10), (unsigned long)(total % 10));
}
static void settings(void) {
	uint32_t id, config, config1;
	asm volatile(".set push\n.set mips32\nmfc0 %0, $15\nmfc0 %1, $16\nmfc0 %2, $16, 1\n.set pop" : "=r"(id), "=r"(config), "=r"(config1));
	say("Processeur %08lx %08lx %08lx", (unsigned long)id, (unsigned long)config, (unsigned long)config1);
	say("Horloges %08lx %08lx, memoire %08lx %04x", (unsigned long)REG_CPM_CPCCR, (unsigned long)REG_CPM_CPPCR,
	    (unsigned long)REG_EMC_DMCR, REG_EMC_RTCOR);
	say("DMA de l'ecran %08lx, %08lx", (unsigned long)REG_DMAC_DCMD(0), (unsigned long)REG_DMAC_DMACR);
}
static void modes(void) {
	static const struct {
		uint32_t mode;
		const char* name;
	} list[] = {{3, "normal"}, {0, "ecriture directe"}, {2, "sans cache"}, {1, "sans, accelere"}, {6, "au fil de l'eau"}};
	const uint32_t place = 0x10000000;
	uint32_t i, k;
	for(i = 0; i < sizeof list / sizeof list[0]; i++) {
		uint32_t w, r, bad = 0;
		char name[48];
		sprintf(name, "mode %lu, %s", (unsigned long)list[i].mode, list[i].name);
		doing(name);
		__dcache_writeback_all();
		tlb_reset();
		if(!tlb_map((void*)place, (void*)zone, SIZE, PAGE, true)) {
			say("tlb_map() refuse");
			return;
		}
		for(k = 0; k < SIZE / (2 * PAGE); k++) { /* les mêmes entrées, avec un autre mode */
			uint32_t lo = ((zone & 0x1FFFFFFF) + 2 * k * PAGE) >> 12 << 6 | list[i].mode << 3 | _TLB_WRITE | _TLB_VALID | _TLB_GLOBAL;
			_tlb_write(k, place + 2 * k * PAGE, lo, lo + (PAGE >> 12 << 6), (PAGE - 4096) << 1);
		}
		w = cost(write_words, place, SIZE);
		r = cost(read_words, place, SIZE);
		for(k = 0; k < SIZE; k += 4)
			*(volatile uint32_t*)(place + k) = k ^ i;
		asm volatile("sync");
		__dcache_writeback_all(); /* lit ensuite la mémoire elle-même, par son adresse ordinaire */
		for(k = 0; k < SIZE; k += 4)
			bad += *(volatile uint32_t*)(zone + k) != (k ^ i);
		say("%-26s ecrire %3lu,%lu lire %3lu,%lu%s", name, (unsigned long)(w / 10), (unsigned long)(w % 10), (unsigned long)(r / 10),
		    (unsigned long)(r % 10), bad ? " FAUX" : "");
	}
	__dcache_writeback_all();
	tlb_reset();
}

/* ---- Copies, dans un même banc de la mémoire ou d'un banc à l'autre ---- */
#define COPY_LINE(from, to) asm volatile(".set push\n.set noreorder\n.set mips32\n" \
	"lw $8, 0(%0)\nlw $9, 4(%0)\nlw $10, 8(%0)\nlw $11, 12(%0)\nlw $12, 16(%0)\nlw $13, 20(%0)\nlw $14, 24(%0)\nlw $15, 28(%0)\n" \
	"sw $8, 0(%1)\nsw $9, 4(%1)\nsw $10, 8(%1)\nsw $11, 12(%1)\nsw $12, 16(%1)\nsw $13, 20(%1)\nsw $14, 24(%1)\nsw $15, 28(%1)\n" \
	".set pop" : : "r"(from), "r"(to) : "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "memory")
#define COPIED (SIZE / 4)
static uint32_t target; /* distance de la source à la destination */
static void copy(uint32_t from, uint32_t to) { /* réserve une ligne à la fois */
	for(; from != to; from += 32) {
		__dcache_line_fetch((void*)(from + 128));
		__dcache_line_prepare((void*)(from + target));
		COPY_LINE(from, from + target);
	}
}
static void copy_by_8(uint32_t from, uint32_t to) { /* les réserve huit par huit */
	uint32_t i;
	while(from != to) {
		for(i = 0; i < 256; i += 32)
			__dcache_line_prepare((void*)(from + target + i));
		for(i = 0; i < 8; i++, from += 32) {
			__dcache_line_fetch((void*)(from + 128));
			COPY_LINE(from, from + target);
		}
	}
}
static void tell_copy(const char* name, void (*loop)(uint32_t, uint32_t), uint32_t to) {
	uint32_t usual, quick;
	target = to - zone;
	usual = cost(loop, zone, COPIED);
	awake = true;
	quick = cost(loop, zone, COPIED);
	awake = false;
	say("%-19s%4lu,%lu  sans veille%4lu,%lu", name, (unsigned long)(usual / 10), (unsigned long)(usual % 10),
	    (unsigned long)(quick / 10), (unsigned long)(quick % 10));
}
static void banks(void) {
	/* La source et la destination ne doivent pas aller aux mêmes places du cache : d'où ces 2 Ko, sur les 4 Ko d'une voie */
	void* block = malloc(COPIED + 4096 + 2048); /* dans le tas du firmware, donc dans un autre banc que zone */
	const uint32_t same = zone + SIZE / 2 + 2048, other = (((uint32_t)block + 4095) & ~4095u) + 2048;
	if(!block)
		return;
	say("Copies de %08lx vers %08lx et %08lx", (unsigned long)zone, (unsigned long)same, (unsigned long)other);
	tell_copy("copier, meme banc", copy, same);
	tell_copy("  par 8 lignes", copy_by_8, same);
	tell_copy("copier, autre banc", copy, other);
	tell_copy("  par 8 lignes", copy_by_8, other);
	free(block);
}

/* ---- L'image de l'écran, montrée depuis un autre endroit : voir src/ecran.h ---- */
static void sending_time(void) { /* le firmware attend la fin d'un envoi avant d'en commencer un autre */
	uint32_t i, since;
	_lcd_set_frame();
	since = clock_us();
	for(i = 0; i < 16; i++)
		_lcd_set_frame();
	say("Envoi d'une image : %lu us", (unsigned long)((clock_us() - since) / 16));
}
static uint32_t copy_image(uint32_t to) { /* durée de memcpy(), en dixièmes de cycle par ligne */
	uint32_t i, since;
	__dcache_writeback_all();
	OSTimeDly(2);
	since = clock_us();
	for(i = 0; i < 4 * TURNS; i++)
		memcpy((void*)to, screen->buffer, IMAGE);
	since = clock_us() - since;
	return (uint64_t)since * megahertz() * 10 / (4 * TURNS * (IMAGE / 32));
}
static void moved(void) {
	const uint32_t old = (uint32_t)_lcd_get_frame();
	uint32_t i, used = 0, before, after, sent, new;
	if(!screen_find()) {
		say("Ecran : firmware inconnu, rien n'est fait");
		return;
	}
	new = screen_room + IMAGE;
	for(i = 0; i < TELEVISION; i += 4)
		used += word(screen_room + i) != 0;
	say("Ecran : son adresse est en %08lx", (unsigned long)screen_place);
	say("Memoire de la tele en %08lx, %s", (unsigned long)screen_room, used ? "DEJA SERVIE" : "a zero");
	if(isTVON()) {
		say("La tele est allumee : rien n'est fait");
		return;
	}
	before = copy_image(old);
	doing("image de l'ecran deplacee");
	OSTimeDly(4); /* l'envoi est fini */
	memcpy((void*)new, (void*)old, IMAGE);
	screen_set(new);
	after = copy_image(new);
	say("Ce texte est montre depuis un autre endroit");
	sent = REG_DMAC_DSAR(0) - (new & 0x1FFFFFFF);
	OSTimeDly(200);
	screen_set(old);
	memset((void*)new, 0, IMAGE); /* le firmware l'a trouvée à zéro */
	say("  lu en %08lx par le DMA%s", (unsigned long)(sent + new), sent <= IMAGE ? "" : ", au lieu du nouvel endroit");
	say("  y copier une image %3lu,%lu au lieu de %3lu,%lu", (unsigned long)(after / 10), (unsigned long)(after % 10),
	    (unsigned long)(before / 10), (unsigned long)(before % 10));
	say("  depuis %08lx", (unsigned long)screen->buffer);
}

/* ---- Les trois zones du firmware ---- */
static uint32_t idle; /* celles qui sont libres, un bit par ligne de _idle_list */
static const char* use(uint32_t i) {
	return _idle_list[i].size == 0x50000 ? "echo de la musique" : _idle_list[i].size == 0x30000 ? "videos" : "livres";
}
static void idle_look(void) {
	uint32_t i;
	idle = _idle_find();
	for(i = 0; i < _IDLE_COUNT; i++)
		if(_idle_exists(i))
			say("Firmware, %s : %lu Ko en %08lx, %s", use(i), (unsigned long)(_idle_list[i].size / 1024),
			    (unsigned long)_idle_list[i].start, idle >> i & 1 ? "a zero" : "DEJA SERVI, laisse");
}
static void idle_fill(void) {
	uint32_t i;
	for(i = 0; i < _IDLE_COUNT; i++)
		if(idle >> i & 1)
			fill(_idle_list[i].start, _idle_list[i].start + _idle_list[i].size);
}
static uint32_t idle_changed(void) {
	uint32_t i, k, count = 0;
	for(i = 0; i < _IDLE_COUNT; i++)
		if(idle >> i & 1) {
			k = changed(_idle_list[i].start, _idle_list[i].start + _idle_list[i].size);
			say("%lu Ko du firmware, %s : %lu valeurs changees", (unsigned long)(_idle_list[i].size / 1024), use(i), (unsigned long)k);
			count += k;
		}
	return count;
}
static void idle_clear(void) { /* le firmware s'attend à les trouver à zéro */
	uint32_t i;
	for(i = 0; i < _IDLE_COUNT; i++)
		if(idle >> i & 1)
			memset((void*)_idle_list[i].start, 0, _idle_list[i].size);
}

int main(void) {
	uint32_t i, k, before = (uint32_t)_ftext, after = ((uint32_t)_end + 31) & ~31u, count = 0;
	sound_t s = {tone, 441, 44100, 16, 2};
	if(!report_begin())
		return EXIT_FAILURE;
	say("Memoire : application de %08lx a %08lx", (unsigned long)before, (unsigned long)after);
	say("Pile du firmware : %08lx, image : %08lx", (unsigned long)_start_stack, (unsigned long)_lcd_get_frame());
	say("Libre : %lu Ko, plus grand bloc %lu Ko", (unsigned long)(malloc_available() / 1024),
	    (unsigned long)(malloc_largest() / 1024));
	_spare_stop(); /* ce programme emploie lui-même toute cette mémoire : malloc() ne doit plus la prendre */
	_spare_step = 3;
	idle_look();
	settings();
	for(i = 0; i < 441; i++)
		tone[2 * i] = tone[2 * i + 1] = (i % 147 < 74 ? i % 147 : 147 - i % 147) * 30 - 1100;
	if(!sound_init() || !sound_play(s, true))
		say("Pas de son");
	for(i = 0; i < 2 && !stopped(); i++) {
		doing(i ? "second controle" : "premier controle");
		flip = i ? 0xFFFFFFFFu : 0;
		fill(LOW, before);
		fill(after, HEAP);
		idle_fill();
		work(SECONDS);
		k = changed(LOW, before);
		say("%lu Ko avant l'application : %lu valeurs changees", (unsigned long)((before - LOW) / 1024), (unsigned long)k);
		count += k;
		k = changed(after, HEAP);
		say("%lu Ko apres : %lu valeurs changees", (unsigned long)((HEAP - after) / 1024), (unsigned long)k);
		count += k + idle_changed();
	}
	idle_clear();
	sound_term();
	say("%lu fichiers relus, %lu faux", (unsigned long)files, (unsigned long)wrong_files);
	say(count || wrong_files ? "Cette memoire SERT au firmware" : "Cette memoire est bien libre");

	zone = before - LOW >= SIZE ? LOW : (after + PAGE - 1) & ~(PAGE - 1);
	say("Cycles par ligne de 32 octets, a %lu MHz", (unsigned long)megahertz());
	tell("lire un mot", read_line);
	OSTimeDly(2);
	say("Mise en veille de la memoire : %s", REG_EMC_DMCR & EMC_DMCR_PDM ? "oui" : "non");
	awake = true;
	tell("  sans mise en veille", read_line);
	awake = false;
	sending();
	tell("ecrire un mot", write_line);
	tell("lire 8 mots", read_words);
	tell("ecrire 8 mots", write_words);
	tell("reserver, ecrire 8 mots", prepare_words);
	tell("calculer", compute);
	tell("calculer, lire", compute_read);
	tell("demander, calculer, lire", compute_fetch);
	modes();
	banks();
	sending_time();
	moved();
	report_end();
	return EXIT_SUCCESS;
}
