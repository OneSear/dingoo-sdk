/* Bibliothèque pthread : création, résultat, ordre, pthread_self(), pthread_exit(), détachement et mutex.
 * Deux cents threads de suite vérifient aussi que la pile, la tâche et le sémaphore de chacun sont rendus au firmware. */
#include "bench.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <dingoo/ucos2.h>

static char order[32];
static int orders;
static void step(char c) {
	if(orders < 31)
		order[orders++] = c;
}
static void ok(const char* what, long got, long wanted) {
	char s[160];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}

static pthread_t seen;
static void* add(void* p) {
	char text[32];
	int* v = (int*)p;
	seen = pthread_self();
	sprintf(text, "%d+%d=%.2f", v[0], v[1], (double)(v[0] + v[1]));
	return (void*)(long)(strcmp(text, "40+2=42.00") == 0 ? v[0] + v[1] : -1);
}
static void deep(int n) {
	pthread_exit((void*)(long)n);
}
static void* leaves(void* p) {
	deep((int)(long)p);
	return NULL;
}
static void* waits(void* p) {
	step('a');
	OSTimeDly(3);
	step('c');
	return p;
}
static void* nothing(void* p) {
	return p;
}

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int shared, inside, together, busy;
static void* counts(void* p) {
	int i;
	for(i = 0; i < 20; i++) {
		int v;
		pthread_mutex_lock(&mutex);
		together += inside++;
		v = shared;
		OSTimeDly(1); /* les autres threads tournent pendant ce temps */
		shared = v + 1;
		inside--;
		pthread_mutex_unlock(&mutex);
	}
	return p;
}

/* remove() depuis un thread : le firmware ne sait convertir un nom en Unicode que dans quelques-unes de ses tâches */
static void* remover(void* name) { return (void*)(long)remove(name); }

int main(void) {
	static int numbers[2] = {40, 2};
	pthread_t t[4];
	void* result = NULL;
	long i, sum;
	int e;

	e = pthread_create(&t[0], NULL, add, numbers);
	ok("pthread_create()", e, 0);
	e = pthread_join(t[0], &result);
	ok("pthread_join()", e, 0);
	ok("resultat du thread, qui se sert de sa pile", (long)result, 42);
	ok("pthread_self() dans le thread", pthread_equal(seen, t[0]) != 0, 1);
	ok("pthread_self() dans main()", pthread_equal(pthread_self(), t[0]) != 0, 0);
	ok("pthread_join() une seconde fois", pthread_join(t[0], NULL), ESRCH);

	pthread_create(&t[0], NULL, leaves, (void*)7);
	pthread_join(t[0], &result);
	ok("pthread_exit() dans une fonction appelee", (long)result, 7);

	pthread_create(&t[0], NULL, waits, NULL);
	step('b'); /* le thread attend : main() continue */
	pthread_join(t[0], NULL);
	step('d');
	ok("pthread_join() attend la fin du thread", strcmp(order, "abcd"), 0);

	for(i = 0, sum = 0; i < 200; i++) {
		if(pthread_create(&t[0], NULL, nothing, (void*)i) != 0 || pthread_join(t[0], &result) != 0)
			break;
		sum += (long)result;
	}
	ok("200 threads de suite", sum, 19900);

	for(i = 0, sum = 0; i < 100; i++)
		sum += (pthread_create(&t[0], NULL, nothing, NULL) == 0 && pthread_detach(t[0]) == 0);
	ok("100 threads detaches", sum, 100);

	for(i = 0; i < 4; i++)
		pthread_create(&t[i], NULL, counts, NULL);
	OSTimeDly(2);
	busy = pthread_mutex_trylock(&mutex);
	for(i = 0; i < 4; i++)
		pthread_join(t[i], NULL);
	ok("mutex : 4 threads ajoutent 20 fois 1", shared, 80);
	ok("mutex : jamais deux threads a la fois", together, 0);
	ok("pthread_mutex_trylock() d'un mutex pris", busy, EBUSY);
	ok("pthread_mutex_trylock() d'un mutex libre", pthread_mutex_trylock(&mutex), 0);
	ok("pthread_mutex_unlock()", pthread_mutex_unlock(&mutex), 0);
	ok("pthread_mutex_unlock() d'un mutex libre", pthread_mutex_unlock(&mutex), EPERM);

	{
		pthread_mutex_t m;
		for(i = 0, sum = 0; i < 200; i++) {
			m = (pthread_mutex_t)0x5A5A5A5A; /* mémoire quelconque avant pthread_mutex_init() */
			sum += pthread_mutex_init(&m, NULL) == 0 && pthread_mutex_lock(&m) == 0 && pthread_mutex_destroy(&m) == EBUSY
			    && pthread_mutex_unlock(&m) == 0 && pthread_mutex_destroy(&m) == 0;
		}
		ok("200 mutex crees, pris, rendus et detruits", sum, 200);
		ok("pthread_mutex_destroy() d'un mutex jamais utilise", (m = PTHREAD_MUTEX_INITIALIZER, pthread_mutex_destroy(&m)), 0);
	}
	{
		FILE* f = fopen("efface.txt", "wb");
		fputc('x', f);
		fclose(f);
		pthread_create(&t[0], NULL, remover, "efface.txt");
		pthread_join(t[0], &result);
		ok("remove() dans un thread", (long)result, 0);
		ok("  le fichier n'existe plus", fopen("efface.txt", "rb") == NULL, 1);
	}

	/* Un thread qui tourne encore à la fin de l'application est arrêté. */
	if(ALONE)
		pthread_create(&t[0], NULL, counts, NULL);
	return 0;
}
