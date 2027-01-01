/* Les fonctions de SDL que les autres tests n'appellent pas : attente et filtre des événements, état des touches, gamma, titre de la
 * fenêtre, flèche, textes et nombres, encodages, lecture d'entiers à toutes les adresses, et ce que la console n'a pas (manettes, CD,
 * OpenGL, bibliothèques chargées) : ces fonctions doivent le dire, sans planter. */
#include "bench.h"
#include <SDL.h>
#include <SDL_cdrom.h>
#include <SDL_loadso.h>
#include <SDL_syswm.h>
#include <math.h>
#include <string.h>

static void check(const char* what, int got, int wanted) {
	out(2, what);
	if(got == wanted) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	if(got < 0)
		out(2, "-");
	outu(2, got < 0 ? -got : got, 0);
	out(2, ", attendu ");
	if(wanted < 0)
		out(2, "-");
	outu(2, wanted < 0 ? -wanted : wanted, 0);
	out(2, ")\n");
}
static void same(const char* what, const char* got, const char* wanted) {
	out(2, what);
	if(got && !strcmp(got, wanted)) {
		out(2, " : ok\n");
		return;
	}
	out(2, " : FAUX (obtenu ");
	out(2, got ? got : "NULL");
	out(2, ")\n");
}

/* ---- Événements : le mini-firmware appuie sur quelques touches entre une et trois secondes */
static int filtered;
static int SDLCALL filter(const SDL_Event* e) {
	if(e->type == SDL_KEYUP)
		filtered++;
	return e->type != SDL_KEYUP;
}
static Uint32 SDLCALL push(Uint32 interval, void* data) {
	SDL_Event e;
	e.type = SDL_USEREVENT;
	e.user.code = 5;
	e.user.data1 = data;
	e.user.data2 = NULL;
	SDL_PushEvent(&e);
	return 0;
}
static void events(void) {
	SDL_Event e;
	u32 start;
	int n, down = 0, up = 0, wrong = 0;
	Uint8* keys;
	while(SDL_PollEvent(&e)) {
	}
	check("SDL_GetAppState()", SDL_GetAppState(), SDL_APPACTIVE | SDL_APPINPUTFOCUS | SDL_APPMOUSEFOCUS);
	SDL_AddTimer(100, push, &e);
	start = SDL_GetTicks();
	check("SDL_WaitEvent()", SDL_WaitEvent(&e), 1);
	check("  evenement", e.type == SDL_USEREVENT && e.user.code == 5 && e.user.data1 == &e, 1);
	start = SDL_GetTicks() - start;
	check("  recu entre 90 et 150 ms apres", start >= 90 && start <= 150, 1);
	SDL_AddTimer(100, push, &e);
	check("SDL_WaitEvent(NULL)", SDL_WaitEvent(NULL), 1);
	check("  l'evenement attend toujours", SDL_PollEvent(&e) && e.type == SDL_USEREVENT, 1);
	check("SDL_EventState(SDL_USEREVENT, SDL_IGNORE)", SDL_EventState(SDL_USEREVENT, SDL_IGNORE), SDL_ENABLE);
	check("SDL_EventState(SDL_USEREVENT, SDL_QUERY)", SDL_EventState(SDL_USEREVENT, SDL_QUERY), SDL_IGNORE);
	SDL_EventState(SDL_USEREVENT, SDL_ENABLE);
	for(n = 0; n < 1000; n++) {
		e.type = SDL_USEREVENT;
		e.user.code = n;
		if(SDL_PushEvent(&e) < 0)
			break;
	}
	check("file pleine : evenements gardes", n, 127);
	for(n = 0; SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_ALLEVENTS) > 0; n++)
		wrong += e.user.code != n;
	check("  relus dans l'ordre", n * 10 + wrong, 1270);

	/* Touches */
	check("SDL_GetKeyState()", (keys = SDL_GetKeyState(&n)) != NULL && n == SDLK_LAST, 1);
	SDL_SetEventFilter(filter);
	check("SDL_GetEventFilter()", SDL_GetEventFilter() == filter, 1);
	while(ALONE && SDL_GetTicks() < 3200) { /* sur la console, personne n'appuie */
		if(!SDL_PollEvent(&e)) {
			SDL_Delay(5);
			continue;
		}
		if(e.type == SDL_KEYUP)
			up++;
		if(e.type == SDL_KEYDOWN) {
			down++;
			wrong += !keys[e.key.keysym.sym];
			wrong += (e.key.keysym.sym == SDLK_LCTRL) != ((SDL_GetModState() & KMOD_LCTRL) != 0);
		}
	}
	SDL_SetEventFilter(NULL);
	check("touches appuyees recues, relachees filtrees", !ALONE || (down >= 5 && up == 0 && filtered >= 5), 1);
	check("  SDL_GetKeyState(), SDL_GetModState()", wrong, 0);
	SDL_SetModState(KMOD_LSHIFT | KMOD_NUM);
	check("SDL_SetModState()", SDL_GetModState(), KMOD_LSHIFT | KMOD_NUM);
	SDL_SetModState(KMOD_NONE);
	same("SDL_GetKeyName()", SDL_GetKeyName(SDLK_LCTRL), "left ctrl");
	same("  touche inconnue", SDL_GetKeyName((SDLKey)5000), "unknown key");
	check("SDL_EnableKeyRepeat(300, 50)", SDL_EnableKeyRepeat(300, 50), 0);
	SDL_GetKeyRepeat(&n, &down);
	check("SDL_GetKeyRepeat()", n * 1000 + down, 300050);
	check("SDL_EnableKeyRepeat(-1, 50) refuse", SDL_EnableKeyRepeat(-1, 50), -1);
	SDL_EnableKeyRepeat(0, 0);
}

