/* Horloge plus fine qu'un tick : _ticks_get(), donc clock() et gettimeofday(), lit le compteur du JZ4740 qui fait les ticks.
 * Le test joue le rôle du matériel et de µC/OS-II : il fait avancer le compteur au milieu de n'importe quelle instruction, lève
 * le drapeau à la fin du tick, et compte ce tick dès que les interruptions ne sont pas coupées. */
#include "bench.h"
#include "time.c" /* pour accéder à ses variables */
#include <sys/time.h>
#include <dingoo/jz4740.h>

/* ---- Matériel ---- */
static volatile u32 channel, os_time, masked, now /* en pas du compteur */;
static u32 gap, spread /* de gap à gap + spread instructions entre deux pas */, lag /* et entre la fin d'un tick et son drapeau */;
/* Le manuel ne dit pas si le drapeau se lève quand le compteur arrive à sa dernière valeur, ou quand il repart de 0 */
static volatile u32 early;
static volatile bool raising; /* il va se lever */
static void serve(void) {
	if(!masked && REG_TCU_TFR >> channel & 1) {
		REG_TCU_TFR &= ~(1u << channel);
		os_time++;
	}
}
static void step(void) {
	u32 last = REG_TCU_TDFR(channel), n = REG_TCU_TCNT(channel);
	n = n == last ? 0 : n + 1;
	REG_TCU_TCNT(channel) = n;
	now++;
	raising = n == (early ? last : 0);
}
static void raise_flag(void) {
	raising = false;
	REG_TCU_TFR |= 1u << channel;
	serve();
}
static void pass(u32 n) {
	while(n--) {
		step();
		if(raising)
			raise_flag();
	}
}
u32 OSCPUSaveSR(void) {
	u32 old = masked;
	masked = 1;
	return old;
}
void OSCPURestoreSR(u32 old) {
	masked = old;
	serve();
}
u32 OSTimeGet(void) { return os_time; }

/* ---- Appelée par le simulateur au milieu du programme. $27 contient l'adresse où reprendre. ---- */
extern void interrupt(void);
asm(".text\n.set noreorder\n.set noat\n.globl interrupt\ninterrupt:\n"
    "addiu $29,$29,-104\n sw $1,16($29)\n sw $2,20($29)\n sw $3,24($29)\n sw $4,28($29)\n sw $5,32($29)\n sw $6,36($29)\n"
    "sw $7,40($29)\n sw $8,44($29)\n sw $9,48($29)\n sw $10,52($29)\n sw $11,56($29)\n sw $12,60($29)\n sw $13,64($29)\n"
    "sw $14,68($29)\n sw $15,72($29)\n sw $24,76($29)\n sw $25,80($29)\n sw $31,84($29)\n sw $27,88($29)\n mfhi $8\n"
    "mflo $9\n sw $8,92($29)\n jal interrupted\n sw $9,96($29)\n lw $8,92($29)\n lw $9,96($29)\n mthi $8\n mtlo $9\n"
    "lw $1,16($29)\n lw $2,20($29)\n lw $3,24($29)\n lw $4,28($29)\n lw $5,32($29)\n lw $6,36($29)\n lw $7,40($29)\n"
    "lw $8,44($29)\n lw $9,48($29)\n lw $10,52($29)\n lw $11,56($29)\n lw $12,60($29)\n lw $13,64($29)\n lw $14,68($29)\n"
    "lw $15,72($29)\n lw $24,76($29)\n lw $25,80($29)\n lw $31,84($29)\n lw $27,88($29)\n jr $27\n addiu $29,$29,104\n"
    ".set at\n.set reorder\n");
static void next(u32 instructions) { sc(9010, (long)interrupt, instructions, 0); }
#define NEVER 1000000000
#define END   60 /* instructions qui restent à exécuter ici quand next() revient, ou un peu plus */
void interrupted(void) {
	if(raising)
		raise_flag();
	else {
		step();
		if(raising && !lag)
			raise_flag();
	}
	next(END + (raising ? lag : gap + rnd() % (spread + 1)));
}

static void line(const char* s, u32 n) {
	out(1, s);
	outu(1, n, 0);
	out(1, "\n");
}
/* Un tick de len pas, compté depuis le registre de contrôle ctrl */
static void timer(u32 n, u32 ctrl, u32 len) {
	u32 i;
	for(i = 0; i < 8; i++)
		REG_TCU_TCSR(i) = REG_TCU_TCNT(i) = REG_TCU_TDFR(i) = 0;
	channel = n;
	REG_TCU_TCSR(n) = ctrl;
	REG_TCU_TDFR(n) = len - 1;
	REG_TCU_TER = 1u << n;
	REG_TCU_TMR = ~(1u << n);
	REG_INTC_IMR = ~(1u << (n > 1 ? IRQ_TCU2 : IRQ_TCU0 - n));
	REG_TCU_TFR = 0;
}

