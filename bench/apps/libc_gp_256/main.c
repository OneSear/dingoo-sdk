/* Le même essai que libc_gp, avec -G256 : les variables de 256 octets ou moins passent par gp. L'éditeur de liens doit alors
 * recevoir « -G 256 » lui aussi : sans cela, il laisse loin des autres celles qui n'ont pas de valeur de départ, et s'arrête. */
#define COMMON_VARIABLES
#include "../libc_gp/main.c"
