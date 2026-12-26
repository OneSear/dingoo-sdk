/* exit() dans un constructeur, puis dans une fonction atexit() : l'application se termine sans passer par main(), et la fonction
 * n'est appelée qu'une fois. */
#include <stdlib.h>
extern "C" void text(const char* s);

static int calls;
static void end() {
	text(++calls == 1 ? "fonction atexit() appelee : ok\n" : "fonction atexit() appelee encore : FAUX\n");
	if(calls < 5)
		exit(2);
}

struct object {
	object() {
		atexit(end);
		text("exit() dans un constructeur : ok\n");
		exit(1);
		text("exit() est revenue : FAUX\n");
	}
};
static object o;

int main() {
	text("main() lancee apres exit() : FAUX\n");
	return 0;
}
