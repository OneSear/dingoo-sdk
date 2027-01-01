/* essai_divers.app : ce que seule la vraie console peut dire, parce que cela dépend de son matériel, de son firmware et de sa carte.
 * Horloge, tâches, mémoire, caches, adresses choisies, DMA, fichiers et vitesse de la carte, débit du son. Chaque ligne commence
 * par « ok » ou par « FAUX », ou donne une mesure. Il dure trois minutes environ.
 * Dans le simulateur, SECONDS, FILE_KB, SHARE, FRAMES et BLOCKS raccourcissent les essais. */
#include "controle.h"
#include <dirent.h>
#include <malloc.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <sys/cachectl.h>
#include <dingoo/cache.h>
#include <dingoo/jz4740.h>
#include <dingoo/slcd.h>
#include <jz4740/dma.h>
#include <jz4740/tlb.h>
#include <sml/mtaudio.h>
#include <sml/sound.h>
#include <SDL.h>

#ifndef SECONDS
#define SECONDS 60     /* durée de l'essai de l'horloge */
#define FILE_KB 4096   /* taille du fichier d'essai */
#define SHARE   8000   /* calculs d'environ 1 ms, pour mesurer ce que prend le système */
#define FRAMES  300    /* images de chaque essai du son : 5 secondes */
#define BLOCKS  400000 /* petits blocs pris ou rendus */
#endif
#define KB 1024
#define MB (1024 * 1024)

APP_STACK_SIZE(256 * KB);

/* ---- Pile de l'application : APP_STACK_SIZE ---- */
static uint32_t __attribute__((noinline)) large_array(void) {
	volatile uint32_t big[50 * KB];
	uint32_t i, wrong = 0;
	for(i = 0; i < 50 * KB; i++)
		big[i] = i * 7;
	OSTimeDly(5); /* les autres tâches et les interruptions passent */
	for(i = 0; i < 50 * KB; i++)
		wrong += big[i] != i * 7;
	return wrong;
}
static void stack(void) { check(!large_array(), "Tableau local de 200 Ko (APP_STACK_SIZE)"); }

/* ---- Horloge ---- */
static void clocks(void) {
	uint32_t from = clock_us(), ticks = OSTimeGet(), back = 0, fine = 0, read = 0, gap = 0, steps = 0, wrong = 0, spent;
	clock_t last = clock(), now;
	time_t first = time(NULL), second = first;
	while(clock_us() - from < SECONDS * 1000000u) {
		time_t t = time(NULL);
		(void)OSTimeGet();
		now = clock();
		back += now < last;
		if(now - last > gap)
			gap = now - last;
		fine += now % 1000 != 0;
		read++;
		last = now;
		if(t != second) {
			wrong += t != second + 1;
			steps++;
			second = t;
		}
	}
	spent = clock_us() - from;
	ticks = OSTimeGet() - ticks;
	check(_ticks_fine(), "Horloge fine : %lu pas du systeme en %u,%02u s", (unsigned long)ticks, HUNDREDTHS(spent, 1000000));
	check(!back, "clock(), %lu lectures : %lu reculs", (unsigned long)read, (unsigned long)back);
	check(fine > read / 2, "  plus precise que 1 ms, trou maximal %lu us", (unsigned long)gap);
	check(!wrong && steps + 1 >= spent / 1000000 && steps <= spent / 1000000 + 1, "time() : %lu secondes, %lu sauts",
	      (unsigned long)(second - first), (unsigned long)wrong);
}
/* Ce que le système prend à chaque pas de son horloge (10 ms) : le même calcul, selon qu'un pas est arrivé pendant ce temps */
static uint32_t __attribute__((noinline)) work(uint32_t n) {
	uint32_t x = n;
	while(n--)
		x = x * 3 + 1;
	return x;
}
static void share(void) {
	static uint64_t sum[2];
	static uint32_t count[2];
	uint32_t i, a, b;
	volatile uint32_t keep;
	for(i = 0; i < SHARE; i++) {
		uint32_t ticks = OSTimeGet(), from = GetTickCount(), spent;
		keep = work(50000);
		spent = GetTickCount() - from;
		ticks = OSTimeGet() - ticks;
		if(ticks < 2) {
			sum[ticks] += spent;
			count[ticks]++;
		}
	}
	(void)keep;
	if(!count[0] || !count[1])
		return;
	a = sum[0] * 100 / count[0];
	b = sum[1] * 100 / count[1];
	b = b > a ? b - a : 0;
	say("     un pas du systeme : %lu,%02lu us, %u,%02u %% du temps", (unsigned long)(b / 100), (unsigned long)(b % 100),
	    HUNDREDTHS(b, 10000));
}

