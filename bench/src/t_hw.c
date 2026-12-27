/* Matériel : horloges (cpm.c, cpu.c), réglages de la mémoire vive (emc.c) et DMA (dma.c).
 * Les registres sont de simples cases de mémoire. Les limites viennent du manuel de programmation du JZ4740. */
#include "bench.h"
#include <dingoo/jz4740.h>
#include <jz4740/cpm.h>
#include <jz4740/cpu.h>
#include <jz4740/dma.h>
#include <jz4740/emc.h>
#define MHZ 1000000u
#define P(s) out(1, s)
#define N(v) outu(1, v, 0)
/* Lignes de la forme « texte : n » */
static void line(const char* s, u32 n) {
	P(s);
	P(" : ");
	N(n);
	P("\n");
}

/* ---------------------------------------------------------------- Horloges */

static const u8 divider[10] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32};
#define FIELD(reg, bit, bits) ((reg) >> (bit) & ((1u << (bits)) - 1))
/* Fréquence de la PLL d'après son registre, avant (raw) et après le diviseur de sortie */
static u32 pll_raw(void) { return (uint64_t)EXCLK_FREQ * (FIELD(REG_CPM_CPPCR, 23, 9) + 2) / (FIELD(REG_CPM_CPPCR, 18, 5) + 2); }
static u32 pll(void) {
	static const u8 shift[4] = {0, 1, 1, 2};
	return REG_CPM_CPPCR & 1 << 8 ? pll_raw() >> shift[FIELD(REG_CPM_CPPCR, 16, 2)] : EXCLK_FREQ;
}
/* Réglages vraisemblables du firmware : 336 MHz, mémoire au tiers, carte SD à 24 MHz, pixels à 16,8 MHz, et délais arrondis au
 * cycle supérieur pour une mémoire de 133 MHz (tRAS 45 ns, tRCD et tRP 20, tWR 7, tRC 65). On ne sait pas si les horloges du
 * LCD et de la carte partent de toute la fréquence de la PLL ou de la moitié (bit PCS) : les deux cas sont essayés. */
static u32 pcs = 1;
static void firmware(void) {
	REG_CPM_CPPCR = 54u << 23 | 0 << 18 | 0 << 16 | 1 << 10 | 1 << 8 | 0x20;
	REG_CPM_CPCCR = 1 << 30 | pcs << 21 | (pcs ? 2 : 1) << 16 | 2 << 12 | 2 << 8 | 2 << 4;
	REG_CPM_CLKGR = 0x4a10;
	REG_CPM_LPCDR = pcs ? 19 : 9;
	REG_CPM_MSCCDR = pcs ? 13 : 6;
	REG_CPM_I2SCDR = 0;
	REG_EMC_DMCR = 1 << 26 | 1 << 24 | 2 << 20 | 1 << 19 | 1 << 17 | 2 << 13 | 2 << 11 | 2 << 8 | 0 << 5 | 4 << 2 | 1;
	REG_EMC_RTCSR = 3;
	REG_EMC_RTCOR = 26;
	REG_EMC_RTCNT = 0;
}

static u32 masked; /* interruptions coupées */
u32 OSCPUSaveSR(void) {
	u32 old = masked;
	masked = 1;
	return old;
}
void OSCPURestoreSR(u32 old) { masked = old; }
static void (*at_exit)(void); /* fonction à appeler à la fin de l'application */
int atexit(void (*function)(void)) {
	at_exit = function;
	return 0;
}
static u32 detected; /* le firmware connaît la nouvelle fréquence */
void detect_clock(void) { detected = REG_CPM_CPPCR; }
/* État au moment où la PLL change */
static u32 change[3][2] = {{CPM_CLKGR}, {EMC_DMCR}, {(u32)&masked}};
#define CLOCK_GATE (change[0][1])
#define CLOCK_DMCR (change[1][1])
#define CLOCK_MASK (change[2][1])
#define STOPPED    (CPM_CLKGR_LCD | CPM_CLKGR_MSC)

