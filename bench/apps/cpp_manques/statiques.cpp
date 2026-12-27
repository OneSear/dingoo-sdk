/* Compilé avec -fuse-cxa-atexit et sans -fno-threadsafe-statics, comme le fait d'office un g++ récent : c'est alors le
 * compilateur qui appelle __cxa_atexit() avec __dso_handle, pour chaque objet construit, et __cxa_guard_acquire() et
 * __cxa_guard_release() autour de la construction d'une variable locale. */
#include "etapes.h"

static object a(" a");
static object b(" b");

/* Construit au premier appel seulement */
object& local() {
	static object built(" de la variable locale");
	return built;
}
