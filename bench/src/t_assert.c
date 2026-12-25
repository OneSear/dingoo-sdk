/* assert() dans une application : l'édition de liens échoue si NDEBUG n'est pas défini (partie 6.1). */
#include <assert.h>
/* ce que le firmware fournit d'habitude */
void abort(void) {}
void* _malloc(unsigned n) { return 0; }
int tolower(int c) { return c; }
int main(int argc, char** argv) {
	assert(argc == 1);
	return 0;
}
