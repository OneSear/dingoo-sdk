/* Remplace le système de fichiers du firmware : un seul fichier, gardé en mémoire. Compte les appels. */
#include <stdio.h>
#include <string.h>
static u8 file[FILE_MAX];
static u32 file_pos, file_size, file_calls;
__attribute__((weak)) char* _app_path = ""; /* défini par entry_point.c dans une vraie application */
void* fsys_fopen(const char* a, const char* mode) {
	(void)a;
	if(mode[0] == 'w')
		file_size = 0;
	file_pos = 0;
	return (void*)4;
}
int fsys_fclose(void* f) {
	(void)f;
	file_calls++;
	return 0;
}
int fsys_feof(void* f) {
	(void)f;
	file_calls++;
	return file_pos >= file_size;
}
int fsys_fseek(void* f, long o, int w) {
	(void)f;
	file_calls++;
	file_pos = w == SEEK_SET ? o : w == SEEK_CUR ? file_pos + o : file_size + o;
	return file_pos;
}
long fsys_ftell(void* f) {
	(void)f;
	file_calls++;
	return file_pos;
}
int fsys_fread(void* p, size_t s, size_t n, void* f) {
	(void)f;
	file_calls++;
	if(s * n > file_size - file_pos)
		n = (file_size - file_pos) / s;
	if(s * n == 1)
		*(u8*)p = file[file_pos];
	else
		memcpy(p, file + file_pos, s * n);
	file_pos += s * n;
	return n;
}
int fsys_fwrite(const void* p, size_t s, size_t n, void* f) {
	(void)f;
	file_calls++;
	memcpy(file + file_pos, p, s * n);
	file_pos += s * n;
	if(file_pos > file_size)
		file_size = file_pos;
	return n;
}
int fsys_flush_cache(void* f) {
	(void)f;
	file_calls++;
	return 0;
}
int fsys_ferror(void* f) {
	(void)f;
	file_calls++;
	return 0;
}
void fsys_clearerr(void* f) { (void)f; }
/* stdio.c coupe les interruptions quand il change le tampon d'un fichier */
u32 OSCPUSaveSR(void) { return 0; }
void OSCPURestoreSR(u32 status) { (void)status; }