/* ---- Fenêtre, flèche, gamma */
static void window(void) {
	static Uint8 data[8] = {0xFF, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0xFF}, mask[8] = {255, 255, 255, 255, 255, 255, 255, 255};
	SDL_Surface *icon = SDL_CreateRGBSurface(SDL_SWSURFACE, 32, 32, 16, 0xF800, 0x7E0, 0x1F, 0), *screen = SDL_GetVideoSurface();
	SDL_Cursor *arrow = SDL_CreateCursor(data, mask, 8, 8, 1, 2), *before = SDL_GetCursor();
	SDL_Rect r = {10, 20, 30, 40}, s;
	SDL_SysWMinfo info;
	Uint16 ramp[3][256];
	char text[20], *title, *name;
	float g[3];
	int i, x, y;
	SDL_WM_SetCaption("titre", "icone");
	SDL_WM_GetCaption(&title, &name);
	same("SDL_WM_SetCaption(), titre", title, "titre");
	same("SDL_WM_SetCaption(), icone", name, "icone");
	SDL_WM_SetCaption(title, name); /* les textes que SDL garde lui-même */
	SDL_WM_GetCaption(&title, &name);
	same("  avec le texte rendu par SDL_WM_GetCaption()", title, "titre");
	SDL_WM_SetIcon(icon, NULL);
	SDL_FreeSurface(icon);
	check("SDL_WM_IconifyWindow()", SDL_WM_IconifyWindow(), 0);
	check("SDL_WM_ToggleFullScreen()", SDL_WM_ToggleFullScreen(screen), 0);
	check("SDL_WM_GrabInput()", SDL_WM_GrabInput(SDL_GRAB_QUERY), SDL_GRAB_OFF);
	SDL_VERSION(&info.version);
	check("SDL_GetWMInfo()", SDL_GetWMInfo(&info) <= 0, 1);
	same("SDL_VideoDriverName()", SDL_VideoDriverName(text, sizeof text), "slcd");
	same("SDL_VideoDriverName(), 3 caracteres", SDL_VideoDriverName(text, 3), "sl");
	check("SDL_WasInit()", SDL_WasInit(SDL_INIT_EVERYTHING) & (SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER), SDL_INIT_VIDEO | SDL_INIT_TIMER);
	SDL_SetClipRect(screen, &r);
	SDL_GetClipRect(screen, &s);
	check("SDL_GetClipRect()", memcmp(&r, &s, sizeof r), 0);
	SDL_SetClipRect(screen, NULL);
	check("SDL_SetCursor(), SDL_GetCursor()", arrow != NULL && (SDL_SetCursor(arrow), SDL_GetCursor() == arrow), 1);
	check("SDL_ShowCursor()", SDL_ShowCursor(SDL_ENABLE) * 10 + SDL_ShowCursor(SDL_QUERY), 1);
	SDL_WarpMouse(100, 50);
	while(SDL_PollEvent(NULL))
		SDL_PeepEvents(NULL, 0, SDL_GETEVENT, 0), SDL_PollEvent(&(SDL_Event){0});
	SDL_GetMouseState(&x, &y);
	check("SDL_WarpMouse()", x * 1000 + y, 100050);
	SDL_SetCursor(before);
	SDL_FreeCursor(arrow);
	SDL_ShowCursor(SDL_DISABLE);
	/* L'écran n'a pas de réglage de couleurs : SDL calcule les tables, puis le dit */
	check("SDL_SetGamma(1.5, 1, 0.5)", SDL_SetGamma(1.5f, 1, 0.5f), -1);
	check("SDL_GetGammaRamp()", SDL_GetGammaRamp(ramp[0], ramp[1], ramp[2]), 0);
	for(i = x = 0; i < 256; i++)
		x += ramp[1][i] != (i << 8 | i);
	check("  tables d'origine", x, 0);
	check("SDL_GetGamma()", SDL_GetGamma(&g[0], &g[1], &g[2]), 0);
	check("  valeurs, a 5 % pres", fabs(g[1] - 1) < 0.05, 1);
	check("SDL_SetGammaRamp()", SDL_SetGammaRamp(ramp[0], ramp[1], ramp[2]), -1);
}

