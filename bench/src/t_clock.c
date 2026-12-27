/* Horloge plus fine qu'un pas du système (partie 3.15) : _ticks_get(), donc clock(), time(), gettimeofday(), usleep() et
 * SDL_GetTicks(), lance un compteur du JZ4740 dont le firmware ne se sert pas (canal 5 du TCU, quartz de 12 MHz divisé par
 * 256 : 46 875 pas par seconde, 16 bits) et compte ses tours avec les pas du système, qui viennent d'un autre quartz (un pas
 * toutes les 328 périodes de 32 768 Hz). Le test joue le rôle du matériel et de µC/OS-II : il fait avancer le compteur au
 * milieu de n'importe quelle instruction, et compte les pas du système dès que les interruptions ne sont pas coupées. */
#include "bench.h"
#include "time.c" /* pour accéder à ses variables */
#include <sys/time.h>
#include <dingoo/jz4740.h>
typedef unsigned long long u64;

/* ---- Matériel ---- */
#define CH    5
#define FLAGS (1u << CH | 1u << (CH + 16))
static volatile u32 now;                      /* temps écoulé, en pas du compteur : 1 / 46 875 s */
static volatile u32 os_time, masked, pending; /* pas du système comptés, ou en attente pendant que les interruptions sont coupées */
static u64 part;                              /* partie écoulée du pas du système en cours, en 1 / 32 768 de pas du compteur */
static u32 tick_len = 15375000;               /* sa durée. Une autre valeur : les deux quartz ne sont pas d'accord. */
static bool frozen;                           /* le compteur n'avance pas, quoi que disent ses registres */
static u32 irqs;                              /* interruptions qu'il a demandées : le firmware redémarrerait la console */
static u32 started;                           /* moment où il a démarré */
static bool running;
static u32 gap, spread;                       /* de gap à gap + spread instructions entre deux pas du compteur */
static bool armed;                            /* le compteur avance pendant que le programme calcule */
static u32 slept, loops;                      /* pas du système passés dans OSTimeDly(), millisecondes passées dans delay_ms() */