/* ---- Tâches ---- */
static char numbers[16][96];
static void number(char* s, int i) { sprintf(s, "%f %.3e %g %d", 3.14159265358979 * i, 1e-7 * (i + 1), 1.0 / (i + 1), i * 1000); }
static void* thread(void* data) {
	char s[96];
	int i, k, wrong = 0;
	for(i = 0; i < 40; i++)
		for(k = 0; k < 16; k++) {
			number(s, k);
			wrong += strcmp(s, numbers[k]) != 0;
			if(k == (int)(size_t)data)
				OSTimeDly(1);
		}
	return (void*)wrong;
}
static void threads(void) {
	pthread_t id[4];
	int i, wrong = 0, started = 0;
	void* result;
	for(i = 0; i < 16; i++)
		number(numbers[i], i);
	for(i = 0; i < 4; i++)
		started += !pthread_create(&id[i], NULL, thread, (void*)i);
	for(i = 0; i < started; i++) {
		pthread_join(id[i], &result);
		wrong += (int)result;
	}
	check(started == 4 && !wrong, "%d taches, sprintf(\"%%f\") : %d textes faux", started, wrong);
}

/* ---- Petits blocs de malloc() ---- */
static void small_blocks(void) {
	static struct {
		uint32_t* p;
		uint32_t size;
	} block[2000];
	size_t before = malloc_available(), after;
	uint32_t i, k, wrong = 0, refused = 0, from = clock_us();
	for(i = 0; i < BLOCKS; i++) {
		k = rnd() % 2000;
		if(!block[k].p) {
			block[k].size = 4 + rnd() % 400;
			block[k].p = malloc(block[k].size);
			if(block[k].p)
				memset(block[k].p, k, block[k].size);
			else
				refused++;
		}
		else {
			const uint8_t* p = (const uint8_t*)block[k].p;
			wrong += p[0] != (uint8_t)k || p[block[k].size / 2] != (uint8_t)k || p[block[k].size - 1] != (uint8_t)k;
			free(block[k].p);
			block[k].p = NULL;
		}
		if(i % 1000 == 0)
			(void)OSTimeGet();
	}
	for(k = 0; k < 2000; k++) {
		free(block[k].p);
		block[k].p = NULL;
	}
	from = clock_us() - from;
	check(!wrong && !refused, "%d petits blocs : %lu faux, %lu refuses", BLOCKS, (unsigned long)wrong, (unsigned long)refused);
	after = malloc_available(); /* malloc() garde de quoi donner les prochains petits blocs : 45 Ko au plus */
	check(before < after + 64 * KB, "  memoire libre : %lu Ko, puis %lu Ko", (unsigned long)(before / KB),
	      (unsigned long)(after / KB));
	say("     %u,%02u us par demande", HUNDREDTHS(from, BLOCKS));
}

