/* fprintf() et vfprintf() : longueur renvoyée et contenu du fichier, autour des tailles de buffer de l'ancienne et de la
 * nouvelle version (partie 6.1). */
#include "bench.h"
#define FILE_MAX 8200
#include "fsys.h"
#include <stdarg.h>
extern int _fprintf(FILE*, const char*, ...);
extern int vfprintf(FILE*, const char*, va_list);
int isdigit(int c) { return c >= '0' && c <= '9'; }

static int by_vfprintf(FILE* f, const char* format, ...) {
	int length;
	va_list list;
	va_start(list, format);
	length = vfprintf(f, format, list);
	va_end(list);
	return length;
}
static void test(const char* name, int (*print)(FILE*, const char*, ...)) {
	static const u32 lengths[] = {0, 1, 40, 254, 255, 256, 257, 4094, 4095, 4096, 4097, 8000};
	static char text[8001];
	u32 i, k, bad_length = 0, bad_file = 0;
	for(k = 0; k < 12; k++) {
		FILE* f = fopen("/texte.txt", "w");
		for(i = 0; i < lengths[k]; i++)
			text[i] = 'a' + rnd() % 26;
		text[i] = 0;
		bad_length += (u32)print(f, "%s", text) != lengths[k];
		fclose(f);
		bad_file += file_size != lengths[k] || memcmp(file, text, lengths[k]) != 0;
	}
	out(1, name);
	outu(1, bad_length, 0);
	out(1, " longueurs renvoyees fausses, ");
	outu(1, bad_file, 0);
	out(1, " fichiers faux\n");
}
int main(void) {
	test("fprintf(),  12 textes de 0 a 8000 caracteres : ", _fprintf);
	test("vfprintf(), 12 textes de 0 a 8000 caracteres : ", by_vfprintf);
	return 0;
}