static void t_pll(void) {
	u32 f, accepted = 0, wrong = 0, range = 0;
	for(f = 1; f <= 600; f++) {
		uintptr_t m = 0, n = 0, d = 0;
		firmware();
		if(!cpm_pll_freq_calc(f * MHZ, &m, &n, &d))
			continue;
		accepted++;
		cpm_pll_freq_set(m, n, d);
		wrong += pll() != f * MHZ || cpm_pll_freq_get() != f * MHZ;
		if(f != 12) /* PLL arrêtée */
			range += FIELD(REG_CPM_CPPCR, 18, 5) + 2 > 12 || pll_raw() < 100 * MHZ || pll_raw() > 500 * MHZ;
	}
	line("PLL, frequences acceptees de 1 a 600 MHz", accepted);
	line("   mal reglees ou mal relues", wrong);
	line("   hors des limites du manuel", range);
}

static void t_freq(void) {
	u32 i, lcd = 0, msc = 0, other = 0;
	for(i = 0; i < 2000; i++) {
		u32 cp, half;
		cpm_freq f;
		firmware();
		cp = (rnd() & 0xffe00000u) | rnd() % 32 << 16 | rnd() % 10 << 12 | rnd() % 10 << 8 | rnd() % 10 << 4 | rnd() % 10;
		REG_CPM_CPCCR = cp;
		REG_CPM_LPCDR = rnd() % 2048;
#ifdef ORIGINAL
		REG_CPM_MSCCDR = 1 + rnd() % 31; /* avec 0, il divise par zéro */
#else
		REG_CPM_MSCCDR = rnd() % 32;
#endif
		REG_CPM_I2SCDR = rnd() % 512;
		half = cp & 1 << 21 ? 336 * MHZ : 168 * MHZ;
		f = cpm_freq_get();
		lcd += f.lpclk != half / (REG_CPM_LPCDR + 1);
		msc += f.mscclk != half / (REG_CPM_MSCCDR + 1);
		other += f.pll != 336 * MHZ || f.cclk != 336 * MHZ / divider[cp & 15] || f.hclk != 336 * MHZ / divider[cp >> 4 & 15] ||
		         f.pclk != 336 * MHZ / divider[cp >> 8 & 15] || f.mclk != 336 * MHZ / divider[cp >> 12 & 15] ||
		         f.ldclk != half / (FIELD(cp, 16, 5) + 1) ||
		         f.i2sclk != (cp & 1u << 31 ? half / (REG_CPM_I2SCDR + 1) : EXCLK_FREQ);
	}
	line("cpm_freq_get(), 2000 reglages, erreurs pour l'horloge des pixels", lcd);
	line("   pour la carte SD", msc);
	line("   pour les autres", other);
}

static void t_freq_set(void) {
	u32 h, m, p, mhz, good = 0, accepted = 0, right = 0, wrong = 0, card = 0;
	for(mhz = 100; mhz <= 500; mhz += 100)
		for(h = 0; h < 10; h++)
			for(m = 0; m < 10; m++)
				for(p = 0; p < 10; p++) {
					u32 dh = divider[h], dm = divider[m], dp = divider[p], core = mhz * MHZ;
					bool valid = dh < 24 && (dm == dh || dm == 2 * dh) && dp % dh == 0 && dp % dm == 0, r;
					cpm_freq f, g, old;
					firmware();
					f = old = cpm_freq_get();
					if(p & 1)
						f.lpclk = f.mscclk = 0; /* garder leur vitesse */
					f.cclk = f.pll = core;
					f.hclk = core / dh;
					f.mclk = core / dm;
					f.pclk = core / dp;
					f.ldclk = 60 * MHZ;
					r = cpm_freq_set(f);
					if(!valid) {
						wrong += r;
						continue;
					}
					good++;
					accepted += r;
					g = cpm_freq_get();
					right += pll() == core && g.cclk == core && g.hclk == f.hclk && g.mclk == f.mclk && g.pclk == f.pclk &&
					         g.ldclk <= 60 * MHZ && REG_CPM_CLKGR == 0x4a10 && CLOCK_GATE & CPM_CLKGR_LCD;
					card += g.mscclk <= old.mscclk && g.mscclk >= old.mscclk * 5 / 6 && g.lpclk <= old.lpclk &&
					        g.lpclk >= old.lpclk * 5 / 6 && (CLOCK_GATE & STOPPED) == STOPPED && CLOCK_MASK && !masked &&
					        detected == REG_CPM_CPPCR;
				}
	line("cpm_freq_set(), reglages permis par le manuel", good);
	line("   acceptes", accepted);
	line("   justes", right);
	line("   qui gardent la vitesse de la carte SD et des pixels", card);
	line("   reglages interdits acceptes", wrong);
}

