#ifndef __sml_sprite_h__
#define __sml_sprite_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <sml/graphics.h>

typedef struct {
	uint16_t   width, height;
	uint16_t   frame_count;
	uint16_t** frame_data;
} sprite;

extern sprite* sprite_create(uint16_t inWidth, uint16_t inHeight);
extern void    sprite_delete(sprite* inSprite);

// Both give the sprite, which may have moved, or NULL if the memory is full: the former one then remains valid. inBitmap is an
// ordinary image, which is copied. inData is a frame already in the format of the sprites, as sprite_save() writes them. It must
// come from malloc(): sprite_delete() frees it.
extern sprite* sprite_frame_add(sprite* inSprite, uint16_t* inData);
extern sprite* sprite_frame_add_bitmap(sprite* inSprite, uint16_t* inBitmap, gfx_color inKey);

extern sprite* sprite_load(const char* inPath);
extern sprite* sprite_load_from_buffer(uint8_t* buffer, size_t size);
extern bool    sprite_save(sprite* inSprite, const char* inPath);
extern sprite* sprite_load_from_tga(const char* inPath, gfx_color inKey);
extern sprite* sprite_load_from_tga_buffer(uint8_t* tgaFileData, size_t bufferSize, gfx_color inKey);

extern void    sprite_draw(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame);

// These work like gfx_tex_draw_flip(), gfx_tex_draw_scaled() and gfx_tex_draw_alpha().
extern void    sprite_draw_flip(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame, uint8_t inFlip);
extern void    sprite_draw_scaled(sprite* inSprite, int16_t inX, int16_t inY, int16_t inWidth, int16_t inHeight, uint16_t inFrame);
extern void    sprite_draw_alpha(sprite* inSprite, int16_t inX, int16_t inY, uint16_t inFrame, uint8_t inAlpha);

#ifdef __cplusplus
}
#endif

#endif
