/* Les erreurs des applications, pour firmware.c. Comme le firmware de la console : trois fois le même saut, en 0x80000000, en 0x80000180
 * et en 0x80000200, et rien d'autre dans les 16 premiers Ko. Il mène ici à une fonction qui arrête le simulateur avec la cause de
 * l'erreur. Une application du SDK remplace les deux premiers pendant qu'elle tourne (dingoo_sdk/src/libc/crash.c) : ce fichier lit alors
 * l'écran d'erreur, lettre par lettre, et le compare à ce que l'application attendait.
 *
 * Chaque ligne du fichier muet_attendu.txt, qu'elle écrit avant de se tromper, contient un nom, une barre et un texte : ce texte doit se
 * trouver sur l'écran, et aussi dans crash.txt si l'écran dit que ce fichier est écrit. Après une étoile, il ne doit se trouver que dans
 * crash.txt ; après un tiret, que sur l'écran. Un $ à la fin du texte veut dire : et rien d'autre sur la ligne. */
#include "../../dingoo_sdk/src/libc/crash_font.inc"

#define LOW_START 0x80000000
#define LOW_END   0x80004000
#define LOW_WORD  0x10B0CA5Eu
#define LOW_STATE 0x80000400 /* seule place où l'application écrit sans qu'il y ait d'erreur */
#ifndef VECTOR               /* la troisième instruction des trois sauts : jr $26 */
#define VECTOR 0x03400008
#endif
static u32 vector[4];
static bool is_vector(u32 a) {
	a -= LOW_START;
	return a < 32 || a - 0x180 < 32 || a - 0x200 < 32;
}
static void low_begin(void (*stopped)(void)) {
	u32 a, i;
	vector[0] = 0x3C1A0000 | (((u32)stopped + 0x8000) >> 16);
	vector[1] = 0x275A0000 | ((u32)stopped & 0xFFFF);
	vector[2] = VECTOR;
	for(a = LOW_START; a < LOW_END; a += 4)
		*(u32*)a = LOW_WORD;
	for(a = LOW_START; a <= LOW_START + 0x200; a += a == LOW_START ? 0x180 : 0x80)
		for(i = 0; i < 8; i++)
			((u32*)a)[i] = i < 4 ? vector[i] : 0;
	asm volatile("mtc0 %0, $13" : : "r"(1 << 23)); /* Cause.IV : les interruptions vont en 0x80000200 */
}
/* Rend ce qui ne va pas, ou 0 */
static const char* low_problem(void) {
	u32 a, lost = 0, used = 0;
	for(a = LOW_START; a < LOW_END; a += 4) {
		u32 v = *(u32*)a;
		if(is_vector(a))
			lost += v != ((a & 31) < 16 ? vector[(a & 31) / 4] : 0);
		else
			used += v != LOW_WORD && !(a == LOW_STATE && !v);
	}
	return lost ? "les sauts du firmware pour les erreurs ne sont pas rendus" : used ? "ecriture dans les 16 premiers Ko" : 0;
}

/* ---- Texte de l'écran : 23 lignes de 52 lettres, de 6 points sur 8, tous les 10 points ---- */
#define ROWS    23
#define COLUMNS 52
static char row_text[ROWS][COLUMNS + 1];
static void read_screen(const u16* image) {
	u32 x, y, i, k;
	for(y = 0; y < ROWS; y++) {
		u32 end = 0;
		for(x = 0; x < COLUMNS; x++) {
			u8 column[5] = {0, 0, 0, 0, 0};
			const u16* at = image + (8 + 10 * y) * 320 + (x + 1) * 6;
			for(i = 0; i < 40; i++)
				if(at[i / 8 + (i & 7) * 320] == 0xFFFF)
					column[i / 8] |= 1 << (i & 7);
			for(k = 0; k < 95; k++) {
				for(i = 0; i < 5 && column[i] == _crash_font[k][i]; i++) {
				}
				if(i == 5)
					break;
			}
			row_text[y][x] = k < 95 ? ' ' + k : '?' + 128; /* pas une lettre */
			if(k)
				end = x + 1;
		}
		row_text[y][end] = 0;
	}
}
static bool begins(const char* s, const char* with, u32 n) {
	u32 i;
	for(i = 0; i < n; i++)
		if(s[i] != with[i])
			return false;
	return true;
}
static bool on_screen(const char* text, u32 n) {
	u32 x, y;
	bool end = text[n - 1] == '$';
	n -= end;
	for(y = 0; y < ROWS; y++)
		for(x = 0; x + n <= COLUMNS; x++)
			if(begins(row_text[y] + x, text, n) && (!end || !row_text[y][x + n]))
				return true;
	return false;
}
static bool in_file(const char* text, u32 n, const char* file, u32 size) {
	u32 i;
	n -= n && text[n - 1] == '$';
	for(i = 0; i + n <= size; i++)
		if(begins(file + i, text, n))
			return true;
	return false;
}
/* Les adresses de la mémoire changent avec chaque version du SDK : des X les remplacent */
static void show_row(const char* s) {
	char line[COLUMNS + 1];
	u32 i, k;
	for(i = 0; (line[i] = s[i]); i++) {
	}
	for(i = 0; line[i]; i++) {
		for(k = 0; k < 8 && ((line[i + k] >= '0' && line[i + k] <= '9') || (line[i + k] >= 'A' && line[i + k] <= 'F')); k++) {
		}
		if(k == 8) {
			if(line[i] == '8')
				for(k = 0; k < 8; k++)
					line[i + k] = 'X';
			i += 7;
		}
	}
	out(2, "    ");
	out(2, line);
	out(2, "\n");
}
static u32 length(const char* s) {
	u32 n = 0;
	while(s[n])
		n++;
	return n;
}
/* Montre l'écran, sans les registres, puis chaque texte attendu. « file » est crash.txt, ou 0. */
static void show_error(const u16* image, const char* wanted, u32 wanted_size, const char* file, u32 file_size) {
	u32 i, y, start;
	bool registers = false, answer = false, same_text = true;
	read_screen(image);
	if(!on_screen("Written.", 8))
		file = 0;
	out(2, "  ecran d'erreur :\n");
	for(y = 0; y < ROWS; y++) {
		registers |= begins(row_text[y], "at ", 3);
		if(row_text[y][0] && !registers)
			show_row(row_text[y]);
		if(file && !answer)
			same_text &= in_file(row_text[y], length(row_text[y]), file, file_size);
		if(registers && begins(row_text[y], "cause ", 6))
			registers = false, answer = true;
	}
	if(file)
		out(2, same_text ? "  crash.txt, le meme texte : ok\n" : "  crash.txt, le meme texte : FAUX\n");
	if(!wanted_size)
		out(2, "  aucune attente : FAUX\n");
	for(start = 0; start < wanted_size; start = i + 1) {
		u32 bar = 0;
		char name[64];
		for(i = start; i < wanted_size && wanted[i] != '\n'; i++) {
			if(wanted[i] == '|' && !bar)
				bar = i;
			if(!bar && i - start < 63)
				name[i - start] = wanted[i], name[i - start + 1] = 0;
		}
		if(!bar)
			continue;
		out(2, "  ");
		out(2, name);
		out(2, wanted[start] != '*' && !on_screen(wanted + bar + 1, i - bar - 1) ? " : FAUX, sur l'ecran\n"
		       : wanted[start] != '-' && (file || wanted[start] == '*') && !in_file(wanted + bar + 1, i - bar - 1, file, file_size)
		           ? " : FAUX, dans crash.txt\n" : " : ok\n");
	}
}
