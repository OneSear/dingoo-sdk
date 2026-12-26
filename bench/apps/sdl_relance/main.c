/* SDL_Quit() puis SDL_Init() après avoir affiché une image plus petite que l'écran : la seconde session doit marcher comme la
 * première. Elle attendait sans fin une copie DMA déjà terminée. Il faut l'option -l de mipsim. */
#include "bench.h"
#include <SDL.h>
#include <dingoo/jz4740.h>

int main(int argc, char** argv) {
	int session, i;
	SDL_Surface* s;
	if(!(REG_LCD_CFG & LCD_CFG_LCDPIN_MASK))
		out(2, "ecran eteint : lancer mipsim avec l'option -l\n");
	for(session = 0; session < 2; session++) {
		out(2, session ? "seconde session, 3 images : " : "premiere session, 3 images : ");
		SDL_Init(SDL_INIT_VIDEO);
		s = SDL_SetVideoMode(320, 200, 16, SDL_DOUBLEBUF);
		for(i = 0; i < 3; i++) {
			SDL_FillRect(s, NULL, 0xFFFF);
			SDL_Flip(s);
		}
		SDL_Quit();
		out(2, "ok\n");
	}
	return 0;
}