/* ---- Ce que la console n'a pas */
static void absent(void) {
	int value;
	check("SDL_NumJoysticks()", SDL_NumJoysticks(), 0);
	check("SDL_JoystickOpen(0)", SDL_JoystickOpen(0) == NULL, 1);
	check("SDL_JoystickName(0)", SDL_JoystickName(0) == NULL, 1);
	check("SDL_JoystickOpened(0)", SDL_JoystickOpened(0), 0);
	check("fonctions sur une manette NULL", SDL_JoystickNumAxes(NULL) + SDL_JoystickNumButtons(NULL) + SDL_JoystickNumHats(NULL)
	      + SDL_JoystickNumBalls(NULL) + SDL_JoystickIndex(NULL) + SDL_JoystickGetAxis(NULL, 0) + SDL_JoystickGetButton(NULL, 0)
	      + SDL_JoystickGetHat(NULL, 0) + SDL_JoystickGetBall(NULL, 0, &value, &value), -6);
	SDL_JoystickUpdate();
	SDL_JoystickClose(NULL);
	check("SDL_JoystickEventState(SDL_ENABLE)", SDL_JoystickEventState(SDL_ENABLE), SDL_ENABLE);
	check("SDL_CDNumDrives()", SDL_CDNumDrives(), 0);
	check("SDL_CDOpen(0)", SDL_CDOpen(0) == NULL && SDL_CDName(0) == NULL, 1);
	check("SDL_CDPlay(NULL), SDL_CDStatus(NULL)", SDL_CDPlay(NULL, 0, 1) == -1 && SDL_CDStatus(NULL) == CD_ERROR && SDL_CDStop(NULL) == -1
	      && SDL_CDPause(NULL) == -1 && SDL_CDResume(NULL) == -1 && SDL_CDEject(NULL) == -1 && SDL_CDPlayTracks(NULL, 0, 0, 1, 0) == -1, 1);
	SDL_CDClose(NULL);
	check("SDL_LoadObject()", SDL_LoadObject("rien.dll") == NULL && SDL_LoadFunction(NULL, "rien") == NULL, 1);
	SDL_UnloadObject(NULL);
	check("SDL_GL_LoadLibrary()", SDL_GL_LoadLibrary(NULL), -1);
	check("SDL_GL_GetProcAddress()", SDL_GL_GetProcAddress("rien") == NULL, 1);
	check("SDL_GL_SetAttribute(), SDL_GL_GetAttribute()", SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) * 10 + SDL_GL_GetAttribute(SDL_GL_RED_SIZE, &value), -1);
	SDL_GL_SwapBuffers();
	check("SDL_SetVideoMode(SDL_OPENGL)", SDL_SetVideoMode(320, 240, 16, SDL_OPENGL) == NULL, 1);
	check("SDL_CreateThread()", SDL_CreateThread(NULL, NULL) == NULL, 1);
	SDL_WaitThread(NULL, &value);
	SDL_KillThread(NULL);
	check("SDL_ThreadID()", SDL_ThreadID(), 0);
}

