/* essai_polices.app : le SDK peut-il écrire avec les polices de la console (sml/sysfont.h) ? Lit les fichiers de z:\system\font\ et
 * de a:\system\font\, sans jamais rien y écrire, compare leur contenu à celui des firmwares 1.01 à 1.20, mesure la vitesse, puis
 * montre des textes dans neuf langues et les noms des fichiers du dossier. Rapport dans essai_polices.txt. START : quitter. */
#include "rapport.h"
#include <dirent.h>
#include <dingoo/fsys.h>
#include <dingoo/locale.h>
#include <sml/sysfont.h>
#include <zlib.h>

/* Taille et CRC-32 des fichiers de ces firmwares */
static const struct {
	const char* name;
	uint32_t size, crc;
} files[] = {{"ASC_16x8.bmf", 2096, 0x697422e4}, {"ASC_20x10.bmf", 5144, 0x0a946af2}, {"BIG5_16x16.bmf", 447200, 0x6490cfb5},
    {"BIG5_20x20.bmf", 838444, 0xae4127fd}, {"cp1250_16.bmf", 4416, 0x22974ec2}, {"cp1250_20.bmf", 8000, 0x90ce5ac8},
    {"cp1251_16.bmf", 4416, 0x2fc43ed5}, {"cp1251_20.bmf", 8000, 0x537cede1}, {"cp1252_16.bmf", 4416, 0x66c00723},
    {"cp1252_20.bmf", 8000, 0x4f3a1735}, {"cp1253_16.bmf", 4416, 0x9b39bcab}, {"cp1253_20.bmf", 8000, 0x9747023d},
    {"cp1254_16.bmf", 4416, 0x5685cf6c}, {"cp1254_20.bmf", 8000, 0x589d4bbb}, {"cp1256_16.bmf", 4416, 0xa8aa4df9},
    {"cp1256_20.bmf", 8000, 0x8c1a1276}, {"cp932_16.bmf", 393886, 0x46325d57}, {"cp932_20.bmf", 718210, 0xdec966ec},
    {"cp949_16.bmf", 774208, 0x53c013c3}, {"cp949_20.bmf", 1451584, 0xc44287a3}, {"GBK_16x16.bmf", 766144, 0x577d6a00},
    {"GBK_20x20.bmf", 1436464, 0xca8cfb31}};
static const struct {
	int page;
	const char* text;
} texts[] = {
    {1252, "\311l\350ve, c\234ur, gar\347on, no\353l, \065 \200"}, /* Élève, cœur, garçon, noël, 5 € */
    {1250, "Za\277\363\263\346 g\352\234l\271 ja\237\361, p\370\355li\232 \236lu\235ou\350k\375"}, /* Zażółć gęślą jaźń, příliš žluťoučký */
    {1251, "\321\372\345\370\374 \345\371\270 \375\362\350\365 \354\377\343\352\350\365 \341\363\353\356\352"}, /* Съешь ещё этих мягких булок */
    {1253, "\312\341\353\347\354\335\361\341 \352\374\363\354\345, \356\345\363\352\345\360\334\346\371"}, /* Καλημέρα κόσμε, ξεσκεπάζω */
    {1254, "\336\375k bir g\374n, \347al\375\376kan \366\360renci"}, /* Şık bir gün, çalışkan öğrenci */
    {932, "\223\372\226{\214\352\202\314\203Q\201[\203\200\201A\202\251\202\310\201A\266\300\266\305"}, /* 日本語のゲーム、かな、ｶﾀｶﾅ */
    {949, "\307\321\261\271\276\356 \261\333\262\303 \275\303\307\350, \260\324\300\323 \270\361\267\317"}, /* 한국어 글꼴 시험, 게임 목록 */
    {936, "\274\362\314\345\326\320\316\304\243\272\323\316\317\267\301\320\261\355\243\254\263\254\274\266\315\346\274\322"}, /* 简体中文：游戏列表，超级玩家 */
    {950, "\301c\305\351\244\244\244\345\241G\271C\300\270\246C\252\355\241A\244T\260\352\272t\270q"}}; /* 繁體中文：遊戲列表，三國演義 */
#define COUNT(a) (sizeof(a) / sizeof *(a))
static uint8_t block[32768] __attribute__((aligned(32)));
static char found; /* lecteur où sont les polices */