/* ---- Code écrit par l'application ---- */
static void written_code(void) {
	static uint32_t code[64] __attribute__((aligned(32)));
	uint32_t i, k, wrong = 0;
	for(i = 0; i < 1000; i++) {
		uint32_t n = 1 + rnd() % 40, sum = 0;
		code[0] = 0x00801021; /* move v0, a0 */
		for(k = 1; k <= n; k++) {
			uint32_t v = rnd() & 0x7FF;
			code[k] = 0x24420000 | v; /* addiu v0, v0, v */
			sum += v;
		}
		code[n + 1] = 0x03E00008; /* jr ra */
		code[n + 2] = 0;
		cacheflush(code, (n + 3) * 4, ICACHE);
		wrong += ((uint32_t(*)(uint32_t))code)(i) != i + sum;
	}
	check(!wrong, "Code ecrit puis lance 1000 fois : %lu faux", (unsigned long)wrong);
}

/* ---- Adresses choisies par l'application ---- */
static void addresses(void) {
	uint8_t *ram = memalign(1 * MB, 1 * MB), *small = memalign(4 * KB, 12 * KB);
	volatile uint32_t* seen = (volatile uint32_t*)0x10000000;
	volatile uint32_t* pages = (volatile uint32_t*)0x30000000;
	uint32_t i, wrong = 0, entries = tlb_free();
	if(ram && small && tlb_map((void*)seen, ram, 1 * MB, 1 * MB, true) && tlb_map((void*)pages, small, 12 * KB, 4 * KB, true)) {
		for(i = 0; i < MB / 4; i += 16)
			seen[i] = i ^ 0x5A5A5A5A;
		for(i = 0; i < 12 * KB / 4; i++)
			pages[i] = ~i;
		OSTimeDly(10); /* le firmware et ses interruptions ne doivent pas y toucher */
		for(i = 0; i < MB / 4; i += 16)
			wrong += ((volatile uint32_t*)ram)[i] != (i ^ 0x5A5A5A5A) || seen[i] != (i ^ 0x5A5A5A5A);
		for(i = 0; i < 12 * KB / 4; i++)
			wrong += ((volatile uint32_t*)small)[i] != ~i || pages[i] != ~i;
		check(!wrong, "Memoire vue a 0x10000000 et 0x30000000");
	}
	else
		check(false, "tlb_map() refuse");
	tlb_reset();
	check(tlb_free() == entries, "  %lu entrees libres, rendues", (unsigned long)entries);
	free(small);
	free(ram);
}