/* ---- Textes et nombres */
static void texts(void) {
	static const struct {
		const char *text, *format;
		int count;
		u32 sum;
	} cases[] = {
#define CASE(text, format, count, sum) {text, format, count, sum},
#include "../libc_textes/lectures.h"
	};
	static double places[5][4];
	char t[70], *p;
	int i, n, bad = 0;
	double d;
	check("SDL_strlcpy()", SDL_strlcpy(t, "abcdef", 4) == 6 && !strcmp(t, "abc"), 1);
	check("SDL_strlcat()", SDL_strlcat(t, "xyz", 6) == 6 && !strcmp(t, "abcxy"), 1);
	check("  sans place", SDL_strlcat(t, "xyz", 3) == 8 && !strcmp(t, "abcxy"), 1);
	same("SDL_strupr()", SDL_strupr(t), "ABCXY");
	same("SDL_strlwr()", SDL_strlwr(t), "abcxy");
	same("SDL_strrev()", SDL_strrev(t), "yxcba");
	same("SDL_ltoa(-2147483648)", SDL_ltoa(-2147483647L - 1, t, 10), "-2147483648");
	same("SDL_ltoa(0)", SDL_ltoa(0, t, 10), "0");
	same("SDL_ultoa(4294967295, 16)", SDL_ultoa(4294967295UL, t, 16), "FFFFFFFF");
	same("SDL_ultoa(10, 2)", SDL_ultoa(10, t, 2), "1010");
	same("SDL_lltoa()", SDL_lltoa(-1234567890123456789LL, t, 10), "-1234567890123456789");
	same("SDL_ulltoa()", SDL_ulltoa(18446744073709551615ULL, t, 10), "18446744073709551615");
	check("SDL_strtoll()", SDL_strtoll(" -1234567890123 reste", &p, 10) == -1234567890123LL && !strcmp(p, " reste"), 1);
	check("SDL_strtoull(16)", SDL_strtoull("0xFEDCBA9876543210", &p, 16) == 0xFEDCBA9876543210ULL && !*p, 1);
	d = SDL_strtod("-12.75e1x", &p);
	check("SDL_strtod()", d == -127.5 && *p == 'x', 1);
	for(i = 0; i < (int)(sizeof cases / sizeof *cases); i++) {
		u32 s = 0;
		memset(places, 0xAA, sizeof places);
		n = SDL_sscanf(cases[i].text, cases[i].format, places[0], places[1], places[2], places[3], places[4]);
		s = crc(places, sizeof places);
		bad += n != cases[i].count || s != cases[i].sum;
	}
	check("SDL_sscanf(), 47 lectures, nombre de fausses", bad, 0);
	check("SDL_putenv()", SDL_putenv("UN=1") + SDL_putenv("DEUX=deux") + SDL_putenv("UN=3"), 0);
	same("SDL_getenv()", SDL_getenv("UN"), "3");
	check("SDL_getenv(), absent", SDL_getenv("U") == NULL && SDL_getenv("TROIS") == NULL, 1);

	p = SDL_iconv_string("UTF-16LE", "UTF-8", "h\xC3\xA9\xE2\x82\xAC!", 8);
	check("SDL_iconv_string(), UTF-8 vers UTF-16LE", p && !memcmp(p, "h\0\xE9\0\xAC\x20!\0\0", 10), 1);
	SDL_free(p);
	p = SDL_iconv_string("UTF-8", "LATIN1", "h\xE9", 3);
	check("SDL_iconv_string(), nom inconnu", p == NULL, 1);
	p = SDL_iconv_string("UTF-8", "ISO-8859-1", "h\xE9!", 4);
	same("SDL_iconv_string(), ISO-8859-1 vers UTF-8", p, "h\xC3\xA9!");
	SDL_free(p);
	p = SDL_iconv_string("ASCII", "UTF-8", "h\xC3\xA9!", 5);
	same("SDL_iconv_string(), UTF-8 vers ASCII", p, "h?!");
	SDL_free(p);
	p = SDL_iconv_string("UCS-4", "UTF-8", "\xF0\x9F\x98\x80\xD0\xAF\xE0\xB8\x81\xC3\xBF", 12);
	check("SDL_iconv_string(), UTF-8 vers UCS-4 : emoji, russe, thai", p && ((u32*)p)[0] == 0x1F600 && ((u32*)p)[1] == 0x42F && ((u32*)p)[2] == 0xE01 && ((u32*)p)[3] == 0xFF, 1);
	SDL_free(p);
	p = SDL_iconv_string("UCS-2", "UTF-8", "\xC1\x81\xE0\x81\x81\xF0\x80\x81\x81" "a", 11);
	check("  codes plus longs qu'il ne faut", p && ((u16*)p)[0] == 0xFFFD && ((u16*)p)[1] == 0xFFFD && ((u16*)p)[2] == 0xFFFD && ((u16*)p)[3] == 'a', 1);
	SDL_free(p);
	p = SDL_iconv_string("UTF-8", "UCS-2", "?A\0\x16\x04\0\0" + 1, 6); /* à une adresse quelconque */
	same("SDL_iconv_string(), UCS-2 vers UTF-8", p, "A\xD0\x96");
	SDL_free(p);
}

