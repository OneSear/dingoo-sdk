/* Remplace dingoo_sdk/src/libc/mxu.c dans les programmes qui tournent sans firmware : c'est le simulateur qui dit si les boucles
 * écrites pour le MXU peuvent servir. QEMU ne connaît pas cet appel : la réponse y est non, et le SDK fait alors le même calcul
 * avec ses boucles ordinaires. */
#include "bench.h"
bool mxu_usable(void) { return sc(9015, 0, 0, 0) == 1; }
