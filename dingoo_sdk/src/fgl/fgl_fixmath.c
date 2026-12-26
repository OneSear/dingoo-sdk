// The functions of SML (see ../sml/fixmath.c), under other names: FGL can be used without SML.

#define uint32_log2       fgl_uint32_log2

#define fix16_pi          fgl_fix16_pi
#define fix16_e           fgl_fix16_e
#define fix16_one         fgl_fix16_one

#define fix16_to_dbl      fgl_fix16_to_dbl
#define fix16_from_dbl    fgl_fix16_from_dbl
#define fix16_to_float    fgl_fix16_to_float
#define fix16_from_float  fgl_fix16_from_float
#define fix16_to_int      fgl_fix16_to_int
#define fix16_from_int    fgl_fix16_from_int

#define fix16_sadd        fgl_fix16_sadd
#define fix16_mul         fgl_fix16_mul
#define fix16_smul        fgl_fix16_smul
#define fix16_div         fgl_fix16_div
#define fix16_sdiv        fgl_fix16_sdiv

#define fix16_sin         fgl_fix16_sin
#define fix16_cos         fgl_fix16_cos
#define fix16_tan         fgl_fix16_tan
#define fix16_asin        fgl_fix16_asin
#define fix16_acos        fgl_fix16_acos
#define fix16_atan        fgl_fix16_atan
#define fix16_atan2       fgl_fix16_atan2
#define fix16_sqrt        fgl_fix16_sqrt
#define fix16_lerp16      fgl_fix16_lerp16

#define fract32_create    fgl_fract32_create
#define fract32_invert    fgl_fract32_invert
#define fract32_usmul     fgl_fract32_usmul
#define fract32_smul      fgl_fract32_smul

#include "../sml/fixmath.c"