/* ---- DMA et fichiers pendant un son ---- */
#define PART (64 * KB)
static uint32_t word(uint32_t at) { return at * 2654435761u ^ 0x5A5A1234; }
static void fill(uint32_t* p, uint32_t at, uint32_t size) {
	uint32_t i;
	for(i = 0; i < size / 4; i++)
		p[i] = word(at / 4 + i);
}
static uint32_t differences(const uint32_t* p, uint32_t at, uint32_t size) {
	uint32_t i, n = 0;
	for(i = 0; i < size / 4; i++)
		n += p[i] != word(at / 4 + i);
	return n;
}
static int16_t tone[2 * 4800];
static void chord(uint32_t input, uint32_t count) { /* un accord discret, qui recommence sans saut */
	uint32_t i;
	(void)input;
	for(i = 0; i < count; i++) {
		tone[2 * i] = ((i * 8 / count & 1) ? 1500 : -1500) + ((i * 10 / count & 1) ? 1000 : -1000);
		tone[2 * i + 1] = ((i * 8 / count & 1) ? 1500 : -1500) + ((i * 12 / count & 1) ? 1000 : -1000);
	}
}
static bool sound_on(uint32_t size) { /* l'accord, en boucle, mélangé huit fois par SML */
	sound_t s = {tone, 480, 48000, 16, 2};
	int i;
	chord(48000, 480);
	sound_buffer_size_set(size);
	if(!sound_init())
		return false;
	sound_volume_set(50);
	listen();
	for(i = 0; i < 8; i++)
		if(!sound_play(s, true))
			return false;
	return true;
}
static void sound_off(const char* what) {
	uint32_t n, us, played, i;
	for(i = 0; i < 100 && buffers < 20; i++) /* la carte a pu aller plus vite que le son */
		OSTimeDly(1);
	n = holes;
	us = silence;
	played = samples;
	sound_term();
	check(!n && played, "  le son, %s : %lu trous, %lu us de silence", what, (unsigned long)n, (unsigned long)us);
}
static void dma(void) {
	uint8_t *from = memalign(32, 150 * KB), *to = memalign(32, 150 * KB);
	uint32_t i, wrong = 0, since, channel = dma_free();
	if(!from || !to || channel == MAX_DMA_NUM) {
		check(false, "DMA : pas de canal libre");
		return;
	}
	if(!sound_on(1024))
		check(false, "sound_init() refuse");
	since = clock_us();
	for(i = 0; i < 100; i++) {
		fill((uint32_t*)from, i * 1000, 150 * KB);
		if(!dma_copy(channel, to, from, 150 * KB) || !dma_wait(channel, 100)) {
			wrong = 999999;
			break;
		}
		if(i % 10 == 0)
			wrong += differences((uint32_t*)to, i * 1000, 150 * KB);
		else
			wrong += ((uint32_t*)to)[37 * i] != word(i * 250 + 37 * i);
	}
	check(!wrong, "DMA : 100 copies de 150 Ko, %lu mots faux", (unsigned long)wrong);
	since = clock_us();
	for(i = 0; i < 20; i++) {
		dma_copy(channel, to, from, 150 * KB);
		dma_wait(channel, 100);
	}
	since = (clock_us() - since) / 20;
	say("     %lu us par copie", (unsigned long)since);
	fill((uint32_t*)from, 0, 150 * KB);
	check(dma_copy(channel, _lcd_get_frame(), from, 150 * KB) && dma_wait(channel, 100) &&
	          !differences((uint32_t*)_lcd_get_frame(), 0, 150 * KB),
	      "  vers l'image de l'ecran");
	sound_off("pendant ce temps");
	free(from);
	free(to);
}