/* ---------------------------------------------------------------- Mémoire vive */

static const u8 refresh_order[8] = {0, 2, 4, 6, 8, 10, 11, 12};
/* Intervalle de rafraîchissement en cycles de la mémoire, 0 s'il est arrêté */
static u32 refresh(void) {
	u32 cks = REG_EMC_RTCSR & 7;
	return cks ? ((REG_EMC_RTCOR & 255) + 1u) << refresh_order[cks] : 0;
}

static void t_refresh(void) {
	u32 t, stopped = 0, late = 0, early = 0;
	for(t = 40; t <= 20000; t += 7) {
		firmware();
		REG_EMC_RTCSR = 1 + t % 7;
		emc_sdram_refresh_set(t);
		if(!refresh())
			stopped++;
		else if(refresh() > t)
			late++;
		else if(refresh() < t - t / 5)
			early++;
	}
	line("Rafraichissement, 2852 intervalles : arrete", stopped);
	line("   trop espace", late);
	line("   trop frequent de plus de 20 %", early);
}

static void t_timings(void) {
	u32 i, wrong = 0, other = 0, before;
	emc_sdram_timings a, b;
	for(i = 0; i < 1000; i++) {
		firmware();
		before = REG_EMC_DMCR;
		a.tras = 4 + rnd() % 8;
		a.rcd = 1 + rnd() % 4;
		a.tpc = 1 + rnd() % 8;
		a.trwl = 1 + rnd() % 4;
		a.trc = 1 + rnd() % 8 * 2;
		a.tcl = 2;
		a.tref = 1000 + rnd() % 1000;
		emc_sdram_timings_set(a);
		b = emc_sdram_timings_get();
		wrong += a.tras != b.tras || a.rcd != b.rcd || a.tpc != b.tpc || a.trwl != b.trwl || a.trc != b.trc || a.tcl != b.tcl;
		other += (before ^ REG_EMC_DMCR) >> 16 != 0;
	}
	line("Reglages de la memoire, 1000 essais : faux", wrong);
	line("   bits voisins modifies", other);
	firmware();
	a.tcl = 3;
	emc_sdram_timings_set(a);
	P("   latence CAS differente de celle de la barrette : ");
	P((REG_EMC_DMCR & 3) == 1 ? "refusee\n" : "acceptee\n");
}

/* Les délais de DMCR suffisent-ils à la mémoire ? */
static u32 ns(u32 cycles, u32 hz) { return cycles * (uint64_t)1000000000u / hz; }
static bool enough(u32 dmcr, u32 hz) {
	return ns(FIELD(dmcr, 13, 3) + 4, hz) >= 45 && ns(FIELD(dmcr, 11, 2) + 1, hz) >= 20 &&
	       ns(FIELD(dmcr, 8, 3) + 1, hz) >= 20 && ns(FIELD(dmcr, 5, 2) + 1, hz) >= 7 &&
	       ns(FIELD(dmcr, 2, 3) * 2 + 1, hz) >= 65;
}

/* Une fréquence en MHz, avec un chiffre après la virgule */
static void mhz1(u32 hz) {
	N(hz / MHZ);
	P(",");
	N(hz / (MHZ / 10) % 10);
}