/* ---- Entiers lus et écrits à toutes les adresses */
static void integers(void) {
	static u8 room[64] __attribute__((aligned(8)));
	SDL_RWops* f;
	int k, bad = 0;
	for(k = 0; k < 8; k++) {
		f = SDL_RWFromMem(room + k, 40);
		bad += !SDL_WriteLE16(f, 0x1234) + !SDL_WriteBE16(f, 0x1234) + !SDL_WriteLE32(f, 0x12345678) + !SDL_WriteBE32(f, 0x12345678)
		       + !SDL_WriteLE64(f, 0x123456789ABCDEF0ULL) + !SDL_WriteBE64(f, 0x123456789ABCDEF0ULL);
		SDL_RWseek(f, 0, RW_SEEK_SET);
		bad += SDL_ReadBE16(f) != 0x3412 || SDL_ReadLE16(f) != 0x3412 || SDL_ReadBE32(f) != 0x78563412 || SDL_ReadLE32(f) != 0x78563412
		       || SDL_ReadBE64(f) != 0xF0DEBC9A78563412ULL || SDL_ReadLE64(f) != 0xF0DEBC9A78563412ULL;
		SDL_RWclose(f);
		f = SDL_RWFromConstMem(room + k, 5);
		bad += SDL_WriteLE16(f, 1) != -1; /* pas d'écriture */
		SDL_ReadLE32(f);
		SDL_ReadLE32(f); /* un seul octet : lecture incomplète, sans dépasser */
		bad += SDL_RWtell(f) != 5;
		SDL_RWclose(f);
	}
	check("SDL_ReadLE64(), SDL_WriteBE32()..., 8 adresses", bad, 0);
}

int main(int argc, char** argv) {
	const SDL_version* v = SDL_Linked_Version();
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_JOYSTICK | SDL_INIT_CDROM);
	check("SDL_Linked_Version()", v->major * 10000 + v->minor * 100 + v->patch, SDL_COMPILEDVERSION / 1000 * 10000 + SDL_COMPILEDVERSION / 100 % 10 * 100 + SDL_COMPILEDVERSION % 100);
	SDL_SetVideoMode(320, 240, 16, SDL_SWSURFACE);
	window();
	texts();
	integers();
	events();
	absent();
	SDL_Error(SDL_ENOMEM);
	same("SDL_Error(SDL_ENOMEM)", SDL_GetError(), "Out of memory");
	SDL_ClearError();
	same("SDL_ClearError()", SDL_GetError(), "");
	SDL_Quit();
	check("SDL_WasInit() apres SDL_Quit()", SDL_WasInit(SDL_INIT_EVERYTHING), 0);
	return 0;
}