/* ---- Fichiers ---- */
static const char big_file[] = "essai_divers.tmp", name_a[] = "essai_a.tmp", name_b[] = "essai_b.tmp", messages[] = "essai_messages.txt";
static uint32_t part[PART / 4] __attribute__((aligned(32)));
static uint32_t speed(uint32_t size, uint32_t us) { return (uint64_t)size * 1000000 / (us ? us : 1) / KB; }
static void files(void) {
	static const uint32_t sizes[] = {512, 4 * KB, 16 * KB, 64 * KB};
	uint32_t i, k, since, wrong, longest = 0;
	FILE* f;
	if(!sound_on(2048))
		check(false, "sound_init() refuse");
	f = fopen(big_file, "wb");
	since = clock_us();
	for(i = wrong = 0; f && i < FILE_KB * KB; i += PART) {
		fill(part, i, PART);
		wrong += fwrite(part, 1, PART, f) != PART;
	}
	if(!f || fclose(f))
		wrong++;
	since = clock_us() - since;
	check(!wrong, "Ecrire %d Ko pendant un son : %lu Ko/s", FILE_KB, (unsigned long)speed(FILE_KB * KB, since));
	sound_off("pendant l'ecriture");
	f = fopen(big_file, "r");
	for(k = 0; k < 4 && f; k++) {
		uint32_t whole = k ? FILE_KB * KB : FILE_KB * KB / 8;
		rewind(f);
		since = clock_us();
		for(i = 0; i < whole; i += sizes[k])
			wrong += fread(part, 1, sizes[k], f) != sizes[k];
		since = clock_us() - since;
		wrong += differences(part, whole - sizes[k], sizes[k]) != 0;
		say("     lire par %lu octets : %lu Ko/s", (unsigned long)sizes[k], (unsigned long)speed(whole, since));
	}
	rewind(f);
	for(i = 0; f && i < FILE_KB * KB; i += PART)
		wrong += fread(part, 1, PART, f) != PART || differences(part, i, PART);
	check(f && !wrong, "  relu en entier : %lu morceaux faux", (unsigned long)wrong);
	/* Reculs et sauts : un jeu trop gros pour la mémoire serait lu ainsi, morceau par morceau */
	for(i = wrong = 0, since = clock_us(); f && i < 200; i++) {
		uint32_t at = i & 1 ? rnd() % (FILE_KB / 4) * 4 * KB : (199 - i) * (FILE_KB / 4) / 200 * 4 * KB, us = clock_us();
		wrong += fseek(f, at, SEEK_SET) || fread(part, 1, 4 * KB, f) != 4 * KB;
		us = clock_us() - us;
		wrong += differences(part, at, 4 * KB) != 0;
		longest = us > longest ? us : longest;
	}
	since = clock_us() - since;
	check(f && !wrong, "  200 sauts, en avant et en arriere : %lu faux", (unsigned long)wrong);
	say("     un saut puis 4 Ko : %lu us, %lu us au plus", (unsigned long)(since / 200), (unsigned long)longest);
	if(f) {
		fseek(f, -100, SEEK_END);
		fread(part, 1, 40, f);
		fseek(f, -40, SEEK_CUR);
		wrong = fread(part, 1, 100, f) != 100 || differences(part, FILE_KB * KB - 100, 100) || ftell(f) != FILE_KB * KB;
		check(!wrong, "  depuis la fin, puis en arriere");
		fclose(f);
	}
	check(!remove(big_file) && !fopen(big_file, "rb"), "  efface");
}
static void renames(void) {
	uint32_t i, value, wrong = 0, left = 0;
	FILE* f;
	DIR* dir;
	struct dirent* entry;
	for(i = 0; i < 10; i++) {
		f = fopen(name_b, "wb");
		value = word(i);
		wrong += !f || fwrite(&value, 1, 4, f) != 4;
		if(f)
			fclose(f);
		wrong += rename(name_b, name_a) != 0;
		f = fopen(name_a, "rb");
		wrong += !f || fread(&value, 1, 4, f) != 4 || value != word(i);
		if(f)
			fclose(f);
		f = fopen(name_b, "rb");
		if(f) {
			left++;
			fclose(f);
		}
	}
	remove(name_a);
	dir = opendir(".");
	while(dir && (entry = readdir(dir)))
		left += strstr(entry->d_name, "~0") != NULL;
	if(dir)
		closedir(dir);
	check(!wrong && !left, "rename() sur un fichier qui existe, 10 fois : %lu faux, %lu restes", (unsigned long)wrong,
	      (unsigned long)left);
}
static void redirected(void) {
	char s[64], want[64];
	uint32_t i, wrong = 0;
	FILE* f;
	if(!freopen(messages, "w", stderr)) {
		check(false, "freopen() refuse");
		return;
	}
	for(i = 0; i < 20; i++)
		fprintf(stderr, "message %lu\n", (unsigned long)i);
	f = fopen(messages, "rb"); /* stderr est encore ouvert : chaque message doit déjà être sur la carte */
	for(i = 0; f && i < 20; i++) {
		sprintf(want, "message %lu\n", (unsigned long)i);
		wrong += !fgets(s, sizeof s, f) || strcmp(s, want);
	}
	check(f && !wrong, "freopen() : %lu messages pas encore ecrits", (unsigned long)wrong);
	if(f)
		fclose(f);
}

