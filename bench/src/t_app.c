/* Lance l'application de test des auteurs du SDK (dingoo_sdk/test/main.c), avec les bibliothèques entières. Ses
 * fonctions renvoient 0 si tout va bien. Les deux images qu'elle montre au joueur sont comparées entre elles : c'est le
 * même dessin, lu dans un sprite puis dans un fichier TGA. */
#include "bench.h"
#include <sml/graphics.h>
#include <sml/sprite.h>
#define FILE_MAX 40000
#include "fsys.h"
extern const u8 media_start[], media_end[];
extern u16* g_pGameDecodeBuf;
extern bool _memsys_init(void);
extern u8 testStringH(void), testStringsH(void), testMath(void), testSetJmp(void), testSprite(void), testTexture(void);
extern void* testArg[];
static u16 lcd[320 * 240], buffer[320 * 240];
void* _lcd_get_frame(void) { return lcd; }
void _lcd_set_frame(void) {}
static bool failed;
static void check(const char* name, bool ok) {
	out(1, name);
	out(1, ok ? " : reussi\n" : " : ECHEC\n");
	failed |= !ok;
}
int main(void) {
	u32 i, picture;
	display* d;
	g_pGameDecodeBuf = buffer;
	_app_path = "";
	_memsys_init();
	check("string.h", testStringH() == 0);
	check("strings.h", testStringsH() == 0);
	check("math.h", testMath() == 0);
	check("setjmp.h", testSetJmp() == 0);

	d = display_create_fastest();
	gfx_init(d);
	gfx_render_target_clear(0);
	check("sprite", testSprite() == 0);
	sprite_draw(testArg[0], 40, 40, 0);
	display_flip(d);
	picture = crc(lcd, sizeof lcd);

	file_size = media_end - media_start;
	for(i = 0; i < file_size; i++)
		file[i] = media_start[i];
	gfx_render_target_clear(0);
	check("texture", testTexture() == 0);
	gfx_tex_draw(40, 40, testArg[0]);
	display_flip(d);
	check("images identiques", crc(lcd, sizeof lcd) == picture);
	return failed;
}