static void t_cpu(void) {
	static const u16 core[] = {80, 200, 240, 300, 333, 336, 360, 400, 430, 500};
	u32 i;
	P(pcs ? "LCD et carte SD branches sur la PLL\n" : "LCD et carte SD branches sur la moitie de la PLL\n");
	for(i = 0; i < sizeof core / sizeof *core; i++) {
		u32 mclk, cp, src;
		firmware();
		P("cpu_clock_set(");
		N(core[i]);
		P(cpu_clock_set(core[i] * MHZ) && pll() == core[i] * MHZ ? " MHz) : memoire " : " MHz) : refuse, memoire ");
		cp = REG_CPM_CPCCR;
		mclk = pll() / divider[FIELD(cp, 12, 4)];
		N(mclk / MHZ);
		P(" MHz");
		/* Si la fréquence monte, les délais doivent convenir dès que la PLL change */
		P(enough(REG_EMC_DMCR, mclk) && (mclk <= 112 * MHZ || enough(CLOCK_DMCR, mclk)) ? ", delais suffisants"
		                                                                              : ", delais trop courts");
		P((REG_EMC_DMCR & 3) == 1 ? "" : ", latence CAS modifiee");
		if(refresh()) {
			P(", rafraichie toutes les ");
			N(ns(refresh(), mclk));
			P(" ns");
		} else
			P(", jamais rafraichie");
		src = cp & 1 << 21 ? pll() : pll() / 2;
		P(", LCD ");
		N(src / (FIELD(cp, 16, 5) + 1) / MHZ);
		P(" MHz, pixels ");
		mhz1(src / ((REG_CPM_LPCDR & 0x7ff) + 1));
		P(" MHz, carte SD ");
		mhz1(src / (REG_CPM_MSCCDR + 1));
		P(REG_CPM_CLKGR == 0x4a10 ? " MHz" : " MHz, horloges arretees au depart remises en marche");
		P((CLOCK_GATE & STOPPED) == STOPPED && CLOCK_MASK && !masked ? "\n" : ", une autre tache peut s'en servir pendant ce temps\n");
	}
#ifndef ORIGINAL
	{
		/* Mémoire et bus limités : le processeur accélère seul. Le firmware les met à 112 MHz. */
		static const u16 bus[][2] = {{432, 112}, {420, 112}, {396, 112}, {400, 140}, {360, 60}, {336, 5}};
		static bool again;
		for(i = 0; i < sizeof bus / sizeof *bus; i++) {
			u32 mclk, cp;
			bool done;
			firmware();
			P("cpu_clock_set_bus(");
			N(bus[i][0]);
			P(", ");
			N(bus[i][1]);
			done = cpu_clock_set_bus(bus[i][0] * MHZ, bus[i][1] * MHZ);
			cp = REG_CPM_CPCCR;
			mclk = pll() / divider[FIELD(cp, 12, 4)];
			P(done ? " MHz) : processeur " : " MHz) : refuse, processeur ");
			N(pll() / divider[FIELD(cp, 0, 4)] / MHZ);
			P(" MHz, memoire ");
			N(mclk / MHZ);
			P(" MHz, bus ");
			N(pll() / divider[FIELD(cp, 4, 4)] / MHZ);
			P(" et ");
			N(pll() / divider[FIELD(cp, 8, 4)] / MHZ);
			P(enough(REG_EMC_DMCR, mclk) && (mclk <= 112 * MHZ || enough(CLOCK_DMCR, mclk)) ? " MHz, delais suffisants\n"
			                                                                              : " MHz, delais trop courts\n");
		}
		/* cpu_clock_reset() rend les réglages trouvés au premier changement : ceux du firmware */
		if(!again) {
			u32 before[6], k, same = 0;
			volatile u32* const reg[4] = {&REG_CPM_CPPCR, &REG_CPM_CPCCR, &REG_CPM_LPCDR, &REG_CPM_MSCCDR};
			again = true;
			firmware();
			for(k = 0; k < 4; k++)
				before[k] = *reg[k];
			before[4] = REG_EMC_DMCR;
			before[5] = REG_EMC_RTCOR;
			cpu_clock_set(432 * MHZ);
			P("Fin de l'application apres cpu_clock_set(432 MHz) : memoire ");
			N(pll() / divider[FIELD(REG_CPM_CPCCR, 12, 4)] / MHZ);
			if(at_exit)
				at_exit();
			P(at_exit == cpu_clock_reset ? " MHz, puis " : " MHz, cpu_clock_reset() pas appelee, ");
			N(pll() / divider[FIELD(REG_CPM_CPCCR, 12, 4)] / MHZ);
			for(k = 0; k < 4; k++) /* sans les bits d'état de la PLL ni celui qui applique les diviseurs */
				same += ((*reg[k] ^ before[k]) & (k == 0 ? 0xFFFF0300 : k == 1 ? ~(1u << 22) : ~0u)) == 0;
			same += REG_EMC_DMCR == before[4];
			same += REG_EMC_RTCOR == before[5];
			P(" MHz, registres revenus a leur valeur : ");
			N(same);
			P(" sur 6\n");
		}
	}
#endif
}

/* ---------------------------------------------------------------- DMA */

