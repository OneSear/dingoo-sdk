/* Démarrage et fin d'une application C++ : les constructeurs passent dans l'ordre de init_priority, puis dans celui du fichier.
 * Après main(), les fonctions atexit() et les destructeurs passent dans l'ordre inverse, une seule fois.
 * Le mini-firmware vérifie aussi deux choses : le journal, que l'application ne ferme pas, est complet ; rien n'est écrit après
 * la mémoire annoncée par elf2app, malgré le trou qui précède une variable alignée. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" void text(const char* s);

static char aligned[4096] __attribute__((aligned(4096)));

static const char* const wanted[] = {"constructeur, priorite 200", "constructeur, priorite 2000", "constructeur 1",
    "constructeur 2", "main()", "atexit() 2", "destructeur de la variable locale", "atexit() 1", "destructeur 2",
    "destructeur 1", "destructeur, priorite 2000", "destructeur, priorite 200"};
static unsigned rank;
static FILE* journal;
static void step(const char* kind, const char* name) {
	char got[64], line[200];
	const char* next = rank < sizeof wanted / sizeof wanted[0] ? wanted[rank] : "rien";
	rank++;
	sprintf(got, "%s%s", kind, name);
	if(strcmp(got, next) == 0)
		sprintf(line, "%u. %s : ok\n", rank, got);
	else
		sprintf(line, "%u. FAUX (obtenu %s, attendu %s)\n", rank, got, next);
	text(line);
	if(!journal)
		journal = fopen("journal.txt", "wb");
	fputs(line, journal);
}

struct object {
	const char* name;
	object(const char* n) : name(n) { step("constructeur", name); }
	~object() { step("destructeur", name); }
};
static object one(" 1");
static object second __attribute__((init_priority(2000)))(", priorite 2000");
static object first __attribute__((init_priority(200)))(", priorite 200");
static object two(" 2");

struct local_object {
	~local_object() { step("destructeur", " de la variable locale"); }
};
static void end1() { step("atexit()", " 1"); }
static void end2() { step("atexit()", " 2"); }

int main(int argc, char** argv) {
	step("main()", "");
	text(argc == 1 && argv[0] && !argv[1] ? "argv[argc] est NULL : ok\n" : "argv[argc] est NULL : FAUX\n");
	aligned[sizeof aligned - 1] = 1;
	atexit(end1);
	static local_object local;
	atexit(end2);
	return 0;
}
