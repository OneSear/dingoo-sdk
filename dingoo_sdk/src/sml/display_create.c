#include <sml/display.h>
#include <sml/scale.h>

// This address brings scale.c into the programs that call display_create(): display.c uses it when it is there. Nothing reads the
// address, and the linker throws it away. See display.h.
extern __typeof__(scale_begin)* const _display_scale;
__typeof__(scale_begin)* const _display_scale = scale_begin;

display* (display_create)(uint16_t inWidth, uint16_t inHeight, uint16_t inStride, uint32_t inFlags, void* inBuffer, void* inPalette) {
	return _display_create_plain(inWidth, inHeight, inStride, inFlags, inBuffer, inPalette);
}
