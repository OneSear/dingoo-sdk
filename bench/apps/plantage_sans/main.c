/* L'option APP_WITHOUT_ERROR_SCREEN : rien de l'écran d'erreur dans l'application, et les sauts du firmware restent en place */
#define APP_WITHOUT_ERROR_SCREEN
#include <dingoo/entry.h>
#include "sauts.h"

extern void _crash_first(void) __attribute__((weak));

int main(void) {
	out(2, jumps());
	out(2, _crash_first ? "  ecran d'erreur : FAUX, il est dans l'application\n" : "  ecran d'erreur absent\n");
	return 0;
}