#ifndef ORIGINAL
#define LEN 328
/* Temps rendu, en pas du compteur, avec la même origine que now */
static u32 measure(void) {
	u32 f, t = _ticks_get(&f);
	return t * LEN + f / (0xFFFFFFFF / LEN);
}
static void start(u32 t, u32 count) {
	os_time = t;
	REG_TCU_TCNT(0) = count;
	REG_TCU_TFR = 0;
	raising = masked = 0;
	/* si le tick est compté dès que le compteur arrive à LEN - 1, ce moment est le début du tick */
	now = t * LEN + (early ? (count + 1) % LEN : count);
}

/* Le compteur avance d'un pas après chacune des instructions de _ticks_get() */
static void t_race(void) {
	static const u16 counts[] = {0, 1, 150, LEN - 3, LEN - 2, LEN - 1};
	u32 c, k, m, t = 1, n = 0, bad = 0, worst = 0;
	gap = 3000;
	spread = 0;
	for(early = 0; early < 2; early++)
		for(c = 0; c < 6; c++)
			for(m = 0; m < 2; m++)
				for(k = 1; k < 260; k++, n++) {
					u32 from, got, to;
					start(t += 2, counts[c]);
					masked = m;
					from = now;
					next(k);
					got = measure();
					next(NEVER);
					to = now;
					/* un pas de moins quand early est vrai : on ne peut pas le savoir */
					bad += got + 1 < from || got > to;
					if(from > got && from - got > worst)
						worst = from - got;
					OSCPURestoreSR(0);
				}
	line("Un pas du compteur apres chaque instruction, essais : ", n);
	line("   heures fausses : ", bad);
	line("   retard le plus grand, en pas de 30,5 us : ", worst);
}

/* Le compteur tourne sans arrêt. Des appels au hasard, parfois avec les interruptions coupées. */
static void t_run(u32 max_lag, const char* text) {
	u32 i, n = 0, bad = 0, back = 0, late = 0;
	for(early = 0; early < 2; early++) {
		u32 last;
		start(50000 + 50000 * early, 5);
		lag = max_lag;
		gap = 0;
		spread = 300;
		last = now;
		next(gap);
		for(i = 0; i < 200000; i++, n++) {
			u32 from, got, to, m = !(rnd() & 7);
			for(to = rnd() & 63; to--;)
				asm volatile("");
			if(m)
				OSCPUSaveSR();
			from = now;
			got = measure();
			to = now;
			if(m)
				OSCPURestoreSR(0);
			late += got + 1 < from;
			bad += got > to || got + LEN < from;
			back += got < last;
			last = got;
		}
		next(NEVER);
	}
	lag = 0;
	line(text, n);
	line("   retours en arriere : ", back);
	line("   heures en avance, ou en retard d'un tick : ", bad);
	line("   autres heures en retard : ", late);
}

