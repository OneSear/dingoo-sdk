/* Ce qu'un g++ récent attend de la bibliothèque C++ : operator delete avec la taille, __cxa_atexit() et __dso_handle pour
 * détruire les objets à la fin, __cxa_guard_*() pour les variables locales, construites au premier appel de leur fonction.
 * L'image du banc n'a pas de g++ 12. Ce fichier appelle donc ces fonctions par leur nom, et statiques.cpp les fait appeler
 * par g++ 4.1.2, grâce à deux options (voir la fin du Makefile du banc).
 * À la fin, les destructeurs et les fonctions atexit() passent ensemble, dans l'ordre inverse de leur enregistrement, puis
 * viennent les destructeurs des fichiers compilés comme d'habitude. */
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dingoo/ucos2.h>
#include "etapes.h"

extern "C" {
int __cxa_atexit(void (*function)(void*), void* argument, void* dso_handle);
extern void* __dso_handle;
int __cxa_guard_acquire(long long* guard);
void __cxa_guard_release(long long* guard);
void __cxa_guard_abort(long long* guard);
/* texte.c */
void watch_free(void);
extern void* last_freed;
}
void operator delete(void* p, size_t size) throw();
void operator delete[](void* p, size_t size) throw();
object& local(); /* statiques.cpp */

static const char* const wanted[] = {"constructeur de main.cpp", "constructeur a", "constructeur b", "main()",
    "constructeur de la variable locale", "__cxa_atexit() y", "atexit() 2", "__cxa_atexit() x, qui appelle exit()",
    "destructeur de la variable locale", "atexit() 1", "100 fonctions de __cxa_atexit(), la derniere d'abord",
    "destructeur b", "destructeur a", "destructeur de main.cpp"};
static const unsigned steps = sizeof wanted / sizeof wanted[0];
static unsigned rank;
void step(const char* kind, const char* name) {
	char got[80], line[240];
	const char* next = rank < steps ? wanted[rank] : "rien";
	rank++;
	sprintf(got, "%s%s", kind, name);
	if(strcmp(got, next) == 0)
		sprintf(line, "%u. %s : ok\n", rank, got);
	else
		sprintf(line, "%u. FAUX (obtenu %s, attendu %s)\n", rank, got, next);
	text(line);
}
static void check(const char* what, bool fine) {
	char line[200];
	sprintf(line, "%s : %s\n", what, fine ? "ok" : "FAUX");
	text(line);
}

/* Le dernier objet détruit : son destructeur passe par la liste .dtors, après toutes les fonctions de atexit(). */
struct last_object : object {
	last_object() : object(" de main.cpp") {}
	~last_object() { check("toutes les etapes sont passees, une fois chacune", rank == steps - 1); }
};
static last_object last;

static void end1() { step("atexit()", " 1"); }
static void end2() { step("atexit()", " 2"); }
static void direct(void* name) {
	bool leaves = strcmp((const char*)name, " x") == 0;
	step("__cxa_atexit()", leaves ? " x, qui appelle exit()" : (const char*)name);
	if(leaves)
		exit(0);
}
static int countdown = 100, out_of_order;
static void numbered(void* number) {
	out_of_order += (int)(size_t)number != --countdown;
	if(countdown == 0 && out_of_order == 0)
		step("100 fonctions de __cxa_atexit()", ", la derniere d'abord");
}

/* Tâche plus prioritaire que main() : elle demande un objet que main() est en train de construire. */
static long long guard, other_guard;
static volatile int answer = -1;
static void waiter(void*) {
	answer = __cxa_guard_acquire(&guard);
	OSTaskDel(10);
}

int main() {
	static OS_STK stack[1024];
	int i, failed = 0;
	step("main()", "");
	check("strcasecmp() et strncasecmp() en C++", strcasecmp("Rom.SMC", "rom.smc") == 0 && strncasecmp("ROM.a", "rom.b", 4) == 0);

	/* Le bloc doit revenir au firmware, comme avec delete et delete[]. */
	watch_free();
	int* one = new int;
	operator delete(one, sizeof(int));
	check("operator delete(p, taille) rend le bloc", last_freed == one);
	char* many = new char[1000];
	operator delete[](many, (size_t)1000);
	check("operator delete[](p, taille) rend le bloc", last_freed == many);
	operator delete((void*)0, (size_t)4);
	operator delete[]((void*)0, (size_t)4);
	check("operator delete(NULL, taille) ne fait rien", last_freed == many);

	check("__cxa_guard_acquire() : objet a construire", __cxa_guard_acquire(&guard) == 1 && *(char*)&guard == 0);
	OSTaskCreate(waiter, NULL, (OS_STK*)((size_t)&stack[1023] & ~7), 10);
	check("pendant la construction, une autre tache attend", answer == -1);
	__cxa_guard_release(&guard);
	check("__cxa_guard_release() marque le premier octet", *(char*)&guard != 0);
	for(i = 0; i < 100 && answer == -1; i++)
		OSTimeDly(1);
	check("elle trouve ensuite l'objet construit", answer == 0);
	check("__cxa_guard_acquire() : objet construit", __cxa_guard_acquire(&guard) == 0);
	i = __cxa_guard_acquire(&other_guard);
	__cxa_guard_abort(&other_guard);
	check("__cxa_guard_abort() : la construction est a refaire", i == 1 && *(char*)&other_guard == 0 &&
	    __cxa_guard_acquire(&other_guard) == 1);
	__cxa_guard_release(&other_guard);

	for(i = 0; i < 100; i++)
		failed += __cxa_atexit(numbered, (void*)(size_t)i, &__dso_handle) != 0;
	atexit(end1);
	check("variable locale : la meme aux deux appels", &local() == &local());
	failed += __cxa_atexit(direct, (void*)" x", &__dso_handle) != 0;
	atexit(end2);
	failed += __cxa_atexit(direct, (void*)" y", &__dso_handle) != 0;
	check("__cxa_atexit() rend 0", failed == 0);
	return 0;
}
