/* Mémoire, sémaphore, tâche ou fichier refusé, un à la fois : fichiers, dossiers, textes, threads, zlib et libpng. */
#include "pannes.h"
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <setjmp.h>
#include <sys/mman.h>
#include <zlib/zlib.h>
#include <png/png.h>

static char texte[3000];
static u8 tampon[6000], retour[6000];

static int fichiers(void) {
	FILE *f, *g = NULL;
	int bon = 0, lus, taille;
	if((f = fopen("muet.txt", "w"))) {
		bon = fwrite(texte, 1, sizeof(texte), f) == sizeof(texte);
		bon &= !fclose(f);
	}
	if((f = fopen("muet.txt", "r")))
		g = freopen("muet.txt", "r", f); /* ferme f, même quand il échoue */
	if(g) {
		lus = fread(retour, 1, sizeof(retour), g); /* plus que le fichier : seul ferror() dit s'il en manque */
		bon &= !ferror(g) && !fseek(g, 0, SEEK_END);
		taille = ftell(g);
		charge(retour, lus);
		charge(&taille, sizeof(taille));
		fclose(g);
	} else
		bon = 0;
	remove("muet.txt");
	return bon;
}
static int fichier_en_memoire(void) {
	char b[100];
	FILE* f = fmemopen(NULL, 100, "w+");
	int bon = 0;
	if(f) {
		bon = fprintf(f, "%d %s", 1234, "abcd") == 9;
		rewind(f);
		bon &= fgets(b, 100, f) && !strcmp(b, "1234 abcd");
		fclose(f);
	}
	if((f = fmemopen(texte, 100, "r"))) {
		bon &= fgetc(f) == (u8)texte[0];
		fclose(f);
		return bon;
	}
	return 0;
}
static int textes(void) {
	char *a = NULL, *b = strdup(texte), *c = realpath("..", NULL);
	int n = asprintf(&a, "%s, %d", texte, 5), bon = n == strlen(texte) + 3 && b && !strcmp(b, texte) && c;
	if(n >= 0)
		free(a);
	free(b);
	free(c);
	return bon;
}
static int dossier(void) {
	DIR* d = opendir(".");
	int n = 0;
	if(!d)
		return 0;
	while(readdir(d))
		n++;
	return !closedir(d) && n;
}
static int projection(void) {
	int f = open("t.mp3", O_RDONLY), bon = 0;
	void* p;
	if(f >= 0) {
		p = mmap(NULL, 33017, PROT_READ, MAP_PRIVATE, f, 0);
		close(f);
		if(p != MAP_FAILED) {
			charge(p, 33017);
			bon = 1;
			munmap(p, 33017);
		}
	}
	p = mmap(NULL, 10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	return p != MAP_FAILED && !munmap(p, 10000) && bon;
}

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int total;
static void* thread(void* n) {
	if(!pthread_mutex_lock(&mutex)) {
		total += (long)n;
		pthread_mutex_unlock(&mutex);
	}
	return n;
}
static int threads(void) {
	pthread_t t[3];
	int i, crees = 0;
	total = 0;
	for(i = 0; i < 3; i++)
		crees += !pthread_create(&t[crees], NULL, thread, (void*)(long)(i + 1));
	for(i = 0; i < crees; i++)
		pthread_join(t[i], NULL);
	pthread_mutex_destroy(&mutex); /* le prochain verrou refait son sémaphore */
	return crees == 3 && total == 6;
}

static int compression(void) {
	uLongf n = sizeof(tampon), m = sizeof(retour);
	return compress(tampon, &n, (Bytef*)texte, sizeof(texte)) == Z_OK && uncompress(retour, &m, tampon, n) == Z_OK &&
	       m == sizeof(texte) && !memcmp(retour, texte, m);
}
static int fichier_gz(void) {
	gzFile f = gzopen("muet.gz", "wb");
	int bon = 0;
	if(f) {
		bon = gzwrite(f, texte, sizeof(texte)) == sizeof(texte);
		bon &= gzclose(f) == Z_OK;
	}
	if((f = gzopen("muet.gz", "rb"))) {
		bon &= gzread(f, retour, sizeof(texte)) == sizeof(texte) && !memcmp(texte, retour, sizeof(texte));
		gzclose(f);
	} else
		bon = 0;
	remove("muet.gz");
	return bon;
}

static u32 png_taille, png_lu;
static void png_met(png_structp p, png_bytep d, png_size_t n) {
	memcpy(tampon + png_taille, d, n);
	png_taille += n;
}
static void png_vide(png_structp p) {}
static void png_prend(png_structp p, png_bytep d, png_size_t n) {
	memcpy(d, tampon + png_lu, n);
	png_lu += n;
}
static void png_muet(png_structp p, png_const_charp s) {}
static void png_echec(png_structp p, png_const_charp s) { longjmp(png_jmpbuf(p), 1); }
static int images_png(void) {
	png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, png_echec, png_muet);
	png_infop i = p ? png_create_info_struct(p) : NULL;
	png_bytep lignes[20];
	static u8 image[20][60];
	volatile int bon = 0;
	int y;
	for(y = 0; y < 20; y++) {
		lignes[y] = image[y];
		memcpy(image[y], texte + y * 50, 60);
	}
	png_taille = png_lu = 0;
	if(i && !setjmp(png_jmpbuf(p))) {
		png_set_write_fn(p, NULL, png_met, png_vide);
		png_set_IHDR(p, i, 20, 20, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_ADAM7, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
		png_write_info(p, i);
		png_write_image(p, lignes);
		png_write_end(p, i);
		bon = 1;
	}
	png_destroy_write_struct(&p, &i);
	if(!bon)
		return 0;
	bon = 0;
	p = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, png_echec, png_muet);
	i = p ? png_create_info_struct(p) : NULL;
	if(i && !setjmp(png_jmpbuf(p))) {
		png_set_read_fn(p, NULL, png_prend);
		png_read_png(p, i, PNG_TRANSFORM_EXPAND | PNG_TRANSFORM_BGR, NULL);
		bon = png_get_rows(p, i)[3][0] == (u8)texte[3 * 50 + 2];
	}
	png_destroy_read_struct(&p, &i, NULL);
	return bon;
}

int main(int argc, char** argv) {
	int i;
	for(i = 0; i < sizeof(texte) - 1; i++)
		texte[i] = 'a' + rnd() % 20;
	pannes("fichiers", fichiers, 1);
	pannes("fichiers en memoire", fichier_en_memoire, 1);
	pannes("textes", textes, 1);
	pannes("dossier", dossier, 1);
	pannes("projection", projection, 1);
	pannes("threads", threads, 1);
	pannes("compression", compression, 1);
	pannes("fichier compresse", fichier_gz, 1);
	pannes("images PNG", images_png, 1);
	return 0;
}