/* Trouve-t-il le bon compteur ? half : la moitié d'un tick, en millièmes */
static u32 half(u32 count) {
	u32 f, i;
	_timer.searched = false;
	_timer.count = 0;
	os_time += 2;
	REG_TCU_TCNT(channel) = count;
	i = _ticks_get(&f);
	return i == os_time ? (u32)(((unsigned long long)f * 1000 + 0x80000000u) >> 32) : 9999;
}
static void t_find(void) {
	static const struct {
		const char* name;
		u16 ctrl, len;
	} t[] = {
	    {"32 768 Hz                  ", TCU_TCSR_RTC_EN, 328},
	    {"12 MHz / 4                 ", TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE4, 30000},
	    {"12 MHz / 1024              ", TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE1024, 117},
	    {"bus peripherique / 64      ", TCU_TCSR_PCK_EN | TCU_TCSR_PRESCALE64, 17500},
	    {"32 768 Hz, 1000 Hz         ", TCU_TCSR_RTC_EN, 33},
	    {"12 MHz / 64, 100,9 Hz      ", TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE64, 1858},
	    {"12 MHz / 64, 103 Hz        ", TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE64, 1820},
	};
	u32 i, n, ok;
	/* 336 MHz, bus périphérique au tiers */
	REG_CPM_CPPCR = 54u << 23 | 0 << 18 | 0 << 16 | 1 << 10 | 1 << 8 | 0x20;
	REG_CPM_CPCCR = 1 << 30 | 1 << 21 | 2 << 16 | 2 << 12 | 2 << 8 | 2 << 4;
	for(i = 0; i < sizeof t / sizeof *t; i++) {
		for(n = ok = 0; n < 8; n++) {
			u32 got;
			timer(n, t[i].ctrl, t[i].len);
			got = half(t[i].len / 2);
			ok += got >= 495 && got <= 505;
		}
		out(1, "Compteur a ");
		out(1, t[i].name);
		line(": trouve sur les canaux, sur 8 : ", ok);
	}
	timer(3, TCU_TCSR_RTC_EN, 328);
	REG_TCU_TER = 0;
	line("   arrete, millieme de tick rendu : ", half(164));
	timer(3, TCU_TCSR_RTC_EN, 328);
	REG_TCU_TMR = ~0u;
	line("   sans interruption : ", half(164));
	timer(3, TCU_TCSR_RTC_EN, 328);
	REG_INTC_IMR = ~0u;
	line("   interruption refusee par le processeur : ", half(164));
	timer(3, TCU_TCSR_RTC_EN, 328);
	REG_CPM_CLKGR = CPM_CLKGR_TCU;
	line("   TCU eteint : ", half(164));
	REG_CPM_CLKGR = 0;
	/* Un autre canal actif : un variateur de lumière, sans interruption */
	timer(5, TCU_TCSR_RTC_EN, 328);
	REG_TCU_TER |= 1 << 2;
	REG_TCU_TCSR(2) = TCU_TCSR_RTC_EN | TCU_TCSR_PWM_EN;
	REG_TCU_TDFR(2) = 327;
	REG_TCU_TCNT(2) = 300;
	line("   avec un second compteur de 10 ms, sans interruption : ", half(164));
	/* Il s'arrête sur sa dernière valeur : l'horloge continue, avec un pas de 10 ms */
	timer(0, TCU_TCSR_RTC_EN, 328);
	half(164);
	REG_TCU_TCNT(0) = 327;
	for(i = ok = 0; i < 3; i++) {
		u32 f, t;
		os_time++;
		t = _ticks_get(&f);
		ok += t == os_time && !f;
	}
	line("   bloque sur sa derniere valeur, heures justes sur 3 : ", ok);
}
#endif

/* Un jeu à 60 images par seconde, avec la boucle des exemples du SDK et 0 à 9 ms de calcul par image : écart entre le début de
 * chaque image et le moment prévu */
static u32 passed(void) {
	static u32 last;
	u32 t, delta;
	next(3000); /* pour ne pas attendre sans fin que le compteur quitte sa dernière valeur */
	t = clock();
	next(NEVER);
	delta = t - last;
	last = t;
	return delta;
}
static void t_game(void) {
	const u32 rate = CLOCKS_PER_SEC / 60;
	u32 i, tick = 0, sum = 0, worst = 0;
	early = 0;
	timer(0, TCU_TCSR_RTC_EN, 328);
	os_time = masked = raising = now = 0;
	passed();
	for(i = 1; i <= 3000; i++) {
		int off;
		pass(rnd() % 300);
		tick += passed();
		if(tick < rate) {
			u32 wait = (rate - tick) * OS_TICKS_PER_SEC / CLOCKS_PER_SEC;
			for(wait += os_time; os_time < wait;) /* OSTimeDly() */
				pass(1);
			while(tick < rate) {
				pass(1);
				tick += passed();
			}
		}
		tick -= rate;
		off = now - (u32)((unsigned long long)i * rate * (328 * OS_TICKS_PER_SEC) / CLOCKS_PER_SEC);
		off = off < 0 ? -off : off;
		sum += off;
		if(off > worst)
			worst = off;
	}
	line("Jeu a 60 images par seconde, ecart moyen avec le moment prevu, en us : ", sum * (10000 / 40) / 3000 * 40 / 328);
	line("   ecart le plus grand : ", worst * 10000 / 328);
}

int main(void) {
	clock_t (*volatile read_clock)(void) = clock; /* pour que le compilateur garde l'appel */
	u32 c1, c2;
	struct timeval tv;
	next(NEVER);
	t_game();
#ifndef ORIGINAL
	early = 0;
	timer(0, TCU_TCSR_RTC_EN, LEN);
	half(100);
	t_race();
	t_run(0, "Compteur en marche, appels : ");
	t_run(25, "Compteur en marche, drapeau leve 25 instructions trop tard, appels : ");
	t_find();
#endif
	early = 0;
	timer(0, TCU_TCSR_RTC_EN, 328);
	os_time += 2;
	REG_TCU_TCNT(0) = 100;
	clock();
	WARMRUN(c1, read_clock());
	WARMRUN(c2, gettimeofday(&tv, 0));
	row("clock()", c1);
	row("gettimeofday()", c2);
	return 0;
}