static bool counting(void) {
	return !frozen && (REG_TCU_TER >> CH & 1) && !(REG_TCU_TSR >> CH & 1) && !(REG_CPM_CLKGR & CPM_CLKGR_TCU) &&
	       REG_TCU_TCSR(CH) == (TCU_TCSR_EXT_EN | TCU_TCSR_PRESCALE256);
}
static void serve(void) {
	if(!masked) {
		os_time += pending;
		pending = 0;
	}
}
static void advance(u32 n) {
	if(counting()) {
		u32 count = REG_TCU_TCNT(CH) + n, last = REG_TCU_TDFR(CH);
		if(!running) {
			running = true;
			started = now;
		}
		if(count > last) { /* il repart de 0 après sa dernière valeur, et lève ses drapeaux */
			REG_TCU_TFR |= FLAGS;
			irqs += (REG_TCU_TMR & FLAGS) != FLAGS;
			count %= last + 1;
		}
		REG_TCU_TCNT(CH) = count;
	}
	now += n;
	part += (u64)n << 15;
	if(part >= tick_len) {
		part -= tick_len;
		pending++;
		if(part >= tick_len) {
			pending += (u32)(part / tick_len);
			part %= tick_len;
		}
	}
	serve();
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
static void next(u32 instructions);
#define NEVER 1000000000
#define END   60 /* instructions qui restent à exécuter ici quand next() revient, ou un peu plus */
/* Le compteur avance d'un pas toutes les quelques instructions du programme, ou seulement quand le test le dit */
static void arm(bool on) {
	armed = on;
	next(on ? END + gap : NEVER);
}
/* Jusqu'au énième pas du système à venir */
void OSTimeDly(u16 n) {
	u32 end = os_time + n;
	bool was = armed;
	arm(false);
	slept += n;
	while(os_time < end)
		advance(1);
	arm(was);
}
/* La boucle du firmware : une milliseconde à peu près */
void delay_ms(u32 ms) {
	bool was = armed;
	arm(false);
	loops += ms;
	advance(ms * 46875 / 1000);
	arm(was);
}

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
void interrupted(void) {
	advance(1);
	next(END + gap + rnd() % (spread + 1));
}

static void line(const char* s, u32 n) {
	out(1, s);
	outu(1, n, 0);
	out(1, "\n");
}

#ifndef ORIGINAL
/* État du matériel quand l'application démarre : le firmware se sert des canaux 1 (touches), 3 (bip) et 7 (éclairage), et seul
 * le canal 1 l'interrompt. */
static void power_on(u32 os) {
	u32 i;
	for(i = 0; i < 8; i++)
		REG_TCU_TCSR(i) = REG_TCU_TCNT(i) = REG_TCU_TDFR(i) = REG_TCU_TDHR(i) = 0;
	REG_TCU_TCSR(CH) = TCU_TCSR_PCK_EN | TCU_TCSR_PWM_EN; /* ce qu'un autre programme aurait pu laisser */
	REG_TCU_TCNT(CH) = 1234;
	REG_TCU_TDFR(CH) = 99;
	REG_TCU_TER = 1 << 1 | 1 << 3 | 1 << 7;
	REG_TCU_TSR = 0xFF & ~(1 << 1 | 1 << 3 | 1 << 7);
	REG_TCU_TMR = 0x00FF00FF & ~(1u << 1);
	REG_TCU_TFR = FLAGS;
	REG_CPM_CLKGR = 0;
	memset(&_timer, 0, sizeof _timer);
	now = pending = masked = irqs = slept = loops = 0;
	part = 0;
	os_time = os;
	tick_len = 15375000;
	frozen = running = false;
}
/* Heure rendue, en quarts de pas du compteur : un centième de seconde en compte 1 875 */
static u32 measure(void) {
	u32 f, t = _ticks_get(&f);
	return t * 1875 + (u32)(((u64)f * 1875 + 0x80000000u) >> 32);
}
static u32 base; /* heure rendue au moment où le compteur a démarré */
/* Premier appel, qui lance le compteur, puis un second un peu plus tard */
static u32 start(u32 os) {
	u32 first;
	power_on(os);
	first = measure();
	advance(3);
	base = measure() - 4 * (now - started);
	return first;
}

static void t_start(void) {
	static u32 watch[2] = {TCU_TMR, 0}; /* adresse à lire, valeur lue */
	u32 first, back = 0, i;
	sc(9011, TCU_TESR, (long)watch, 1); /* masque des interruptions au moment où le compteur est mis en marche */
	first = start(40000);
	sc(9011, 0, 0, 0);
	out(1, "Premier appel : compteur en marche, sur le quartz de 12 MHz divise par 256, sur 16 bits : ");
	out(1, running && started == 0 && REG_TCU_TDFR(CH) == 0xFFFF && REG_TCU_TDHR(CH) == 0xFFFF ? "oui\n" : "NON\n");
	out(1, "   ses interruptions sont coupees avant sa mise en marche, ses drapeaux baisses : ");
	out(1, (watch[1] & FLAGS) == FLAGS && !(REG_TCU_TFR & FLAGS) ? "oui\n" : "NON\n");
	out(1, "   les autres compteurs gardent leurs reglages : ");
	out(1, REG_TCU_TER == (1 << 1 | 1 << 3 | 1 << 5 | 1 << 7) && REG_TCU_TSR == (0xFF & ~(1 << 1 | 1 << 3 | 1 << 5 | 1 << 7)) &&
	               REG_TCU_TMR == (0x00FF00FF & ~(1u << 1))
	           ? "oui\n"
	           : "NON\n");
	line("   heure rendue, en centiemes de seconde (40 000 pas de 10,01 ms) : ", first / 1875);
	line("   ecart avec la suite, en quarts de pas du compteur : ", first > base ? first - base : base - first);
	/* Des appels plus rapprochés qu'un pas du compteur */
	for(i = 0, first = measure(); i < 100; i++) {
		u32 t = measure();
		back += t < first;
		first = t;
	}
	line("   retours en arriere sur 100 appels sans attente : ", back);
	out(1, "   _ticks_fine() : ");
	out(1, _ticks_fine() ? "vrai\n" : "faux\n");
}

/* Le compteur avance d'un pas après chacune des instructions de _ticks_get(). Avant l'appel, il est près de repartir de 0, ou
 * un pas du système est près d'arriver, ou les deux. */
static void t_race(void) {
	static const u16 counts[] = {0, 1, 30000, 0xFFFD, 0xFFFE, 0xFFFF};
	u32 c, k, m, p, first, n = 0, bad = 0, worst = 0;
	gap = 3000;
	spread = 0;
	for(c = 0; c < 6; c++)
		for(p = 0; p < 2; p++)
			for(m = 0; m < 2; m++)
				for(k = 1; k < 200; k++, n++) {
					u32 from, got, to;
					start(1000 + n);
					advance((counts[c] - REG_TCU_TCNT(CH)) & 0xFFFF);
					if(p)
						part = tick_len - (2 << 15);
					masked = m;
					from = base + 4 * (now - started);
					next(k);
					got = measure();
					next(NEVER);
					to = base + 4 * (now - started);
					bad += got < from || got > to;
					OSCPURestoreSR(0);
				}
	line("Un pas du compteur apres chaque instruction de _ticks_get(), essais : ", n);
	line("   heures fausses : ", bad);
	/* Et pendant le premier appel, celui qui lance le compteur : il a démarré avant ou après ce pas */
	for(k = 1, bad = 0; k < 200; k++) {
		u32 got, limit;
		power_on(5000 + k);
		next(k);
		first = measure();
		next(NEVER);
		limit = now;
		advance(100 + k);
		got = measure();
		bad += !running || started > limit || got - first < 4 * (now - limit) || got - first > 4 * now + 1;
		if(got - first > 4 * (now - started) && got - first - 4 * (now - started) > worst)
			worst = got - first - 4 * (now - started);
	}
	line("   un pas pendant le premier appel, durees fausses ensuite, sur 199 : ", bad);
	line("   interruptions demandees par le compteur : ", irqs);
}

/* Le compteur tourne sans arrêt. Des appels au hasard, parfois avec les interruptions coupées : le pas du système est alors
 * compté en retard. */
static void t_run(void) {
	u32 i, bad = 0, back = 0, last, turns;
	start(50000);
	gap = 0;
	spread = 300;
	last = measure();
	next(gap);
	for(i = 0; i < 300000; i++) {
		u32 from, got, to, m = !(rnd() & 7);
		for(to = rnd() & 63; to--;)
			asm volatile("");
		if(m)
			OSCPUSaveSR();
		from = base + 4 * (now - started);
		got = measure();
		to = base + 4 * (now - started);
		if(m && !(rnd() & 3))
			for(m = rnd() % 3000; m--;) /* longtemps : plusieurs pas du système en retard */
				asm volatile("");
		if(masked)
			OSCPURestoreSR(0);
		bad += got < from || got > to;
		back += got < last;
		last = got;
	}
	next(NEVER);
	turns = (now - started) >> 16;
	line("Compteur en marche, appels au hasard : ", i);
	line("   tours du compteur pendant ce temps : ", turns);
	line("   retours en arriere : ", back);
	line("   heures fausses : ", bad);
	line("   interruptions demandees par le compteur : ", irqs);
}

/* Longtemps sans aucun appel : seuls les pas du système disent combien de tours le compteur a faits. Les deux quartz ne sont
 * jamais tout à fait d'accord : ppm est l'écart du second, en millionièmes. */
static u32 silence(u32 seconds, int ppm) {
	u32 i, worst = 0, last, before;
	start(777);
	tick_len = 15375000 + ppm * 15;
	last = measure();
	before = now;
	for(i = 0; i < 20; i++) {
		u32 got, want, d;
		advance(seconds * 46875 + rnd() % 65536);
		got = measure();
		want = last + 4 * (now - before);
		d = got > want ? got - want : want - got;
		if(d > worst)
			worst = d;
		last = got;
		before = now;
	}
	return worst;
}
static void t_silence(void) {
	static const u16 length[] = {1, 2, 10, 100, 990};
	u32 i;
	for(i = 0; i < 5; i++) {
		out(1, "Aucun appel pendant ");
		outu(1, length[i], 4);
		out(1, " s, erreur la plus grande en quarts de pas : quartz d'accord ");
		outu(1, silence(length[i], 0), 0);
		out(1, ", 200 millioniemes d'ecart ");
		outu(1, silence(length[i], 200), 0);
		out(1, " et ");
		outu(1, silence(length[i], -200), 0);
		out(1, "\n");
	}
	/* Au-delà d'un quart d'heure, l'écart entre les quartz peut dépasser un demi-tour : la durée vient des pas du système */
	out(1, "Aucun appel pendant 3600 s, erreur la plus grande en ms : quartz d'accord ");
	outu(1, silence(3600, 0) * 10 / 1875, 0);
	out(1, ", 200 millioniemes d'ecart ");
	outu(1, silence(3600, 200) * 10 / 1875, 0);
	out(1, " (720 ms dus aux quartz)\n");
}

/* Sans le compteur : l'heure est celle des pas du système, 10,01 ms chacun */
static u32 hundredths(u32 os) { return os + (os >> 10); }
static void t_fallback(void) {
	u32 i, f, t, bad = 0, back = 0, last, jump = 0;
	/* Le TCU n'a pas d'horloge : aucun de ses registres n'est touché */
	power_on(300);
	REG_CPM_CLKGR = CPM_CLKGR_TCU;
	for(i = 0; i < 2000; i++) {
		advance(rnd() % 1000);
		t = _ticks_get(&f);
		bad += t != hundredths(os_time) || f != ((os_time & 1023) * 1875 >> 10) * 2290649;
	}
	line("TCU sans horloge : heures differentes de celle des pas du systeme, sur 2 000 : ", bad);
	out(1, "   registres du compteur intacts : ");
	out(1, REG_TCU_TCNT(CH) == 1234 && REG_TCU_TDFR(CH) == 99 && REG_TCU_TER == (1 << 1 | 1 << 3 | 1 << 7) ? "oui" : "NON");
	out(1, _ticks_fine() ? ", _ticks_fine() vrai\n" : ", _ticks_fine() faux\n");
	/* Le compteur ne démarre pas */
	power_on(300);
	frozen = true;
	for(i = bad = 0, last = measure(); i < 2000; i++) {
		advance(rnd() % 1000);
		t = _ticks_get(&f);
		bad += t != hundredths(os_time) || f != ((os_time & 1023) * 1875 >> 10) * 2290649;
	}
	line("Compteur qui ne demarre pas : heures differentes de celle des pas du systeme, sur 2 000 : ", bad);
	out(1, _ticks_fine() ? "   _ticks_fine() vrai\n" : "   _ticks_fine() faux\n");
	/* Il est lu pour la première fois après un tour exact, à zéro : il marche pourtant */
	power_on(300);
	last = measure();
	advance(65536);
	measure();
	advance(100);
	t = measure();
	line("Lu apres un tour exact du compteur, puis 100 pas plus tard : duree rendue en pas, pour 65 636 : ", (t - last + 2) / 4);
	out(1, _ticks_fine() ? "   _ticks_fine() vrai\n" : "   _ticks_fine() faux\n");
	/* Il s'arrête en route : l'heure continue avec les pas du système, sans revenir en arrière ni sauter */
	start(300);
	advance(100000);
	last = measure();
	frozen = true;
	for(i = 0; i < 300; i++) {
		u32 before = now, want;
		advance(200 + rnd() % 3000);
		t = measure();
		want = 4 * (now - before);
		back += t < last;
		if(t - last > want && t - last - want > jump)
			jump = t - last - want;
		last = t;
	}
	line("Compteur arrete en route : retours en arriere sur 300 appels : ", back);
	line("   avance la plus grande d'un appel a l'autre, en ms : ", jump * 10 / 1875);
	t = measure();
	advance(46875 * 100);
	line("   100 s plus tard, duree rendue en ms : ", (measure() - t) * 10 / 1875);
	out(1, _ticks_fine() ? "   _ticks_fine() vrai\n" : "   _ticks_fine() faux\n");
}

/* time(), usleep() et sleep() */
static void t_wait(void) {
	static const u32 us[] = {0, 1, 100, 999, 5000, 9990, 10010, 10030, 16667, 20020, 33333, 250000, 1000000, 3000000};
	u32 i, k, least = ~0u, most = 0, late = 0, asleep = 0, whole = 0;
	struct timeval tv;
	start(360000); /* une heure après l'allumage */
	gettimeofday(&tv, 0);
	line("Une heure apres l'allumage (360 000 pas de 10,01 ms) : time() ", (u32)time(0));
	line("   gettimeofday(), secondes : ", tv.tv_sec);
	advance(46875 * 90);
	line("   time() 90 s plus tard : ", (u32)time(0));
	gap = 20;
	spread = 0;
	for(i = 0; i < sizeof us / sizeof *us; i++)
		for(k = 0; k < 20; k++) {
			u32 from, d, wanted = (u32)(((u64)us[i] * 46875 + 999999) / 1000000);
			advance(rnd() % 1000);
			whole += us[i] / 10010;
			from = now;
			arm(true);
			usleep(us[i]);
			arm(false);
			d = now - from;
			if(d < wanted)
				late++;
			else if(d - wanted > most)
				most = d - wanted;
			if(d >= wanted && d - wanted < least)
				least = d - wanted;
		}
	asleep = slept;
	line("usleep() de 0 a 3 s, 280 attentes : trop courtes ", late);
	line("   duree en trop, en pas du compteur (21 us) : de ", least);
	line("   a ", most);
	line("   pas du systeme entiers dans ces durees : ", whole);
	line("   pas du systeme passes a dormir : ", asleep);
	advance(rnd() % 1000);
	i = now;
	sleep(2);
	line("sleep(2), duree en ms : ", (now - i) * 8 / 375);
	/* Sans le compteur : la fin de l'attente passe par la boucle du firmware */
	power_on(1000);
	REG_CPM_CLKGR = CPM_CLKGR_TCU;
	for(i = late = most = 0; i < 100; i++) {
		u32 from, d, wanted = (5000 + 130 * i) * 3 / 64; /* en pas du compteur */
		advance(rnd() % 1000);
		from = now;
		usleep(5000 + 130 * i);
		d = now - from;
		late += d + 47 < wanted; /* la boucle du firmware compte en millisecondes */
		if(d > wanted && d - wanted > most)
			most = d - wanted;
	}
	line("Sans le compteur, usleep() de 5 a 18 ms, 100 attentes : trop courtes de plus d'une milliseconde ", late);
	line("   duree en trop, au plus, en us : ", most * 64 / 3);
}
#endif

/* Un jeu à 60 images par seconde, avec la boucle des exemples du SDK et 0 à 6 ms de calcul par image : écart entre le début de
 * chaque image et le moment prévu, qui tient compte de l'arrondi de cette boucle (16,66 ms par image) */
static u32 passed(void) {
	static u32 last;
	u32 t = clock(), delta = t - last;
	last = t;
	return delta;
}
static void t_game(void) {
	const u32 rate = CLOCKS_PER_SEC / 60;
	u32 i, tick = 0, sum = 0, worst = 0, begin;
	gap = 20;
	spread = 0;
	passed();
	begin = now;
	for(i = 1; i <= 3000; i++) {
		int off;
		advance(rnd() % 300);
		tick += passed();
		if(tick < rate) {
			u32 wait = (rate - tick) * OS_TICKS_PER_SEC / CLOCKS_PER_SEC;
			if(wait)
				OSTimeDly(wait);
			arm(true);
			while(tick < rate)
				tick += passed();
			arm(false);
		}
		tick -= rate;
		off = now - begin - (u32)((u64)i * rate * 46875 / CLOCKS_PER_SEC);
		off = off < 0 ? -off : off;
		sum += off;
		if((u32)off > worst)
			worst = off;
	}
	line("Jeu a 60 images par seconde, ecart moyen avec le moment prevu, en us : ", sum / 3000 * 64 / 3);
	line("   ecart le plus grand : ", worst * 64 / 3);
}

int main(void) {
	clock_t (*volatile read_clock)(void) = clock; /* pour que le compilateur garde l'appel */
	u32 c1, c2;
	struct timeval tv;
	next(NEVER);
#ifndef ORIGINAL
	t_start();
	t_race();
	t_run();
	t_silence();
	t_fallback();
	t_wait();
	start(1000);
#endif
	t_game();
	clock();
	WARMRUN(c1, read_clock());
	WARMRUN(c2, gettimeofday(&tv, 0));
	row("clock()", c1);
	row("gettimeofday()", c2);
	return 0;
}