/* ---- Débit du son ---- */
/* Un émulateur : 60 images par seconde, dont chacune demande « busy » microsecondes de calcul. mtaudio_stream_write() le ralentit. */
static void stream(uint32_t input, uint32_t busy) {
	uint32_t i, left = 0, first = 0, spent, longest = 0, last = 0, n, us;
	listen();
	if(!mtaudio_stream_init(input, 2, 4)) {
		check(false, "mtaudio_stream_init(%lu) refuse", (unsigned long)input);
		return;
	}
	chord(input, input / 60);
	for(i = 0; i < FRAMES; i++) {
		uint32_t now = clock_us();
		while(clock_us() - now < busy);
		left += input;
		mtaudio_stream_write(tone, left / 60 <= 4800 ? left / 60 : 4800);
		left %= 60;
		now = clock_us();
		if(i == 20)
			first = now;
		if(i > 20 && now - last > longest)
			longest = now - last;
		last = now;
	}
	spent = last - first;
	n = holes;
	us = silence;
	mtaudio_stream_term();
	i = (uint64_t)(FRAMES - 21) * 100000000 / (spent ? spent : 1);
	check(!n && i > 5940 && i < 6060, "%lu Hz : %lu,%02lu images/s, %lu trous", (unsigned long)input, (unsigned long)(i / 100),
	      (unsigned long)(i % 100), (unsigned long)n);
	say("     sortie a %lu Hz, image la plus longue %lu us, silence %lu us", (unsigned long)rate, (unsigned long)longest,
	    (unsigned long)us);
}
static volatile uint32_t called, asked;
static void sdl_sound(void* data, Uint8* stream, int size) {
	static uint32_t at;
	int i;
	for(i = 0; i < size / 2; i++)
		((int16_t*)stream)[i] = (at++ / 50 & 1) ? 1500 : -1500;
	called++;
	asked += size;
}
static void sdl(uint32_t input, uint32_t wanted) {
	SDL_AudioSpec want = {0}, got;
	uint32_t from, spent, n;
	want.freq = input;
	want.format = AUDIO_S16SYS;
	want.channels = 1;
	want.samples = 512;
	want.callback = sdl_sound;
	listen();
	if(SDL_Init(SDL_INIT_AUDIO) < 0 || SDL_OpenAudio(&want, &got) < 0) {
		check(false, "SDL, %lu Hz : %s", (unsigned long)input, SDL_GetError());
		return;
	}
	SDL_PauseAudio(0);
	SDL_Delay(500);
	n = asked;
	from = clock_us();
	SDL_Delay(FRAMES * 1000 / 60);
	spent = clock_us() - from;
	n = (uint64_t)(asked - n) * 1000000 / (2 * got.channels) / spent;
	from = holes;
	SDL_CloseAudio();
	SDL_Quit();
	check(got.freq == (int)wanted && !from && n > wanted * 97 / 100 && n < wanted * 103 / 100,
	      "SDL, %lu Hz : %d Hz, %lu lus par seconde, %lu trous", (unsigned long)input, got.freq, (unsigned long)n,
	      (unsigned long)from);
}

static const struct {
	const char* what;
	void (*run)(void);
} parts[] = {
    {"la pile", stack},
    {"l'horloge, une minute", clocks},
    {"ce que prend le systeme", share},
    {"les taches", threads},
    {"les petits blocs", small_blocks},
    {"le code ecrit par l'application", written_code},
    {"les adresses choisies", addresses},
    {"le DMA", dma},
    {"les fichiers et la carte", files},
    {"rename()", renames},
    {"freopen()", redirected},
};

int main(void) {
	size_t i;
	if(!report_begin())
		return EXIT_FAILURE;
	say("Essais divers du SDK");
	for(i = 0; i < sizeof parts / sizeof *parts; i++) {
		doing(parts[i].what);
		if(stopped())
			break;
		parts[i].run();
	}
	if(i == sizeof parts / sizeof *parts) {
		doing("le debit du son");
		stream(32000, 8000);
		stream(32768, 8000);
		stream(65536, 8000);
		stream(44100, 12000);
		sdl(20000, 22050);
		sdl(44100, 44100);
	}
	say(bad ? "%d justes, %d FAUX" : "Tout est juste : %d controles", good, bad);
	report_end();
	return EXIT_SUCCESS;
}