static u32 delays, endless, misaligned, block;
static bool real_time; /* OSTimeDly() dure vraiment 10 ms, à 336 MHz */
static bool port_repeats; /* source fixe : relit le même mot, ou autant d'octets que la taille du bloc */
static u8 fifo[4096] __attribute__((aligned(32)));
static u32 fifo_n;
/* Fait les transferts demandés, sauf erreur : le SDK d'origine s'en sert aussi sur des adresses mal alignées */
static void controller(void) {
	static const u8 size[8] = {4, 1, 2, 16, 32, 1, 1, 1}, width[4] = {4, 1, 2, 4};
	u32 ch, i;
	for(ch = 0; ch < MAX_DMA_NUM; ch++) {
		u32 s = REG_DMAC_DCCSR(ch), c = REG_DMAC_DCMD(ch), n = REG_DMAC_DTCR(ch) & 0xffffff;
		u32 from = REG_DMAC_DSAR(ch), to = REG_DMAC_DTAR(ch), unit = size[c >> 8 & 7], port = width[c >> 14 & 3];
		if((REG_DMAC_DMACR & 0xd) != 1 || (s & 0x8000001d) != 0x80000001u)
			continue;
		misaligned += ((to == 0x130500b0 ? from : from | to) & (unit - 1)) != 0;
		block += to != 0x130500b0 && c & DMAC_DCMD_TM;
		for(; n; n--) {
			if(to == 0x130500b0) { /* écran */
				for(i = 0; i < unit && fifo_n < sizeof fifo; i++)
					sc(9007, (long)&fifo[fifo_n++], from + (c & DMAC_DCMD_SAI ? i : i % port), 1);
			} else if(c & DMAC_DCMD_SAI || !port_repeats)
				sc(9007, to, from, unit);
			else
				for(i = 0; i < unit; i += port)
					sc(9007, to + i, from, port);
			from += c & DMAC_DCMD_SAI ? unit : 0;
			to += c & DMAC_DCMD_DAI ? unit : 0;
		}
		REG_DMAC_DTCR(ch) = 0;
		REG_DMAC_DCCSR(ch) = s | DMAC_DCCSR_TT;
	}
}
void OSTimeDly(u16 t) {
	u32 c = CYC();
	(void)t;
	delays++;
	while(real_time && CYC() - c < 3360000)
		(void)REG_DMAC_DMACR;
	controller();
	if(delays > 1000) { /* attente sans fin */
		u32 ch;
		for(ch = 0; ch < MAX_DMA_NUM; ch++)
			REG_DMAC_DCCSR(ch) = DMAC_DCCSR_TT;
		endless++;
		delays = 0;
	}
}
static void dma_reset(u32 status) {
	u32 ch;
	for(ch = 0; ch < MAX_DMA_NUM; ch++)
		REG_DMAC_DCCSR(ch) = status;
	REG_DMAC_DMACR = DMAC_DMACR_DMAE;
	REG_SLCD_STATE = 0;
	delays = misaligned = block = fifo_n = 0;
}

#define AREA 4096
static u8 from[AREA + 128] __attribute__((aligned(32))), to[AREA + 128] __attribute__((aligned(32)));
static u8 want[AREA + 128] __attribute__((aligned(32))), seen[AREA + 128] __attribute__((aligned(32)));
static bool same(void) {
	u32 i;
	for(i = 0; i < sizeof to / 4; i++)
		if(((u32*)to)[i] != ((u32*)want)[i])
			return 0;
	return 1;
}
/* Copies ou remplissages (width : 1, 2 ou 4 octets) de taille et d'alignement quelconques. Une fois sur deux, le programme
 * modifie pendant le transfert les octets voisins de la destination, comme le ferait une autre variable. */
