/* SDL_strlcpy() et SDL_strlcat() dans un programme en C++ */
#include <SDL.h>
#include <string.h>

extern "C" const char* test_cplusplus(void) {
#ifdef HAVE_STRLCPY /* SDL les remplace par strlcpy() et strlcat(), que string.h ne connaît pas : erreur de compilation */
	return "FAUX (obtenu : fonctions sans prototype, attendu : celles de SDL)\n";
#else
	char text[8];
	SDL_strlcpy(text, "abcd", sizeof text);
	SDL_strlcat(text, "efghij", sizeof text);
	return strcmp(text, "abcdefg") ? "FAUX (texte)\n" : "ok\n";
#endif
}