static FSYS_FILE* open_file(char drive, const char* name) {
	char path[48];
	FSYS_FILE* f;
	snprintf(path, sizeof path, "%c:\\system\\font\\%s", drive, name);
	f = fsys_fopen(path, "rb");
	return f == (FSYS_FILE*)-1 ? NULL : f;
}
/* Lit chaque fichier en entier : contenu et durée */
static void contents(char drive) {
	uint32_t i, known = 0, others = 0, bytes = 0, time = 0;
	for(i = 0; i < COUNT(files); i++) {
		FSYS_FILE* f = open_file(drive, files[i].name);
		uint32_t sum = 0, total = 0, t;
		int n;
		if(!f)
			continue;
		doing(files[i].name);
		do {
			t = clock_us();
			n = fsys_fread(block, 1, sizeof block, f);
			time += clock_us() - t;
			if(n <= 0 || n > (int)sizeof block)
				break;
			sum = crc32(sum, block, n);
			total += n;
		} while(total < 4000000);
		fsys_fclose(f);
		if(!found)
			found = drive;
		bytes += total;
		if(total == files[i].size && sum == files[i].crc) {
			known++;
		} else {
			others++;
			say("  %c: %s : %lu octets, %08lx", drive, files[i].name, (unsigned long)total, (unsigned long)sum);
		}
	}
	say("%c:\\system\\font : %lu polices connues,", drive, (unsigned long)known);
	say("  %lu autres ; lu %lu Ko en %lu ms", (unsigned long)others, (unsigned long)(bytes / 1024), (unsigned long)(time / 1000));
}
static void speeds(void) {
	static const char latin[] = "The quick brown fox jumps over";
	static uint16_t line[320 * 16];
	char path[48];
	uint32_t t, i, n = 0;
	FSYS_FILE* f;
	sysfont* s;
	FILE* g;
	doing("vitesse");
	t = clock_us();
	for(i = 0; i < 10; i++) {
		s = sysfont_open(1252, 16);
		n += s != NULL;
		sysfont_close(s);
	}
	t = clock_us() - t;
	say("sysfont_open() : %lu us%s", (unsigned long)(t / 10), n == 10 ? "" : ", FAUX");
	if((f = open_file(found, "GBK_16x16.bmf"))) {
		for(i = n = 0, t = clock_us(); i < 200; i++) {
			n += fsys_fseek(f, 64 + i * 7919 % 23940 * 32, FSYS_SEEK_SET) >= 0;
			n += fsys_fread(block, 1, 32, f) == 32;
		}
		t = clock_us() - t;
		say("Caractere chinois jamais lu : %lu us%s", (unsigned long)(t / 200), n == 400 ? "" : ", FAUX");
		fsys_fclose(f);
	}
	if((s = sysfont_open(0, 16))) {
		say("Langue de la console : %d, page %d", get_current_language(), sysfont_page(s));
		for(i = 0, t = clock_us(); i < 200; i++)
			sysfont_draw(line, 640, 320, 16, 0, 0, s, latin, 0xFFFF);
		t = clock_us() - t;
		say("Lettre : %lu ns", (unsigned long)(t * 5 / (sizeof latin - 1)));
		sysfont_close(s);
	}
	/* Le SDK n'appelle pas ces deux fonctions dans z: : d'après le code du firmware, leur réponse y est quelconque */
	if((f = open_file(found, "cp1252_16.bmf"))) {
		say("Au debut du fichier : fsys_feof() %d, fsys_ferror() %d", fsys_feof(f), fsys_ferror(f));
		fsys_fclose(f);
	}
	snprintf(path, sizeof path, "%c:\\system\\font\\cp1252_16.bmf", found);
	g = fopen(path, "rb");
	say("fopen() et fread() : %d octets sur 4416", g ? (int)fread(block, 1, 8192, g) : -1);
	if(g)
		fclose(g);
}
/* Montre une page, et attend la réponse */
static void question(const char* what) {
	gfx_font_print(4, 230, font, "Lisible ?   A : oui     B : non");
	display_flip(screen);
	OSTimeDly(20);
	for(;;) {
		control_poll();
		if(_sys_judge_event(NULL) < 0)
			return;
		if(control_just_pressed(CONTROL_BUTTON_A) || control_just_pressed(CONTROL_BUTTON_B))
			break;
		OSTimeDly(1);
	}
	say("%s : %s", what, control_check(CONTROL_BUTTON_A).pressed ? "lisible" : "ILLISIBLE");
}
static void languages(int height, const char* what) {
	uint32_t i;
	gfx_render_target_clear(COLOR_BLACK);
	for(i = 0; i < COUNT(texts); i++) {
		sysfont* f = sysfont_open(texts[i].page, height);
		sysfont_print(4, 4 + i * (height + 4), f, texts[i].text, COLOR_WHITE);
		if(!f)
			say("  page %d, %d points : absente", texts[i].page, height);
		sysfont_close(f);
	}
	question(what);
}
/* Les noms du dossier de l'application, comme le firmware les donne, avec la police de la langue de la console */
static void names(void) {
	sysfont* f = sysfont_open(0, 16);
	DIR* d = opendir(".");
	struct dirent* e;
	int y = 2;
	gfx_render_target_clear(COLOR_BLACK);
	while(d && (e = readdir(d)) && y < 220) {
		sysfont_print(4, y, f, e->d_name, COLOR_WHITE);
		y += 17;
	}
	if(d)
		closedir(d);
	sysfont_close(f);
	question("Noms du dossier");
}
int main(int argc, char** argv) {
	if(!report_begin())
		return 1;
	say("essai_polices : les polices de la console");
	contents('z');
	contents('a');
	if(found) {
		speeds();
		languages(16, "Neuf langues, 16 points");
		languages(20, "Les memes, 20 points");
		names();
	} else {
		say("Aucune police : ecris-moi la version du firmware");
	}
	report_end();
	return 0;
}
