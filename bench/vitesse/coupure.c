/* essai_coupure.app : ce qu'un programme a écrit est-il sur la carte s'il n'a jamais fermé ses fichiers ?
 * Au premier lancement, il écrit vingt lignes de trois façons : dans stderr, envoyé dans un fichier par freopen() ; dans un fichier,
 * avec fsync() après chaque ligne ; dans un autre, avec fflush(). Puis le chien de garde redémarre la console, comme le fait l'écran
 * d'erreur. Au second, il compte ce qu'il retrouve. Les deux premiers fichiers doivent être entiers ; le dernier est là pour savoir. */
#include "rapport.h"
#include <unistd.h>
#include <dingoo/jz4740.h>
#define LINES 20
#define BEGUN "coupure0.txt" /* là depuis le premier lancement */

static const char* const path[3] = {"coupure1.txt", "coupure2.txt", "coupure3.txt"};

static int lines(const char* name) { /* combien des premières lignes sont là, et justes */
	char line[32], right[32];
	int n = 0;
	FILE* file = fopen(name, "rb");
	if(!file)
		return 0;
	while(fgets(line, sizeof line, file)) {
		snprintf(right, sizeof right, "ligne %d\n", n + 1);
		if(strcmp(line, right))
			break;
		n++;
	}
	fclose(file);
	return n;
}
static void found(void) {
	static const char* const how[3] = {"stderr", "fsync()", "fflush() seul, pour savoir"};
	int k;
	for(k = 0; k < 3; k++) {
		int n = lines(path[k]);
		say("%s %s : %d lignes sur %d", n == LINES ? "ok  " : k < 2 ? "FAUX" : "    ", how[k], n, LINES);
		remove(path[k]);
	}
	remove(BEGUN);
}
static void restart_console(void) {
	REG_TCU_TSCR = TCU_TSSR_WDTSC;
	REG_WDT_TCER = 0;
	REG_WDT_TCSR = WDT_TCSR_RTC_EN | WDT_TCSR_PRESCALE64;
	REG_WDT_TDR = 1;
	REG_WDT_TCNT = 0;
	REG_WDT_TCER = WDT_TCER_TCEN;
	for(;;) {
	}
}

int main(void) {
	FILE *file = fopen(BEGUN, "rb"), *synced, *flushed;
	int i;
	if(!report_begin())
		return EXIT_FAILURE;
	if(file) {
		fclose(file);
		found();
		report_end();
		return EXIT_SUCCESS;
	}
	say("Vingt lignes, et aucun fichier ferme");
	file = fopen(BEGUN, "wb");
	synced = fopen(path[1], "wb");
	flushed = fopen(path[2], "wb");
	if(!file || fclose(file) || !synced || !flushed || !freopen(path[0], "wb", stderr)) {
		say("FAUX la carte ne prend pas ces fichiers");
		report_end();
		return EXIT_FAILURE;
	}
	for(i = 1; i <= LINES; i++) {
		fprintf(stderr, "ligne %d\n", i);
		fprintf(synced, "ligne %d\n", i);
		fsync(fileno(synced));
		fprintf(flushed, "ligne %d\n", i);
		fflush(flushed);
	}
	say("La console va redemarrer toute seule.");
	say("Relance ensuite ce programme : il compte");
	say("les lignes que la carte a gardees.");
	OSTimeDly(300);
	restart_console();
	return EXIT_SUCCESS;
}