static void t_dma(const char* name, u32 width) {
	u32 i, k, refused = 0, wrong[2] = {0, 0}, late = 0;
	dma_reset(DMAC_DCCSR_TT);
	for(i = 0; i < 600; i++) {
		u32 a = 1 + rnd() % 63, b = rnd() % 64, n = rnd() % (i % 3 ? 200 : AREA + 1), ch = rnd() % MAX_DMA_NUM;
		if(i & 2) { /* une fois sur deux, tout est aligné sur 4 octets */
			a = (a + 3) & ~3u;
			b &= ~3u;
			n &= ~3u;
		}
		port_repeats = rnd() & 1;
		for(k = 0; k < sizeof to / 4; k++) {
			((u32*)from)[k] = rnd();
			((u32*)want)[k] = ((u32*)to)[k] = rnd();
		}
		if(!(width ? dma_set(ch, to + a, n, from + (b & 60), width) : dma_copy(ch, to + a, from + b, n))) {
			refused++;
			continue;
		}
		for(k = 0; k < n; k++)
			want[a + k] = width ? from[(b & 60) + k % width] : from[b + k];
		if(i & 1) {
			want[a - 1] = to[a - 1] = 1;
			want[a + n] = to[a + n] = 2;
		}
		controller();
		dma_wait(ch, 0);
		if(!same()) {
			wrong[i & 1]++;
			COLD();
			continue;
		}
		sc(9007, (long)seen, (long)to, sizeof seen); /* mémoire vive, telle que la voient l'écran ou le DMA */
		for(k = a; k < a + n && seen[k] == want[k]; k++) {
		}
		late += k < a + n;
		COLD(); /* tout ce qui reste en cache est réécrit : la mémoire doit toujours être juste */
		wrong[i & 1] += !same();
	}
	P(name);
	line(", 600 essais : refuses", refused);
	line("   contenu faux", wrong[0]);
	line("   contenu faux si le programme modifie les octets voisins", wrong[1]);
	line("   resultat reste en partie dans le cache", late);
	line("   blocs a cheval", misaligned);
	line("   bus monopolise (mode bloc)", block);
}

static void t_dma_wait(void) {
	u32 c;
	dma_reset(0);
	line("Canal libre au demarrage, 6 pour aucun", dma_free());
	P("   sa premiere copie : ");
	P(dma_copy(dma_free(), to, from, AREA) ? "lancee\n" : "refusee\n");

	/* Transfert de 1 ms à 336 MHz */
	dma_reset(DMAC_DCCSR_NDES | DMAC_DCCSR_EN);
	sc(9009, DMAC_DCCSR(2), DMAC_DCCSR_NDES | DMAC_DCCSR_EN | DMAC_DCCSR_TT, 336000);
	REG_DMAC_DMACR = 0;
	real_time = 1;
	c = CYC();
	dma_wait(2, 0);
	c = CYC() - c;
	real_time = 0;
	line("Attente d'un transfert de 1 ms, duree en ms", (c + 168000) / 336000);

	dma_reset(DMAC_DCCSR_NDES | DMAC_DCCSR_EN | DMAC_DCCSR_AR);
	endless = 0;
	P("Erreur d'adresse : dma_wait() renvoie ");
	P(dma_wait(2, 0) ? "true" : "false");
	P(endless ? ", apres une attente sans fin\n" : "\n");

	dma_reset(DMAC_DCCSR_TT);
	for(c = 0; c < sizeof fifo; c++)
		from[c] = rnd();
	P("Copie vers l'ecran : ");
	if(!dma_copy(1, (void*)SLCD_FIFO, from, sizeof fifo))
		P("refusee\n");
	else {
		controller();
		for(c = 0; c < sizeof fifo && fifo[c] == from[c]; c++) {
		}
		P(fifo_n == sizeof fifo && c == sizeof fifo ? "juste\n" : "fausse\n");
	}
}

static u8 screen[2][320 * 240 * 2] __attribute__((aligned(32)));
static void t_dma_time(void) {
	u32 c, n;
	for(n = AREA; n; n = n == AREA ? sizeof screen[0] : 0) {
		dma_reset(DMAC_DCCSR_TT);
		WARMRUN(c, (dma_reset(DMAC_DCCSR_TT), dma_copy(3, screen[0], screen[1], n)));
		row(n == AREA ? "Lancer une copie de 4 096 octets" : "Lancer une copie de 153 600 octets", c);
	}
}

int main(void) {
	u32 width;
	sc(9008, 0, 0, 0);
	sc(9011, CPM_CPPCR, (long)change, 3);
	t_pll();
	t_freq();
	t_freq_set();
	t_refresh();
	t_timings();
	t_cpu();
	pcs = 0;
	t_cpu();
	line("Acces aux registres d'une largeur interdite", sc(9008, 0, 0, 0));
	t_dma_wait();
	t_dma("dma_copy()", 0);
	for(width = 1; width <= 4; width *= 2) {
		P("Motif de ");
		N(width);
		t_dma(" octets, dma_set()", width);
	}
	t_dma_time();
	return 0;
}
