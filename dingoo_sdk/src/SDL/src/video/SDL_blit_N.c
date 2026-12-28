/*
    SDL - Simple DirectMedia Layer
    Copyright (C) 1997-2009 Sam Lantinga

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Lesser General Public
    License as published by the Free Software Foundation; either
    version 2.1 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Lesser General Public License for more details.

    You should have received a copy of the GNU Lesser General Public
    License along with this library; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA

    Sam Lantinga
    slouken@libsdl.org
*/
#include "SDL_config.h"

#include "SDL_video.h"
#include "SDL_endian.h"
#include "SDL_cpuinfo.h"
#include "SDL_blit.h"
#include <dingoo/mxu.h>

/* Functions to blit from N-bit surfaces to other surfaces */

#if SDL_ALTIVEC_BLITTERS
#if __MWERKS__
#pragma altivec_model on
#endif
#ifdef HAVE_ALTIVEC_H
#include <altivec.h>
#endif
#define assert(X)
#ifdef __MACOSX__
#include <sys/sysctl.h>
static size_t GetL3CacheSize( void )
{
    const char key[] = "hw.l3cachesize";
    u_int64_t result = 0;
    size_t typeSize = sizeof( result );


    int err = sysctlbyname( key, &result, &typeSize, NULL, 0 );
    if( 0 != err ) return 0;

    return result;
}
#else
static size_t GetL3CacheSize( void )
{
    /* XXX: Just guess G4 */
    return 2097152;
}
#endif /* __MACOSX__ */

#if (defined(__MACOSX__) && (__GNUC__ < 4))
    #define VECUINT8_LITERAL(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p) \
        (vector unsigned char) ( a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p )
    #define VECUINT16_LITERAL(a,b,c,d,e,f,g,h) \
        (vector unsigned short) ( a,b,c,d,e,f,g,h )
#else
    #define VECUINT8_LITERAL(a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p) \
        (vector unsigned char) { a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p }
    #define VECUINT16_LITERAL(a,b,c,d,e,f,g,h) \
        (vector unsigned short) { a,b,c,d,e,f,g,h }
#endif

#define UNALIGNED_PTR(x) (((size_t) x) & 0x0000000F)
#define VSWIZZLE32(a,b,c,d) (vector unsigned char) \
                               ( 0x00+a, 0x00+b, 0x00+c, 0x00+d, \
                                 0x04+a, 0x04+b, 0x04+c, 0x04+d, \
                                 0x08+a, 0x08+b, 0x08+c, 0x08+d, \
                                 0x0C+a, 0x0C+b, 0x0C+c, 0x0C+d )

#define MAKE8888(dstfmt, r, g, b, a)  \
    ( ((r<<dstfmt->Rshift)&dstfmt->Rmask) | \
      ((g<<dstfmt->Gshift)&dstfmt->Gmask) | \
      ((b<<dstfmt->Bshift)&dstfmt->Bmask) | \
      ((a<<dstfmt->Ashift)&dstfmt->Amask) )

/*
 * Data Stream Touch...Altivec cache prefetching.
 *
 *  Don't use this on a G5...however, the speed boost is very significant
 *   on a G4.
 */
#define DST_CHAN_SRC 1
#define DST_CHAN_DEST 2

/* macro to set DST control word value... */
#define DST_CTRL(size, count, stride) \
    (((size) << 24) | ((count) << 16) | (stride))

#define VEC_ALIGNER(src) ((UNALIGNED_PTR(src)) \
    ? vec_lvsl(0, src) \
    : vec_add(vec_lvsl(8, src), vec_splat_u8(8)))

/* Calculate the permute vector used for 32->32 swizzling */
static vector unsigned char calc_swizzle32(const SDL_PixelFormat *srcfmt,
                                  const SDL_PixelFormat *dstfmt)
{
    /*
    * We have to assume that the bits that aren't used by other
     *  colors is alpha, and it's one complete byte, since some formats
     *  leave alpha with a zero mask, but we should still swizzle the bits.
     */
    /* ARGB */
    const static struct SDL_PixelFormat default_pixel_format = {
        NULL, 0, 0,
        0, 0, 0, 0,
        16, 8, 0, 24,
        0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000,
        0, 0};
    if (!srcfmt) {
        srcfmt = &default_pixel_format;
    }
    if (!dstfmt) {
        dstfmt = &default_pixel_format;
    }
    const vector unsigned char plus = VECUINT8_LITERAL(
                                      0x00, 0x00, 0x00, 0x00,
                                      0x04, 0x04, 0x04, 0x04,
                                      0x08, 0x08, 0x08, 0x08,
                                      0x0C, 0x0C, 0x0C, 0x0C );
    vector unsigned char vswiz;
    vector unsigned int srcvec;
#define RESHIFT(X) (3 - ((X) >> 3))
    Uint32 rmask = RESHIFT(srcfmt->Rshift) << (dstfmt->Rshift);
    Uint32 gmask = RESHIFT(srcfmt->Gshift) << (dstfmt->Gshift);
    Uint32 bmask = RESHIFT(srcfmt->Bshift) << (dstfmt->Bshift);
    Uint32 amask;
    /* Use zero for alpha if either surface doesn't have alpha */
    if (dstfmt->Amask) {
        amask = ((srcfmt->Amask) ? RESHIFT(srcfmt->Ashift) : 0x10) << (dstfmt->Ashift);
    } else {    
        amask = 0x10101010 & ((dstfmt->Rmask | dstfmt->Gmask | dstfmt->Bmask) ^ 0xFFFFFFFF);
    }           
#undef RESHIFT  
    ((unsigned int *)(char*)&srcvec)[0] = (rmask | gmask | bmask | amask);
    vswiz = vec_add(plus, (vector unsigned char)vec_splat(srcvec, 0));
    return(vswiz);
}

static void BlitBGR32to565(SDL_BlitInfo *info);
static void Blit_RGB888_RGB565Altivec(SDL_BlitInfo *info) {
    int height = info->d_height;
    Uint8 *src = (Uint8 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint8 *dst = (Uint8 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    vector unsigned char valpha = vec_splat_u8(0);
    vector unsigned char vpermute = calc_swizzle32(srcfmt, NULL);
    vector unsigned char vgmerge = VECUINT8_LITERAL(
        0x00, 0x02, 0x00, 0x06,
        0x00, 0x0a, 0x00, 0x0e,
        0x00, 0x12, 0x00, 0x16,
        0x00, 0x1a, 0x00, 0x1e);
    vector unsigned short v1 = vec_splat_u16(1);
    vector unsigned short v3 = vec_splat_u16(3);
    vector unsigned short v3f = VECUINT16_LITERAL(
        0x003f, 0x003f, 0x003f, 0x003f,
        0x003f, 0x003f, 0x003f, 0x003f);
    vector unsigned short vfc = VECUINT16_LITERAL(
        0x00fc, 0x00fc, 0x00fc, 0x00fc,
        0x00fc, 0x00fc, 0x00fc, 0x00fc);
    vector unsigned short vf800 = (vector unsigned short)vec_splat_u8(-7);
    vf800 = vec_sl(vf800, vec_splat_u16(8));

    while (height--) {
        vector unsigned char valigner;
        vector unsigned char voverflow;
        vector unsigned char vsrc;

        int width = info->d_width;
        int extrawidth;

        /* do scalar until we can align... */
#define ONE_PIXEL_BLEND(condition, widthvar) \
        while (condition) { \
            Uint32 Pixel; \
            unsigned sR, sG, sB, sA; \
            DISEMBLE_RGBA((Uint8 *)src, 4, srcfmt, Pixel, \
                          sR, sG, sB, sA); \
            *(Uint16 *)(dst) = (((sR << 8) & 0x0000F800) | \
                                ((sG << 3) & 0x000007E0) | \
                                ((sB >> 3) & 0x0000001F)); \
            dst += 2; \
            src += 4; \
            widthvar--; \
        }

        ONE_PIXEL_BLEND(((UNALIGNED_PTR(dst)) && (width)), width);

        /* After all that work, here's the vector part! */
        extrawidth = (width % 8);  /* trailing unaligned stores */
        width -= extrawidth;
        vsrc = vec_ld(0, src);
        valigner = VEC_ALIGNER(src);

        while (width) {
            vector unsigned short vpixel, vrpixel, vgpixel, vbpixel;
            vector unsigned int vsrc1, vsrc2;
            vector unsigned char vdst;

            voverflow = vec_ld(15, src);
            vsrc = vec_perm(vsrc, voverflow, valigner);
            vsrc1 = (vector unsigned int)vec_perm(vsrc, valpha, vpermute);
            src += 16;
            vsrc = voverflow;
            voverflow = vec_ld(15, src);
            vsrc = vec_perm(vsrc, voverflow, valigner);
            vsrc2 = (vector unsigned int)vec_perm(vsrc, valpha, vpermute);
            /* 1555 */
            vpixel = (vector unsigned short)vec_packpx(vsrc1, vsrc2);
            vgpixel = (vector unsigned short)vec_perm(vsrc1, vsrc2, vgmerge);
            vgpixel = vec_and(vgpixel, vfc);
            vgpixel = vec_sl(vgpixel, v3);
            vrpixel = vec_sl(vpixel, v1);
            vrpixel = vec_and(vrpixel, vf800);
            vbpixel = vec_and(vpixel, v3f);
            vdst = vec_or((vector unsigned char)vrpixel, (vector unsigned char)vgpixel);
            /* 565 */
            vdst = vec_or(vdst, (vector unsigned char)vbpixel);
            vec_st(vdst, 0, dst);

            width -= 8;
            src += 16;
            dst += 16;
            vsrc = voverflow;
        }

        assert(width == 0);

        /* do scalar until we can align... */
        ONE_PIXEL_BLEND((extrawidth), extrawidth);
#undef ONE_PIXEL_BLEND

        src += srcskip;  /* move to next row, accounting for pitch. */
        dst += dstskip;
    }


}

static void Blit_RGB565_32Altivec(SDL_BlitInfo *info) {
    int height = info->d_height;
    Uint8 *src = (Uint8 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint8 *dst = (Uint8 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    SDL_PixelFormat *dstfmt = info->dst;
    unsigned alpha;
    vector unsigned char valpha;
    vector unsigned char vpermute;
    vector unsigned short vf800;
    vector unsigned int v8 = vec_splat_u32(8);
    vector unsigned int v16 = vec_add(v8, v8);
    vector unsigned short v2 = vec_splat_u16(2);
    vector unsigned short v3 = vec_splat_u16(3);
    /* 
        0x10 - 0x1f is the alpha
        0x00 - 0x0e evens are the red
        0x01 - 0x0f odds are zero
    */
    vector unsigned char vredalpha1 = VECUINT8_LITERAL(
        0x10, 0x00, 0x01, 0x01,
        0x10, 0x02, 0x01, 0x01,
        0x10, 0x04, 0x01, 0x01,
        0x10, 0x06, 0x01, 0x01
    );
    vector unsigned char vredalpha2 = (vector unsigned char) (
        vec_add((vector unsigned int)vredalpha1, vec_sl(v8, v16))
    );
    /*
        0x00 - 0x0f is ARxx ARxx ARxx ARxx
        0x11 - 0x0f odds are blue
    */
    vector unsigned char vblue1 = VECUINT8_LITERAL(
        0x00, 0x01, 0x02, 0x11,
        0x04, 0x05, 0x06, 0x13,
        0x08, 0x09, 0x0a, 0x15,
        0x0c, 0x0d, 0x0e, 0x17
    );
    vector unsigned char vblue2 = (vector unsigned char)(
        vec_add((vector unsigned int)vblue1, v8)
    );
    /*
        0x00 - 0x0f is ARxB ARxB ARxB ARxB
        0x10 - 0x0e evens are green
    */
    vector unsigned char vgreen1 = VECUINT8_LITERAL(
        0x00, 0x01, 0x10, 0x03,
        0x04, 0x05, 0x12, 0x07,
        0x08, 0x09, 0x14, 0x0b,
        0x0c, 0x0d, 0x16, 0x0f
    );
    vector unsigned char vgreen2 = (vector unsigned char)(
        vec_add((vector unsigned int)vgreen1, vec_sl(v8, v8))
    );
    

    assert(srcfmt->BytesPerPixel == 2);
    assert(dstfmt->BytesPerPixel == 4);

    vf800 = (vector unsigned short)vec_splat_u8(-7);
    vf800 = vec_sl(vf800, vec_splat_u16(8));

    if (dstfmt->Amask && srcfmt->alpha) {
        ((unsigned char *)&valpha)[0] = alpha = srcfmt->alpha;
        valpha = vec_splat(valpha, 0);
    } else {
        alpha = 0;
        valpha = vec_splat_u8(0);
    }

    vpermute = calc_swizzle32(NULL, dstfmt);
    while (height--) {
        vector unsigned char valigner;
        vector unsigned char voverflow;
        vector unsigned char vsrc;

        int width = info->d_width;
        int extrawidth;

        /* do scalar until we can align... */
#define ONE_PIXEL_BLEND(condition, widthvar) \
        while (condition) { \
            unsigned sR, sG, sB; \
            unsigned short Pixel = *((unsigned short *)src); \
            sR = (Pixel >> 8) & 0xf8; \
            sG = (Pixel >> 3) & 0xfc; \
            sB = (Pixel << 3) & 0xf8; \
            ASSEMBLE_RGBA(dst, 4, dstfmt, sR, sG, sB, alpha); \
            src += 2; \
            dst += 4; \
            widthvar--; \
        }
        ONE_PIXEL_BLEND(((UNALIGNED_PTR(dst)) && (width)), width);

        /* After all that work, here's the vector part! */
        extrawidth = (width % 8);  /* trailing unaligned stores */
        width -= extrawidth;
        vsrc = vec_ld(0, src);
        valigner = VEC_ALIGNER(src);

        while (width) {
            vector unsigned short vR, vG, vB;
            vector unsigned char vdst1, vdst2;

            voverflow = vec_ld(15, src);
            vsrc = vec_perm(vsrc, voverflow, valigner);

            vR = vec_and((vector unsigned short)vsrc, vf800);
            vB = vec_sl((vector unsigned short)vsrc, v3);
            vG = vec_sl(vB, v2);

            vdst1 = (vector unsigned char)vec_perm((vector unsigned char)vR, valpha, vredalpha1);
            vdst1 = vec_perm(vdst1, (vector unsigned char)vB, vblue1);
            vdst1 = vec_perm(vdst1, (vector unsigned char)vG, vgreen1);
            vdst1 = vec_perm(vdst1, valpha, vpermute);
            vec_st(vdst1, 0, dst);

            vdst2 = (vector unsigned char)vec_perm((vector unsigned char)vR, valpha, vredalpha2);
            vdst2 = vec_perm(vdst2, (vector unsigned char)vB, vblue2);
            vdst2 = vec_perm(vdst2, (vector unsigned char)vG, vgreen2);
            vdst2 = vec_perm(vdst2, valpha, vpermute);
            vec_st(vdst2, 16, dst);
            
            width -= 8;
            dst += 32;
            src += 16;
            vsrc = voverflow;
        }

        assert(width == 0);


        /* do scalar until we can align... */
        ONE_PIXEL_BLEND((extrawidth), extrawidth);
#undef ONE_PIXEL_BLEND

        src += srcskip;  /* move to next row, accounting for pitch. */
        dst += dstskip;
    }

}


static void Blit_RGB555_32Altivec(SDL_BlitInfo *info) {
    int height = info->d_height;
    Uint8 *src = (Uint8 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint8 *dst = (Uint8 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    SDL_PixelFormat *dstfmt = info->dst;
    unsigned alpha;
    vector unsigned char valpha;
    vector unsigned char vpermute;
    vector unsigned short vf800;
    vector unsigned int v8 = vec_splat_u32(8);
    vector unsigned int v16 = vec_add(v8, v8);
    vector unsigned short v1 = vec_splat_u16(1);
    vector unsigned short v3 = vec_splat_u16(3);
    /* 
        0x10 - 0x1f is the alpha
        0x00 - 0x0e evens are the red
        0x01 - 0x0f odds are zero
    */
    vector unsigned char vredalpha1 = VECUINT8_LITERAL(
        0x10, 0x00, 0x01, 0x01,
        0x10, 0x02, 0x01, 0x01,
        0x10, 0x04, 0x01, 0x01,
        0x10, 0x06, 0x01, 0x01
    );
    vector unsigned char vredalpha2 = (vector unsigned char)(
        vec_add((vector unsigned int)vredalpha1, vec_sl(v8, v16))
    );
    /*
        0x00 - 0x0f is ARxx ARxx ARxx ARxx
        0x11 - 0x0f odds are blue
    */
    vector unsigned char vblue1 = VECUINT8_LITERAL(
        0x00, 0x01, 0x02, 0x11,
        0x04, 0x05, 0x06, 0x13,
        0x08, 0x09, 0x0a, 0x15,
        0x0c, 0x0d, 0x0e, 0x17
    );
    vector unsigned char vblue2 = (vector unsigned char)(
        vec_add((vector unsigned int)vblue1, v8)
    );
    /*
        0x00 - 0x0f is ARxB ARxB ARxB ARxB
        0x10 - 0x0e evens are green
    */
    vector unsigned char vgreen1 = VECUINT8_LITERAL(
        0x00, 0x01, 0x10, 0x03,
        0x04, 0x05, 0x12, 0x07,
        0x08, 0x09, 0x14, 0x0b,
        0x0c, 0x0d, 0x16, 0x0f
    );
    vector unsigned char vgreen2 = (vector unsigned char)(
        vec_add((vector unsigned int)vgreen1, vec_sl(v8, v8))
    );
    

    assert(srcfmt->BytesPerPixel == 2);
    assert(dstfmt->BytesPerPixel == 4);

    vf800 = (vector unsigned short)vec_splat_u8(-7);
    vf800 = vec_sl(vf800, vec_splat_u16(8));

    if (dstfmt->Amask && srcfmt->alpha) {
        ((unsigned char *)&valpha)[0] = alpha = srcfmt->alpha;
        valpha = vec_splat(valpha, 0);
    } else {
        alpha = 0;
        valpha = vec_splat_u8(0);
    }

    vpermute = calc_swizzle32(NULL, dstfmt);
    while (height--) {
        vector unsigned char valigner;
        vector unsigned char voverflow;
        vector unsigned char vsrc;

        int width = info->d_width;
        int extrawidth;

        /* do scalar until we can align... */
#define ONE_PIXEL_BLEND(condition, widthvar) \
        while (condition) { \
            unsigned sR, sG, sB; \
            unsigned short Pixel = *((unsigned short *)src); \
            sR = (Pixel >> 7) & 0xf8; \
            sG = (Pixel >> 2) & 0xf8; \
            sB = (Pixel << 3) & 0xf8; \
            ASSEMBLE_RGBA(dst, 4, dstfmt, sR, sG, sB, alpha); \
            src += 2; \
            dst += 4; \
            widthvar--; \
        }
        ONE_PIXEL_BLEND(((UNALIGNED_PTR(dst)) && (width)), width);

        /* After all that work, here's the vector part! */
        extrawidth = (width % 8);  /* trailing unaligned stores */
        width -= extrawidth;
        vsrc = vec_ld(0, src);
        valigner = VEC_ALIGNER(src);

        while (width) {
            vector unsigned short vR, vG, vB;
            vector unsigned char vdst1, vdst2;

            voverflow = vec_ld(15, src);
            vsrc = vec_perm(vsrc, voverflow, valigner);

            vR = vec_and(vec_sl((vector unsigned short)vsrc,v1), vf800);
            vB = vec_sl((vector unsigned short)vsrc, v3);
            vG = vec_sl(vB, v3);

            vdst1 = (vector unsigned char)vec_perm((vector unsigned char)vR, valpha, vredalpha1);
            vdst1 = vec_perm(vdst1, (vector unsigned char)vB, vblue1);
            vdst1 = vec_perm(vdst1, (vector unsigned char)vG, vgreen1);
            vdst1 = vec_perm(vdst1, valpha, vpermute);
            vec_st(vdst1, 0, dst);

            vdst2 = (vector unsigned char)vec_perm((vector unsigned char)vR, valpha, vredalpha2);
            vdst2 = vec_perm(vdst2, (vector unsigned char)vB, vblue2);
            vdst2 = vec_perm(vdst2, (vector unsigned char)vG, vgreen2);
            vdst2 = vec_perm(vdst2, valpha, vpermute);
            vec_st(vdst2, 16, dst);
            
            width -= 8;
            dst += 32;
            src += 16;
            vsrc = voverflow;
        }

        assert(width == 0);


        /* do scalar until we can align... */
        ONE_PIXEL_BLEND((extrawidth), extrawidth);
#undef ONE_PIXEL_BLEND

        src += srcskip;  /* move to next row, accounting for pitch. */
        dst += dstskip;
    }

}

static void BlitNtoNKey(SDL_BlitInfo *info);
static void Blit32to32KeyAltivec(SDL_BlitInfo *info)
{
    int height = info->d_height;
    Uint32 *srcp = (Uint32 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint32 *dstp = (Uint32 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    int srcbpp = srcfmt->BytesPerPixel;
    SDL_PixelFormat *dstfmt = info->dst;
    int dstbpp = dstfmt->BytesPerPixel;
    int copy_alpha = (srcfmt->Amask && dstfmt->Amask);
	unsigned alpha = dstfmt->Amask ? srcfmt->alpha : 0;
    Uint32 rgbmask = srcfmt->Rmask | srcfmt->Gmask | srcfmt->Bmask;
	Uint32 ckey = info->src->colorkey;
    vector unsigned int valpha;
    vector unsigned char vpermute;
    vector unsigned char vzero;
    vector unsigned int vckey;
    vector unsigned int vrgbmask;
    vpermute = calc_swizzle32(srcfmt, dstfmt);
    if (info->d_width < 16) {
        BlitNtoNKey(info);
        return;
    }
    vzero = vec_splat_u8(0);
    if (alpha) {
        ((unsigned char *)&valpha)[0] = (unsigned char)alpha;
        valpha = (vector unsigned int)vec_splat((vector unsigned char)valpha, 0);
    } else {
        valpha = (vector unsigned int)vzero;
    }
    ckey &= rgbmask;
    ((unsigned int *)(char*)&vckey)[0] = ckey;
    vckey = vec_splat(vckey, 0);
    ((unsigned int *)(char*)&vrgbmask)[0] = rgbmask;
    vrgbmask = vec_splat(vrgbmask, 0);

    while (height--) {
#define ONE_PIXEL_BLEND(condition, widthvar) \
        if (copy_alpha) { \
            while (condition) { \
                Uint32 Pixel; \
                unsigned sR, sG, sB, sA; \
                DISEMBLE_RGBA((Uint8 *)srcp, srcbpp, srcfmt, Pixel, \
                          sR, sG, sB, sA); \
                if ( (Pixel & rgbmask) != ckey ) { \
                      ASSEMBLE_RGBA((Uint8 *)dstp, dstbpp, dstfmt, \
                            sR, sG, sB, sA); \
                } \
                dstp = (Uint32 *) (((Uint8 *) dstp) + dstbpp); \
                srcp = (Uint32 *) (((Uint8 *) srcp) + srcbpp); \
                widthvar--; \
            } \
        } else { \
            while (condition) { \
                Uint32 Pixel; \
                unsigned sR, sG, sB; \
                RETRIEVE_RGB_PIXEL((Uint8 *)srcp, srcbpp, Pixel); \
                if ( Pixel != ckey ) { \
                    RGB_FROM_PIXEL(Pixel, srcfmt, sR, sG, sB); \
                    ASSEMBLE_RGBA((Uint8 *)dstp, dstbpp, dstfmt, \
                              sR, sG, sB, alpha); \
                } \
                dstp = (Uint32 *) (((Uint8 *)dstp) + dstbpp); \
                srcp = (Uint32 *) (((Uint8 *)srcp) + srcbpp); \
                widthvar--; \
            } \
        }
        int width = info->d_width;
        ONE_PIXEL_BLEND((UNALIGNED_PTR(dstp)) && (width), width);
        assert(width > 0);
        if (width > 0) {
            int extrawidth = (width % 4);
            vector unsigned char valigner = VEC_ALIGNER(srcp);
            vector unsigned int vs = vec_ld(0, srcp);
            width -= extrawidth;
            assert(width >= 4);
            while (width) {
                vector unsigned char vsel;
                vector unsigned int vd;
                vector unsigned int voverflow = vec_ld(15, srcp);
                /* load the source vec */
                vs = vec_perm(vs, voverflow, valigner);
                /* vsel is set for items that match the key */
                vsel = (vector unsigned char)vec_and(vs, vrgbmask);
                vsel = (vector unsigned char)vec_cmpeq(vs, vckey);
                /* permute the src vec to the dest format */
                vs = vec_perm(vs, valpha, vpermute);
                /* load the destination vec */
                vd = vec_ld(0, dstp);
                /* select the source and dest into vs */
                vd = (vector unsigned int)vec_sel((vector unsigned char)vs, (vector unsigned char)vd, vsel);
                
                vec_st(vd, 0, dstp);
                srcp += 4;
                width -= 4;
                dstp += 4;
                vs = voverflow;
            }
            ONE_PIXEL_BLEND((extrawidth), extrawidth);
#undef ONE_PIXEL_BLEND
            srcp += srcskip >> 2;
            dstp += dstskip >> 2;
        }
    }
}

/* Altivec code to swizzle one 32-bit surface to a different 32-bit format. */
/* Use this on a G5 */
static void ConvertAltivec32to32_noprefetch(SDL_BlitInfo *info)
{
    int height = info->d_height;
    Uint32 *src = (Uint32 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint32 *dst = (Uint32 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    SDL_PixelFormat *dstfmt = info->dst;
    vector unsigned int vzero = vec_splat_u32(0);
    vector unsigned char vpermute = calc_swizzle32(srcfmt, dstfmt);
    if (dstfmt->Amask && !srcfmt->Amask) {
        if (srcfmt->alpha) {
            vector unsigned char valpha;
            ((unsigned char *)&valpha)[0] = srcfmt->alpha;
            vzero = (vector unsigned int)vec_splat(valpha, 0);
        }
    }

    assert(srcfmt->BytesPerPixel == 4);
    assert(dstfmt->BytesPerPixel == 4);

    while (height--) {
        vector unsigned char valigner;
        vector unsigned int vbits;
        vector unsigned int voverflow;
        Uint32 bits;
        Uint8 r, g, b, a;

        int width = info->d_width;
        int extrawidth;

        /* do scalar until we can align... */
        while ((UNALIGNED_PTR(dst)) && (width)) {
            bits = *(src++);
            RGBA_FROM_8888(bits, srcfmt, r, g, b, a);
            *(dst++) = MAKE8888(dstfmt, r, g, b, a);
            width--;
        }

        /* After all that work, here's the vector part! */
        extrawidth = (width % 4);
        width -= extrawidth;
        valigner = VEC_ALIGNER(src);
        vbits = vec_ld(0, src);

       while (width) {
            voverflow = vec_ld(15, src);
            src += 4;
            width -= 4;
            vbits = vec_perm(vbits, voverflow, valigner);  /* src is ready. */
            vbits = vec_perm(vbits, vzero, vpermute);  /* swizzle it. */
            vec_st(vbits, 0, dst);  /* store it back out. */
            dst += 4;
            vbits = voverflow;
        }

        assert(width == 0);

        /* cover pixels at the end of the row that didn't fit in 16 bytes. */
        while (extrawidth) {
            bits = *(src++);  /* max 7 pixels, don't bother with prefetch. */
            RGBA_FROM_8888(bits, srcfmt, r, g, b, a);
            *(dst++) = MAKE8888(dstfmt, r, g, b, a);
            extrawidth--;
        }

        src += srcskip >> 2;  /* move to next row, accounting for pitch. */
        dst += dstskip >> 2;
    }

}

/* Altivec code to swizzle one 32-bit surface to a different 32-bit format. */
/* Use this on a G4 */
static void ConvertAltivec32to32_prefetch(SDL_BlitInfo *info)
{
    const int scalar_dst_lead = sizeof (Uint32) * 4;
    const int vector_dst_lead = sizeof (Uint32) * 16;

    int height = info->d_height;
    Uint32 *src = (Uint32 *) info->s_pixels;
    int srcskip = info->s_skip;
    Uint32 *dst = (Uint32 *) info->d_pixels;
    int dstskip = info->d_skip;
    SDL_PixelFormat *srcfmt = info->src;
    SDL_PixelFormat *dstfmt = info->dst;
    vector unsigned int vzero = vec_splat_u32(0);
    vector unsigned char vpermute = calc_swizzle32(srcfmt, dstfmt);
    if (dstfmt->Amask && !srcfmt->Amask) {
        if (srcfmt->alpha) {
            vector unsigned char valpha;
            ((unsigned char *)&valpha)[0] = srcfmt->alpha;
            vzero = (vector unsigned int)vec_splat(valpha, 0);
        }
    }

    assert(srcfmt->BytesPerPixel == 4);
    assert(dstfmt->BytesPerPixel == 4);

    while (height--) {
        vector unsigned char valigner;
        vector unsigned int vbits;
        vector unsigned int voverflow;
        Uint32 bits;
        Uint8 r, g, b, a;

        int width = info->d_width;
        int extrawidth;

        /* do scalar until we can align... */
        while ((UNALIGNED_PTR(dst)) && (width)) {
            vec_dstt(src+scalar_dst_lead, DST_CTRL(2,32,1024), DST_CHAN_SRC);
            vec_dstst(dst+scalar_dst_lead, DST_CTRL(2,32,1024), DST_CHAN_DEST);
            bits = *(src++);
            RGBA_FROM_8888(bits, srcfmt, r, g, b, a);
            *(dst++) = MAKE8888(dstfmt, r, g, b, a);
            width--;
        }

        /* After all that work, here's the vector part! */
        extrawidth = (width % 4);
        width -= extrawidth;
        valigner = VEC_ALIGNER(src);
        vbits = vec_ld(0, src);

        while (width) {
            vec_dstt(src+vector_dst_lead, DST_CTRL(2,32,1024), DST_CHAN_SRC);
            vec_dstst(dst+vector_dst_lead, DST_CTRL(2,32,1024), DST_CHAN_DEST);
            voverflow = vec_ld(15, src);
            src += 4;
            width -= 4;
            vbits = vec_perm(vbits, voverflow, valigner);  /* src is ready. */
            vbits = vec_perm(vbits, vzero, vpermute);  /* swizzle it. */
            vec_st(vbits, 0, dst);  /* store it back out. */
            dst += 4;
            vbits = voverflow;
        }
        
        assert(width == 0);

        /* cover pixels at the end of the row that didn't fit in 16 bytes. */
        while (extrawidth) {
            bits = *(src++);  /* max 7 pixels, don't bother with prefetch. */
            RGBA_FROM_8888(bits, srcfmt, r, g, b, a);
            *(dst++) = MAKE8888(dstfmt, r, g, b, a);
            extrawidth--;
        }

        src += srcskip >> 2;  /* move to next row, accounting for pitch. */
        dst += dstskip >> 2;
    }

    vec_dss(DST_CHAN_SRC);
    vec_dss(DST_CHAN_DEST);
}

static Uint32 GetBlitFeatures( void )
{
    static Uint32 features = 0xffffffff;
    if (features == 0xffffffff) {
        /* Provide an override for testing .. */
        char *override = SDL_getenv("SDL_ALTIVEC_BLIT_FEATURES");
        if (override) {
            features = 0;
            SDL_sscanf(override, "%u", &features);
        } else {
            features = ( 0
                /* Feature 1 is has-MMX */
                | ((SDL_HasMMX()) ? 1 : 0)
                /* Feature 2 is has-AltiVec */
                | ((SDL_HasAltiVec()) ? 2 : 0)
                /* Feature 4 is dont-use-prefetch */
                /* !!!! FIXME: Check for G5 or later, not the cache size! Always prefetch on a G4. */
                | ((GetL3CacheSize() == 0) ? 4 : 0)
            );
        }
    }
    return features;
}
#if __MWERKS__
#pragma altivec_model off
#endif
#else
/* Feature 1 is has-MMX */
#define GetBlitFeatures() ((Uint32)(SDL_HasMMX() ? 1 : 0))
#endif

/* This is now endian dependent */
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
#define HI	1
#define LO	0
#else /* SDL_BYTEORDER == SDL_BIG_ENDIAN */
#define HI	0
#define LO	1
#endif

#if SDL_HERMES_BLITTERS

/* Heheheh, we coerce Hermes into using SDL blit information */
#define X86_ASSEMBLER
#define HermesConverterInterface	SDL_BlitInfo
#define HermesClearInterface		void
#define STACKCALL

#include "../hermes/HeadMMX.h"
#include "../hermes/HeadX86.h"

#endif /* SDL_HERMES_BLITTERS */

/* When the pixels of both surfaces share some memory, they have to be converted
   one by one, from the first one to the last one */
static int PixelsApart(const SDL_BlitInfo *info)
{
	int srcpitch = info->d_width * info->src->BytesPerPixel + info->s_skip;
	int dstpitch = info->d_width * info->dst->BytesPerPixel + info->d_skip;

	return __blocks_apart(info->s_pixels, info->d_height * srcpitch,
			      info->d_pixels, info->d_height * dstpitch);
}
static void BlitNtoN(SDL_BlitInfo *info);

/*
 * Conversions of 24 or 32-bit pixels, with 8 bits per component, to RGB 5-6-5:
 * most images are loaded in one of these formats, and the screen has this one.
 */
#define PACK_565(r, g, b)	(((r) & 0xf800) | ((g) & 0x07e0) | ((b) & 0x001f))

/* Converts 4 pixels: either red or blue is in their lowest bits.  Four pixels
   of 24 bits are in three words, that must be aligned. */
static __inline__ void ConvertFourTo565(Uint16 *dst, const Uint8 *src, int srcbpp,
							int red_first)
{
	Uint32 a = __word_at(src, 0);
	Uint32 b = __word_at(src, 1);
	Uint32 c = __word_at(src, 2);

	if ( srcbpp == 4 ) {
		Uint32 d = __word_at(src, 3);
		if ( red_first ) {
			dst[0] = PACK_565(a << 8, a >> 5, a >> 19);
			dst[1] = PACK_565(b << 8, b >> 5, b >> 19);
			dst[2] = PACK_565(c << 8, c >> 5, c >> 19);
			dst[3] = PACK_565(d << 8, d >> 5, d >> 19);
		} else {
			dst[0] = PACK_565(a >> 8, a >> 5, a >> 3);
			dst[1] = PACK_565(b >> 8, b >> 5, b >> 3);
			dst[2] = PACK_565(c >> 8, c >> 5, c >> 3);
			dst[3] = PACK_565(d >> 8, d >> 5, d >> 3);
		}
	} else if ( red_first ) {
		dst[0] = PACK_565(a << 8, a >> 5, a >> 19);
		dst[1] = PACK_565(a >> 16, b << 3, b >> 11);
		dst[2] = PACK_565(b >> 8, b >> 21, c >> 3);
		dst[3] = PACK_565(c, c >> 13, c >> 27);
	} else {
		dst[0] = PACK_565(a >> 8, a >> 5, a >> 3);
		dst[1] = PACK_565(b, b << 3, a >> 27);
		dst[2] = PACK_565(c << 8, b >> 21, b >> 19);
		dst[3] = PACK_565(c >> 16, c >> 13, c >> 11);
	}
}

static __inline__ void ConvertTo565(SDL_BlitInfo *info, int srcbpp, int red_first)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	/* Read the next row from memory while one is converted, if there is one */
	int srcnext = width * srcbpp + srcskip;
	int dstnext = width + dstskip;

	if ( !PixelsApart(info) ) {
		BlitNtoN(info);
		return;
	}
	while ( height-- ) {
		int n = width;
		if ( !height )
			srcnext = dstnext = 0;
		while ( n > 0 ) {
			/* Words of three bytes per pixel must be aligned.  With four, it is
			   only to reach whole cache lines: a narrow image has too few. */
			if ( n < 4 || (srcbpp == 3 ? ((uintptr_t)src & 3)
						   : n >= 48 && ((uintptr_t)dst & 7)) ) {
				Uint32 red = src[red_first ? 0 : 2];
				Uint32 green = src[1];
				Uint32 blue = src[red_first ? 2 : 0];
				*dst = PACK_565(red << 8, green << 3, blue >> 3);
				--n;
				src += srcbpp;
				++dst;
			} else if ( n < 16 || ((uintptr_t)dst & (DCACHE_LINE_SIZE-1)) ) {
				__dcache_line_fetch(src + srcnext);
				__dcache_line_fetch(dst + dstnext);
				ConvertFourTo565(dst, src, srcbpp, red_first);
				n -= 4;
				src += 4 * srcbpp;
				dst += 4;
			} else do {
				/* A whole cache line: no need to read what it holds */
				__dcache_line_prepare(dst);
				__dcache_line_fetch(src + srcnext);
				ConvertFourTo565(dst, src, srcbpp, red_first);
				ConvertFourTo565(dst + 4, src + 4*srcbpp, srcbpp, red_first);
				__dcache_line_fetch(src + srcnext + 8*srcbpp);
				ConvertFourTo565(dst + 8, src + 8*srcbpp, srcbpp, red_first);
				ConvertFourTo565(dst + 12, src + 12*srcbpp, srcbpp, red_first);
				n -= 16;
				src += 16 * srcbpp;
				dst += 16;
			} while ( n >= 16 );
		}
		src += srcskip;
		dst += dstskip;
	}
}

static void BlitBGR24to565(SDL_BlitInfo *info)
{
	ConvertTo565(info, 3, 0);
}
static void BlitRGB24to565(SDL_BlitInfo *info)
{
	ConvertTo565(info, 3, 1);
}
static void BlitBGR32to565(SDL_BlitInfo *info)
{
	ConvertTo565(info, 4, 0);
}
static void BlitRGB32to565(SDL_BlitInfo *info)
{
	ConvertTo565(info, 4, 1);
}

/* Is there a function above for these formats? */
static SDL_loblit Find565Blit(const SDL_PixelFormat *srcfmt, const SDL_PixelFormat *dstfmt)
{
	int red_first = (srcfmt->Rmask == 0xff);

	if ( srcfmt->BytesPerPixel < 3 || !IS_RGB565(dstfmt) || dstfmt->Amask ||
	     srcfmt->Gmask != 0xff00 || srcfmt->Rmask + srcfmt->Bmask != 0xff00ff ||
	     (!red_first && srcfmt->Bmask != 0xff) ) {
		return NULL;
	}
	if ( srcfmt->BytesPerPixel == 3 ) {
		return red_first ? BlitRGB24to565 : BlitBGR24to565;
	}
	return red_first ? BlitRGB32to565 : BlitBGR32to565;
}


/* RGB 5-6-5 --> ARGB 8-8-8-8: what the low byte and the high byte of a pixel
   give, to be added.  Red and blue go up to 255, and green up to 254. */
static const Uint32 RGB565_ARGB8888_LUT[512] = {
		0x00000000, 0xff000000, 0x00000008, 0xff002000,
		0x00000010, 0xff004000, 0x00000018, 0xff006100,
		0x00000020, 0xff008100, 0x00000029, 0xff00a100,
		0x00000031, 0xff00c200, 0x00000039, 0xff00e200,
		0x00000041, 0xff080000, 0x0000004a, 0xff082000,
		0x00000052, 0xff084000, 0x0000005a, 0xff086100,
		0x00000062, 0xff088100, 0x0000006a, 0xff08a100,
		0x00000073, 0xff08c200, 0x0000007b, 0xff08e200,
		0x00000083, 0xff100000, 0x0000008b, 0xff102000,
		0x00000094, 0xff104000, 0x0000009c, 0xff106100,
		0x000000a4, 0xff108100, 0x000000ac, 0xff10a100,
		0x000000b4, 0xff10c200, 0x000000bd, 0xff10e200,
		0x000000c5, 0xff180000, 0x000000cd, 0xff182000,
		0x000000d5, 0xff184000, 0x000000de, 0xff186100,
		0x000000e6, 0xff188100, 0x000000ee, 0xff18a100,
		0x000000f6, 0xff18c200, 0x000000ff, 0xff18e200,
		0x00000400, 0xff200000, 0x00000408, 0xff202000,
		0x00000410, 0xff204000, 0x00000418, 0xff206100,
		0x00000420, 0xff208100, 0x00000429, 0xff20a100,
		0x00000431, 0xff20c200, 0x00000439, 0xff20e200,
		0x00000441, 0xff290000, 0x0000044a, 0xff292000,
		0x00000452, 0xff294000, 0x0000045a, 0xff296100,
		0x00000462, 0xff298100, 0x0000046a, 0xff29a100,
		0x00000473, 0xff29c200, 0x0000047b, 0xff29e200,
		0x00000483, 0xff310000, 0x0000048b, 0xff312000,
		0x00000494, 0xff314000, 0x0000049c, 0xff316100,
		0x000004a4, 0xff318100, 0x000004ac, 0xff31a100,
		0x000004b4, 0xff31c200, 0x000004bd, 0xff31e200,
		0x000004c5, 0xff390000, 0x000004cd, 0xff392000,
		0x000004d5, 0xff394000, 0x000004de, 0xff396100,
		0x000004e6, 0xff398100, 0x000004ee, 0xff39a100,
		0x000004f6, 0xff39c200, 0x000004ff, 0xff39e200,
		0x00000800, 0xff410000, 0x00000808, 0xff412000,
		0x00000810, 0xff414000, 0x00000818, 0xff416100,
		0x00000820, 0xff418100, 0x00000829, 0xff41a100,
		0x00000831, 0xff41c200, 0x00000839, 0xff41e200,
		0x00000841, 0xff4a0000, 0x0000084a, 0xff4a2000,
		0x00000852, 0xff4a4000, 0x0000085a, 0xff4a6100,
		0x00000862, 0xff4a8100, 0x0000086a, 0xff4aa100,
		0x00000873, 0xff4ac200, 0x0000087b, 0xff4ae200,
		0x00000883, 0xff520000, 0x0000088b, 0xff522000,
		0x00000894, 0xff524000, 0x0000089c, 0xff526100,
		0x000008a4, 0xff528100, 0x000008ac, 0xff52a100,
		0x000008b4, 0xff52c200, 0x000008bd, 0xff52e200,
		0x000008c5, 0xff5a0000, 0x000008cd, 0xff5a2000,
		0x000008d5, 0xff5a4000, 0x000008de, 0xff5a6100,
		0x000008e6, 0xff5a8100, 0x000008ee, 0xff5aa100,
		0x000008f6, 0xff5ac200, 0x000008ff, 0xff5ae200,
		0x00000c00, 0xff620000, 0x00000c08, 0xff622000,
		0x00000c10, 0xff624000, 0x00000c18, 0xff626100,
		0x00000c20, 0xff628100, 0x00000c29, 0xff62a100,
		0x00000c31, 0xff62c200, 0x00000c39, 0xff62e200,
		0x00000c41, 0xff6a0000, 0x00000c4a, 0xff6a2000,
		0x00000c52, 0xff6a4000, 0x00000c5a, 0xff6a6100,
		0x00000c62, 0xff6a8100, 0x00000c6a, 0xff6aa100,
		0x00000c73, 0xff6ac200, 0x00000c7b, 0xff6ae200,
		0x00000c83, 0xff730000, 0x00000c8b, 0xff732000,
		0x00000c94, 0xff734000, 0x00000c9c, 0xff736100,
		0x00000ca4, 0xff738100, 0x00000cac, 0xff73a100,
		0x00000cb4, 0xff73c200, 0x00000cbd, 0xff73e200,
		0x00000cc5, 0xff7b0000, 0x00000ccd, 0xff7b2000,
		0x00000cd5, 0xff7b4000, 0x00000cde, 0xff7b6100,
		0x00000ce6, 0xff7b8100, 0x00000cee, 0xff7ba100,
		0x00000cf6, 0xff7bc200, 0x00000cff, 0xff7be200,
		0x00001000, 0xff830000, 0x00001008, 0xff832000,
		0x00001010, 0xff834000, 0x00001018, 0xff836100,
		0x00001020, 0xff838100, 0x00001029, 0xff83a100,
		0x00001031, 0xff83c200, 0x00001039, 0xff83e200,
		0x00001041, 0xff8b0000, 0x0000104a, 0xff8b2000,
		0x00001052, 0xff8b4000, 0x0000105a, 0xff8b6100,
		0x00001062, 0xff8b8100, 0x0000106a, 0xff8ba100,
		0x00001073, 0xff8bc200, 0x0000107b, 0xff8be200,
		0x00001083, 0xff940000, 0x0000108b, 0xff942000,
		0x00001094, 0xff944000, 0x0000109c, 0xff946100,
		0x000010a4, 0xff948100, 0x000010ac, 0xff94a100,
		0x000010b4, 0xff94c200, 0x000010bd, 0xff94e200,
		0x000010c5, 0xff9c0000, 0x000010cd, 0xff9c2000,
		0x000010d5, 0xff9c4000, 0x000010de, 0xff9c6100,
		0x000010e6, 0xff9c8100, 0x000010ee, 0xff9ca100,
		0x000010f6, 0xff9cc200, 0x000010ff, 0xff9ce200,
		0x00001400, 0xffa40000, 0x00001408, 0xffa42000,
		0x00001410, 0xffa44000, 0x00001418, 0xffa46100,
		0x00001420, 0xffa48100, 0x00001429, 0xffa4a100,
		0x00001431, 0xffa4c200, 0x00001439, 0xffa4e200,
		0x00001441, 0xffac0000, 0x0000144a, 0xffac2000,
		0x00001452, 0xffac4000, 0x0000145a, 0xffac6100,
		0x00001462, 0xffac8100, 0x0000146a, 0xffaca100,
		0x00001473, 0xffacc200, 0x0000147b, 0xfface200,
		0x00001483, 0xffb40000, 0x0000148b, 0xffb42000,
		0x00001494, 0xffb44000, 0x0000149c, 0xffb46100,
		0x000014a4, 0xffb48100, 0x000014ac, 0xffb4a100,
		0x000014b4, 0xffb4c200, 0x000014bd, 0xffb4e200,
		0x000014c5, 0xffbd0000, 0x000014cd, 0xffbd2000,
		0x000014d5, 0xffbd4000, 0x000014de, 0xffbd6100,
		0x000014e6, 0xffbd8100, 0x000014ee, 0xffbda100,
		0x000014f6, 0xffbdc200, 0x000014ff, 0xffbde200,
		0x00001800, 0xffc50000, 0x00001808, 0xffc52000,
		0x00001810, 0xffc54000, 0x00001818, 0xffc56100,
		0x00001820, 0xffc58100, 0x00001829, 0xffc5a100,
		0x00001831, 0xffc5c200, 0x00001839, 0xffc5e200,
		0x00001841, 0xffcd0000, 0x0000184a, 0xffcd2000,
		0x00001852, 0xffcd4000, 0x0000185a, 0xffcd6100,
		0x00001862, 0xffcd8100, 0x0000186a, 0xffcda100,
		0x00001873, 0xffcdc200, 0x0000187b, 0xffcde200,
		0x00001883, 0xffd50000, 0x0000188b, 0xffd52000,
		0x00001894, 0xffd54000, 0x0000189c, 0xffd56100,
		0x000018a4, 0xffd58100, 0x000018ac, 0xffd5a100,
		0x000018b4, 0xffd5c200, 0x000018bd, 0xffd5e200,
		0x000018c5, 0xffde0000, 0x000018cd, 0xffde2000,
		0x000018d5, 0xffde4000, 0x000018de, 0xffde6100,
		0x000018e6, 0xffde8100, 0x000018ee, 0xffdea100,
		0x000018f6, 0xffdec200, 0x000018ff, 0xffdee200,
		0x00001c00, 0xffe60000, 0x00001c08, 0xffe62000,
		0x00001c10, 0xffe64000, 0x00001c18, 0xffe66100,
		0x00001c20, 0xffe68100, 0x00001c29, 0xffe6a100,
		0x00001c31, 0xffe6c200, 0x00001c39, 0xffe6e200,
		0x00001c41, 0xffee0000, 0x00001c4a, 0xffee2000,
		0x00001c52, 0xffee4000, 0x00001c5a, 0xffee6100,
		0x00001c62, 0xffee8100, 0x00001c6a, 0xffeea100,
		0x00001c73, 0xffeec200, 0x00001c7b, 0xffeee200,
		0x00001c83, 0xfff60000, 0x00001c8b, 0xfff62000,
		0x00001c94, 0xfff64000, 0x00001c9c, 0xfff66100,
		0x00001ca4, 0xfff68100, 0x00001cac, 0xfff6a100,
		0x00001cb4, 0xfff6c200, 0x00001cbd, 0xfff6e200,
		0x00001cc5, 0xffff0000, 0x00001ccd, 0xffff2000,
		0x00001cd5, 0xffff4000, 0x00001cde, 0xffff6100,
		0x00001ce6, 0xffff8100, 0x00001cee, 0xffffa100,
		0x00001cf6, 0xffffc200, 0x00001cff, 0xffffe200
};
/*
 * Conversions between any pixels of 16, 24 and 32 bits, and to 8 bits
 *
 * The bits of a component move by the same distance in every pixel, and
 * components that move by the same distance go together: with alpha or not,
 * three moves are enough for the usual formats.
 *
 * Pixels are first put at the top of a 32-bit word, so that at most one of these
 * moves is to the left.
 */
struct pixel_moves {
	Uint32 mask[4];		/* the bits, in this word... */
	int left[4], right[4];	/* ...and how far they go, one way or the other */
	Uint32 set;		/* the bits that are always set: alpha */
};

/* How far the pixels are moved to be at the top of a word */
#define TOP_BITS(bpp)	(32 - 8*(bpp))

/* Alpha has fewer bits than in the other format.  They are not only moved but
   repeated: what is opaque must stay so. */
static __inline__ int WidensAlpha(const SDL_PixelFormat *srcfmt,
					const SDL_PixelFormat *dstfmt)
{
	return srcfmt->Amask && dstfmt->Amask && srcfmt->Aloss > dstfmt->Aloss;
}

/* Finds how to convert pixels that are 'top' bits higher than usual.
   Returns 1 if there are three moves, and only the last one may go left.
   Otherwise there are four, for red, green, blue and alpha: returns 0.  This is
   also the case when the bits of alpha are repeated: MoveAny() does it. */
static int FindMoves(struct pixel_moves *moves, const SDL_PixelFormat *srcfmt,
				const SDL_PixelFormat *dstfmt, int top)
{
	Uint32 srcmask[4], dstmask[4];
	struct pixel_moves few;
	int i, k;

	srcmask[0] = srcfmt->Rmask;
	srcmask[1] = srcfmt->Gmask;
	srcmask[2] = srcfmt->Bmask;
	srcmask[3] = srcfmt->Amask;
	if ( dstfmt->BytesPerPixel == 1 ) {
		/* RGB 3-3-2, to be changed by the table of the palette */
		dstmask[0] = 0xe0;
		dstmask[1] = 0x1c;
		dstmask[2] = 0x03;
		dstmask[3] = 0;
	} else {
		dstmask[0] = dstfmt->Rmask;
		dstmask[1] = dstfmt->Gmask;
		dstmask[2] = dstfmt->Bmask;
		dstmask[3] = dstfmt->Amask;
	}

	SDL_memset(moves, 0, sizeof(*moves));
	if ( dstmask[3] && !srcmask[3] ) {
		moves->set = (Uint32)(srcfmt->alpha >> dstfmt->Aloss) << dstfmt->Ashift;
	}
	few = *moves;

	for ( i = 0; i < 4; ++i ) {
		/* The highest bit of a component stays the highest one */
		Uint32 mask = srcmask[i] << top;
		if ( mask && dstmask[i] ) {
			int left = __builtin_clz(mask) - __builtin_clz(dstmask[i]);
			if ( left > 0 ) {
				moves->left[i] = left;
				mask &= dstmask[i] >> left;
			} else {
				moves->right[i] = -left;
				mask &= dstmask[i] << -left;
			}
			moves->mask[i] = mask;
		}
	}

	if ( WidensAlpha(srcfmt, dstfmt) ) {
		return 0;
	}

	/* Use the first place that is free or has the same move */
	for ( i = 0; i < 4; ++i ) {
		if ( !moves->mask[i] ) {
			continue;
		}
		for ( k = moves->left[i] ? 2 : 0; k < 3; ++k ) {
			if ( !few.mask[k] || (few.left[k] == moves->left[i] &&
					      few.right[k] == moves->right[i]) ) {
				break;
			}
		}
		if ( k == 3 ) {
			return 0;
		}
		few.mask[k] |= moves->mask[i];
		few.left[k] = moves->left[i];
		few.right[k] = moves->right[i];
	}
	*moves = few;
	return 1;
}

/* The local variables for MOVE_PIXEL() */
#define DECLARE_MOVES(moves)						\
	Uint32 mask0 = (moves)->mask[0];				\
	Uint32 mask1 = (moves)->mask[1];				\
	Uint32 mask2 = (moves)->mask[2];				\
	int right0 = (moves)->right[0];					\
	int right1 = (moves)->right[1];					\
	int right2 = (moves)->right[2];					\
	int left2 = (moves)->left[2];					\
	Uint32 set = (moves)->set

#define MOVE_PIXEL(p)	((((p) & mask0) >> right0) |			\
			 (((p) & mask1) >> right1) |			\
			 (((p) & mask2) << left2 >> right2) | set)

/* Reads 4 pixels from aligned words.  Other bits are left below them. */
#define LOAD_FOUR(src, bpp, a, b, c, d)					\
do {									\
	a = __word_at(src, 0);						\
	b = __word_at(src, 1);						\
	if ( bpp == 2 ) {						\
		d = b;							\
		c = b << 16;						\
		b = a;							\
		a <<= 16;						\
	} else if ( bpp == 3 ) {					\
		d = __word_at(src, 2);					\
		c = b >> 8 | d << 24;					\
		b = a >> 16 | b << 16;					\
		a <<= 8;						\
	} else {							\
		c = __word_at(src, 2);					\
		d = __word_at(src, 3);					\
	}								\
} while(0)

#define STORE_PIXEL(dst, bpp, i, pixel)					\
do {									\
	Uint32 _p = pixel;						\
	if ( bpp == 1 ) {						\
		dst[i] = map ? map[_p] : _p;				\
	} else if ( bpp == 2 ) {					\
		((Uint16 *)(dst))[i] = _p;				\
	} else if ( bpp == 3 ) {					\
		(dst)[3*(i)] = _p;					\
		(dst)[3*(i)+1] = _p >> 8;				\
		(dst)[3*(i)+2] = _p >> 16;				\
	} else {							\
		((Uint32 *)(dst))[i] = _p;				\
	}								\
} while(0)

/* The bits of 'keymask' are compared with the transparent color.  When there is
   not any, 'keymask' is 0 and 'ckey' is not. */
static __inline__ void MovePixels(SDL_BlitInfo *info,
			const struct pixel_moves *moves, Uint32 ckey,
			Uint32 keymask, int srcbpp, int dstbpp)
{
	DECLARE_MOVES(moves);
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	Uint8 *dst = info->d_pixels;
	const Uint8 *map = info->table;
	/* Read the next row from memory while one is converted, if there is one */
	int srcnext = info->d_width * srcbpp + info->s_skip;
	int dstnext = info->d_width * dstbpp + info->d_skip;

	while ( height-- ) {
		int n = info->d_width;
		if ( !height )
			srcnext = dstnext = 0;
		while ( n > 0 ) {
			Uint32 a, b, c, d;
			if ( (dstbpp == 2 || dstbpp == 4) && n >= 4 &&
			     (srcbpp == 4 || !((uintptr_t)src & 3)) ) do {
				__dcache_line_fetch(src + srcnext);
				LOAD_FOUR(src, srcbpp, a, b, c, d);
				if ( (a & keymask) != ckey )
					STORE_PIXEL(dst, dstbpp, 0, MOVE_PIXEL(a));
				if ( (b & keymask) != ckey )
					STORE_PIXEL(dst, dstbpp, 1, MOVE_PIXEL(b));
				__dcache_line_fetch(dst + dstnext);
				if ( (c & keymask) != ckey )
					STORE_PIXEL(dst, dstbpp, 2, MOVE_PIXEL(c));
				if ( (d & keymask) != ckey )
					STORE_PIXEL(dst, dstbpp, 3, MOVE_PIXEL(d));
				n -= 4;
				src += 4*srcbpp;
				dst += 4*dstbpp;
			} while ( n >= 4 );
			if ( n <= 0 )
				break;
			RETRIEVE_RGB_PIXEL(src, srcbpp, a);
			a <<= TOP_BITS(srcbpp);
			if ( (a & keymask) != ckey )
				STORE_PIXEL(dst, dstbpp, 0, MOVE_PIXEL(a));
			--n;
			src += srcbpp;
			dst += dstbpp;
		}
		src += info->s_skip;
		dst += info->d_skip;
	}
}

typedef void (*move_func)(SDL_BlitInfo *, const struct pixel_moves *, Uint32, Uint32);
#define MOVE_FUNC(name, srcbpp, dstbpp)					\
static void name(SDL_BlitInfo *info, const struct pixel_moves *moves,	\
						Uint32 ckey, Uint32 keymask) \
{									\
	MovePixels(info, moves, ckey, keymask, srcbpp, dstbpp);		\
}
MOVE_FUNC(Move16to8, 2, 1)
MOVE_FUNC(Move16to16, 2, 2)
MOVE_FUNC(Move16to24, 2, 3)
MOVE_FUNC(Move16to32, 2, 4)
MOVE_FUNC(Move24to8, 3, 1)
MOVE_FUNC(Move24to16, 3, 2)
MOVE_FUNC(Move24to24, 3, 3)
MOVE_FUNC(Move24to32, 3, 4)
MOVE_FUNC(Move32to8, 4, 1)
MOVE_FUNC(Move32to16, 4, 2)
MOVE_FUNC(Move32to24, 4, 3)
MOVE_FUNC(Move32to32, 4, 4)

/* The same with four moves, for any other format or for an alpha of a few bits,
   and one pixel at a time */
static void MoveAny(SDL_BlitInfo *info, const struct pixel_moves *moves,
						Uint32 ckey, Uint32 keymask)
{
	Uint32 mask3 = moves->mask[3];
	int left0 = moves->left[0], left1 = moves->left[1], left3 = moves->left[3];
	int right3 = moves->right[3];
	DECLARE_MOVES(moves);
	Uint32 low = info->src->Amask >> info->src->Ashift, repeat = 0;
	int ashift = 0;
	int srcbpp = info->src->BytesPerPixel;
	int dstbpp = info->dst->BytesPerPixel;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	Uint8 *dst = info->d_pixels;
	const Uint8 *map = info->table;

	/* The mask of a damaged file may be out of the pixel: then mask3 is 0 */
	if ( mask3 && WidensAlpha(info->src, info->dst) ) {
		/* 1, 2 or 4 bits become 2, 4 or 8 */
		repeat = (info->dst->Amask >> info->dst->Ashift) / low
						<< info->dst->Ashift;
		ashift = info->src->Ashift + TOP_BITS(srcbpp);
	}
	while ( height-- ) {
		int n;
		for ( n = info->d_width; n > 0; --n, src += srcbpp, dst += dstbpp ) {
			Uint32 a, moved, alpha;
			RETRIEVE_RGB_PIXEL(src, srcbpp, a);
			a <<= TOP_BITS(srcbpp);
			if ( (a & keymask) == ckey )
				continue;
			if ( repeat )
				alpha = (a >> ashift & low) * repeat;
			else
				alpha = (a & mask3) << left3 >> right3;
			moved = ((a & mask0) << left0 >> right0) |
				((a & mask1) << left1 >> right1) |
				((a & mask2) << left2 >> right2) |
				alpha | set;
			STORE_PIXEL(dst, dstbpp, 0, moved);
		}
		src += info->s_skip;
		dst += info->d_skip;
	}
}

static void BlitMoves(SDL_BlitInfo *info, int keyed)
{
	static const move_func funcs[3][4] = {
		{ Move16to8, Move16to16, Move16to24, Move16to32 },
		{ Move24to8, Move24to16, Move24to24, Move24to32 },
		{ Move32to8, Move32to16, Move32to24, Move32to32 }
	};
	const SDL_PixelFormat *srcfmt = info->src, *dstfmt = info->dst;
	int srcbpp = srcfmt->BytesPerPixel, dstbpp = dstfmt->BytesPerPixel;
	int top = TOP_BITS(srcbpp);
	struct pixel_moves moves;
	move_func func = MoveAny;
	Uint32 ckey = 1, keymask = 0;

	if ( FindMoves(&moves, srcfmt, dstfmt, top) && PixelsApart(info) ) {
		func = funcs[srcbpp - 2][dstbpp - 1];
	}
	if ( keyed ) {
		/* A color with too many bits is never found */
		Uint32 color = srcfmt->colorkey & ~srcfmt->Amask;
		if ( color <= 0xffffffff >> top ) {
			ckey = color << top;
			keymask = ~srcfmt->Amask << top;
		}
	}
	func(info, &moves, ckey, keymask);
}

static void BlitNtoN(SDL_BlitInfo *info)
{
	BlitMoves(info, 0);
}

static void BlitNtoNKey(SDL_BlitInfo *info)
{
	BlitMoves(info, 1);
}

/* The same between 16-bit pixels, without a transparent color: two at a time.
   They cannot be moved to the top first: FindMoves() may not find three moves. */
static void Blit2to2(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint16 *src = (Uint16 *)info->s_pixels;
	int srcskip = info->s_skip / 2;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	/* Read the next row from memory while one is converted, if there is one */
	int srcnext = width + srcskip;
	struct pixel_moves moves;

	if ( !PixelsApart(info) ) {
		BlitNtoN(info);
		return;
	}
	FindMoves(&moves, info->src, info->dst, 0);
	moves.mask[0] *= 0x10001;
	moves.mask[1] *= 0x10001;
	moves.mask[2] *= 0x10001;
	moves.set *= 0x10001;
	{
	DECLARE_MOVES(&moves);
	while ( height-- ) {
		int n = width;
		if ( !height )
			srcnext = 0;
		while ( n > 0 ) {
			if ( n < 16 || ((uintptr_t)dst & (DCACHE_LINE_SIZE-1)) ) {
				Uint32 a = *src;
				*dst = MOVE_PIXEL(a);
				--n;
				++src;
				++dst;
			} else do {
				/* A whole cache line: no need to read what it holds */
				int k;
				__dcache_line_prepare(dst);
				__dcache_line_fetch(src + srcnext);
				for ( k = 2; k; --k, src += 8, dst += 8 ) {
					Uint32 a, b, c, d;
					__read_4_words(src, a, b, c, d);
					__word_at(dst, 0) = MOVE_PIXEL(a);
					__word_at(dst, 1) = MOVE_PIXEL(b);
					__word_at(dst, 2) = MOVE_PIXEL(c);
					__word_at(dst, 3) = MOVE_PIXEL(d);
				}
				n -= 16;
			} while ( n >= 16 );
		}
		src += srcskip;
		dst += dstskip;
	}
	}
}

/* 32-bit pixels whose red, green and blue are at the same place: only alpha
   changes */
static void Blit4to4MaskAlpha(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint32 *src = (Uint32 *)info->s_pixels;
	int srcskip = info->s_skip / 4;
	Uint32 *dst = (Uint32 *)info->d_pixels;
	int dstskip = info->d_skip / 4;
	SDL_PixelFormat *srcfmt = info->src;
	SDL_PixelFormat *dstfmt = info->dst;
	Uint32 keep = 0xffffffff, set = 0;
	/* Read the next row from memory while one is converted, if there is one */
	int srcnext = width + srcskip;
	int apart = PixelsApart(info);

	if ( dstfmt->Amask ) {
		/* RGB->RGBA, SET_ALPHA */
		set = (Uint32)(srcfmt->alpha >> dstfmt->Aloss) << dstfmt->Ashift;
	} else {
		/* RGBA->RGB, NO_ALPHA */
		keep = srcfmt->Rmask | srcfmt->Gmask | srcfmt->Bmask;
	}

	while ( height-- ) {
		int n = width;
		int head = (-(uintptr_t)dst & (DCACHE_LINE_SIZE - 1)) / 4;
		if ( !height )
			srcnext = 0;
		if ( !apart || n - head < 8 )
			head = n;
		n -= head;
		for ( ; ; ) {
			/* What is before and after the whole cache lines */
			for ( ; head > 0; --head )
				*dst++ = (*src++ & keep) | set;
			if ( !n )
				break;
			/* Whole cache lines: no need to read what they hold */
			for ( ; n >= 8; n -= 8, src += 8, dst += 8 ) {
				int k;
				__dcache_line_prepare(dst);
				__dcache_line_fetch(src + srcnext);
				for ( k = 0; k < 8; k += 4 ) {
					Uint32 a = src[k];
					Uint32 b = src[k+1];
					Uint32 c = src[k+2];
					Uint32 d = src[k+3];
					dst[k] = (a & keep) | set;
					dst[k+1] = (b & keep) | set;
					dst[k+2] = (c & keep) | set;
					dst[k+3] = (d & keep) | set;
				}
			}
			head = n;
			n = 0;
		}
		src += srcskip;
		dst += dstskip;
	}
}

/* RGB 5-6-5 --> 32-bit pixels with alpha, by the table above.  The components
   then move to their place, unless they are those of the table. */
#define RGB565_32(src, map)	(map[(src)[LO]*2] + map[(src)[HI]*2+1])
static void Blit_RGB565_32(SDL_BlitInfo *info)
{
	/* What the table gives, without alpha */
	static const SDL_PixelFormat rgb888 = {
		NULL, 24, 3, 0, 0, 0, 8, 16, 8, 0, 0,
		0xff0000, 0xff00, 0xff, 0, 0, SDL_ALPHA_OPAQUE
	};
	const Uint32 *map = RGB565_ARGB8888_LUT;
	int height = info->d_height;
	Uint8 *src = info->s_pixels;
	Uint32 *dst = (Uint32 *)info->d_pixels;
	int n, apart;

	if ( info->dst->Rmask != 0xff0000 ) {
		struct pixel_moves moves;
		FindMoves(&moves, &rgb888, info->dst, 8);
		{
		DECLARE_MOVES(&moves);
		while ( height-- ) {
			for ( n = info->d_width; n > 0; --n, src += 2 ) {
				Uint32 a = RGB565_32(src, map) << 8;
				*dst++ = MOVE_PIXEL(a);
			}
			src += info->s_skip;
			dst += info->d_skip / 4;
		}
		}
		return;
	}

	apart = PixelsApart(info);
	while ( height-- ) {
		for ( n = info->d_width; n >= 2 && apart; n -= 2, src += 4, dst += 2 ) {
			Uint32 a = src[LO], b = src[HI];
			Uint32 c = src[2+LO], d = src[2+HI];
			a = map[a*2] + map[b*2+1];
			c = map[c*2] + map[d*2+1];
			dst[0] = a;
			dst[1] = c;
		}
		for ( ; n > 0; --n, src += 2 ) {
			*dst++ = RGB565_32(src, map);
		}
		src += info->s_skip;
		dst += info->d_skip / 4;
	}
}

/* Copies 4 pixels, except those of the transparent color */
#define BLIT_2TO2_KEY_FOUR(dst, src, ckey)	\
do {						\
	Uint32 a = (src)[0];			\
	Uint32 b = (src)[1];			\
	Uint32 c = (src)[2];			\
	Uint32 d = (src)[3];			\
	STORE_KEYED((dst)[0], a, a, ckey);	\
	STORE_KEYED((dst)[1], b, b, ckey);	\
	STORE_KEYED((dst)[2], c, c, ckey);	\
	STORE_KEYED((dst)[3], d, d, ckey);	\
} while(0)

static void Blit2to2Key(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int height = info->d_height;
	Uint16 *srcp = (Uint16 *)info->s_pixels;
	int srcskip = info->s_skip;
	Uint16 *dstp = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip;
	Uint32 ckey = info->src->colorkey;
	Uint32 rgbmask = ~info->src->Amask;

	/* Set up some basic variables */
        srcskip /= 2;
        dstskip /= 2;
	ckey &= rgbmask;

	if ( info->src->Amask == 0 ) {
		int srcnext = width + srcskip, dstnext = width + dstskip;
		while ( height-- ) {
			int n = width;
			if ( !height )
				srcnext = dstnext = 0;
			for ( ; n >= 8; n -= 8, srcp += 8, dstp += 8 ) {
				__dcache_line_fetch(srcp + srcnext);
				BLIT_2TO2_KEY_FOUR(dstp, srcp, ckey);
				__dcache_line_fetch(dstp + dstnext);
				BLIT_2TO2_KEY_FOUR(dstp + 4, srcp + 4, ckey);
			}
			for ( ; n > 0; --n, ++srcp, ++dstp ) {
				Uint32 a = *srcp;
				STORE_KEYED(*dstp, a, a, ckey);
			}
			srcp += srcskip;
			dstp += dstskip;
		}
		return;
	}

	while ( height-- ) {
		DUFFS_LOOP(
		{
			if ( (*srcp & rgbmask) != ckey ) {
				*dstp = *srcp;
			}
			dstp++;
			srcp++;
		},
		width);
		srcp += srcskip;
		dstp += dstskip;
	}
}

/* Normal N to N optimized blitters */
/* One pixel with alpha, at the top of a word, on RGB 5-6-5 */
#define BLEND_2TO2(dst, s)						\
do {									\
	Uint32 _a = (s) & amask;					\
	if ( _a == amask ) {						\
		(dst) = MOVE_PIXEL(s);					\
	} else if ( _a ) {						\
		/* All the components at the same time.  1 to 14, out of 15,	\
		   become 2 to 29, out of 32. */			\
		Uint32 _s = MOVE_PIXEL(s), _d = (dst);			\
		_a = (_a >> ashift) + (_a >> ashift >> 4);		\
		_s = (_s | _s << 16) & 0x07e0f81f;			\
		_d = (_d | _d << 16) & 0x07e0f81f;			\
		_d += (_s - _d) * _a >> 5;				\
		_d &= 0x07e0f81f;					\
		(dst) = (Uint16)(_d | _d >> 16);			\
	}								\
} while(0)

/* The same for two pixels of a word: most of them are transparent or opaque, and
   so are their neighbors */
#define BLEND_2TO2_TWO(dst, s)						\
do {									\
	Uint32 _both = (s) & amasks, _first = (s) << 16;		\
	if ( _both == amasks ) {					\
		(dst)[0] = MOVE_PIXEL(_first);				\
		(dst)[1] = MOVE_PIXEL(s);				\
	} else if ( _both ) {						\
		BLEND_2TO2((dst)[0], _first);				\
		BLEND_2TO2((dst)[1], s);				\
	}								\
} while(0)

/* 16-bit pixels with 4 bits or 1 bit of alpha, to a 16-bit screen: such images
   take half the memory of 32-bit ones */
static void Blit2to2PixelAlpha(SDL_BlitInfo *info)
{
	int height = info->d_height;
	Uint16 *src = (Uint16 *)info->s_pixels;
	int srcskip = info->s_skip / 2;
	Uint16 *dst = (Uint16 *)info->d_pixels;
	int dstskip = info->d_skip / 2;
	int srcnext = info->d_width + srcskip;
	int dstnext = info->d_width + dstskip;
	Uint32 amask = info->src->Amask << 16, amasks = info->src->Amask * 0x10001;
	int ashift = info->src->Ashift + 15;
	struct pixel_moves moves;

	FindMoves(&moves, info->src, info->dst, 16);
	{
	DECLARE_MOVES(&moves);
	while ( height-- ) {
		int n = info->d_width;
		if ( !height )
			srcnext = dstnext = 0;
		while ( n > 0 ) {
			Uint32 a, b;
			if ( n >= 4 && !((uintptr_t)src & 3) ) do {
				a = __word_at(src, 0);
				b = __word_at(src, 1);
				__dcache_line_fetch(src + srcnext);
				BLEND_2TO2_TWO(dst, a);
				__dcache_line_fetch(dst + dstnext);
				BLEND_2TO2_TWO(dst + 2, b);
				n -= 4;
				src += 4;
				dst += 4;
			} while ( n >= 4 );
			if ( n <= 0 )
				break;
			a = (Uint32)*src << 16;
			BLEND_2TO2(*dst, a);
			--n;
			++src;
			++dst;
		}
		src += srcskip;
		dst += dstskip;
	}
	}
}

#if defined(MPU_JZ4740) && !defined(NO_MXU)
/*
 * The conversions of 15, 24 or 32-bit pixels to RGB 5-6-5 again, with the MXU:
 * see <dingoo/mxu.h>.  It makes whole cache lines, and 'aux_data' is the function
 * for what is around them.
 */

/* In each row there are 'head' pixels before the first whole cache line */
static __attribute__((noinline)) void ConvertWithMXU(SDL_BlitInfo *info, int head)
{
	SDL_loblit others = (SDL_loblit)info->aux_data;
	int srcbpp = info->src->BytesPerPixel;
	int red_first = info->src->Rmask & 1;	/* or blue is in the lowest bits */
	int width = info->d_width;
	int height = info->d_height;
	int srcpitch = width*srcbpp + info->s_skip;
	int dstpitch = width*2 + info->d_skip;
	int lines = (width - head) / 16;
	int tail = (width - head) % 16;
	Uint8 *src = info->s_pixels + head*srcbpp;
	Uint8 *dst = info->d_pixels + head*2;
	mxu_convert_t *convert;
	SDL_BlitInfo ends = *info;

	if ( srcbpp == 2 )
		convert = red_first ? _mxu_convert_bgr555 : _mxu_convert_rgb555;
	else if ( srcbpp == 3 )
		convert = red_first ? _mxu_convert_rgb24 : _mxu_convert_bgr24;
	else
		convert = red_first ? _mxu_convert_rgb32 : _mxu_convert_bgr32;

	if ( head ) {
		ends.d_width = head;
		ends.s_skip = srcpitch - head*srcbpp;
		ends.d_skip = dstpitch - head*2;
		others(&ends);
	}
	if ( tail ) {
		ends.s_pixels = src + 16*lines*srcbpp;
		ends.d_pixels = dst + 16*lines*2;
		ends.d_width = tail;
		ends.s_skip = srcpitch - tail*srcbpp;
		ends.d_skip = dstpitch - tail*2;
		others(&ends);
	}
	while ( height-- ) {
		/* The next row is read from memory while one is converted, if there is one */
		convert((Uint16 *)dst, src, lines, height ? srcpitch : 0, NULL);
		src += srcpitch;
		dst += dstpitch;
	}
}

static void BlitMXUto565(SDL_BlitInfo *info)
{
	int width = info->d_width;
	int srcbpp = info->src->BytesPerPixel;
	int head = (-(uintptr_t)info->d_pixels & (DCACHE_LINE_SIZE-1)) / 2;

	/* The rows must have whole lines, all at the same place, and aligned words */
	if ( width - head < 16 || ((2*width + info->d_skip) & (DCACHE_LINE_SIZE-1)) ||
	     (((uintptr_t)info->s_pixels + head*srcbpp) & 3) ||
	     ((width*srcbpp + info->s_skip) & 3) || !PixelsApart(info) ) {
		((SDL_loblit)info->aux_data)(info);
	} else {
		ConvertWithMXU(info, head);
	}
}

/* Can it be used for these formats? */
static int CanConvertWithMXU(const SDL_PixelFormat *srcfmt, const SDL_PixelFormat *dstfmt)
{
	if ( !IS_RGB565(dstfmt) || dstfmt->Amask )
		return 0;
	if ( srcfmt->BytesPerPixel == 2 ) {
		if ( srcfmt->Gmask != 0x03e0 ||
		     (srcfmt->Rmask != 0x001f && srcfmt->Bmask != 0x001f) ||
		     (srcfmt->Rmask != 0x7c00 && srcfmt->Bmask != 0x7c00) )
			return 0;
	} else if ( !Find565Blit(srcfmt, dstfmt) ) {
		return 0;
	}
	return mxu_usable();
}
#endif

struct blit_table {
	Uint32 srcR, srcG, srcB;
	int dstbpp;
	Uint32 dstR, dstG, dstB;
	Uint32 blit_features;
	void *aux_data;
	SDL_loblit blitfunc;
	enum { NO_ALPHA=1, SET_ALPHA=2, COPY_ALPHA=4 } alpha;
};
static const struct blit_table normal_blit_1[] = {
	/* Default for 8-bit RGB source, an invalid combination */
	{ 0,0,0, 0, 0,0,0, 0, NULL, NULL },
};
static const struct blit_table normal_blit_2[] = {
#if SDL_HERMES_BLITTERS
    { 0x0000F800,0x000007E0,0x0000001F, 2, 0x0000001F,0x000007E0,0x0000F800,
      0, ConvertX86p16_16BGR565, ConvertX86, NO_ALPHA },
    { 0x0000F800,0x000007E0,0x0000001F, 2, 0x00007C00,0x000003E0,0x0000001F,
      0, ConvertX86p16_16RGB555, ConvertX86, NO_ALPHA },
    { 0x0000F800,0x000007E0,0x0000001F, 2, 0x0000001F,0x000003E0,0x00007C00,
      0, ConvertX86p16_16BGR555, ConvertX86, NO_ALPHA },
#elif SDL_ALTIVEC_BLITTERS
    /* has-altivec */
    { 0x0000F800,0x000007E0,0x0000001F, 4, 0x00000000,0x00000000,0x00000000,
      2, NULL, Blit_RGB565_32Altivec, NO_ALPHA | COPY_ALPHA | SET_ALPHA },
    { 0x00007C00,0x000003E0,0x0000001F, 4, 0x00000000,0x00000000,0x00000000,
      2, NULL, Blit_RGB555_32Altivec, NO_ALPHA | COPY_ALPHA | SET_ALPHA },
#endif
    { 0x0000F800,0x000007E0,0x0000001F, 4, 0x00FF0000,0x0000FF00,0x000000FF,
      0, NULL, Blit_RGB565_32, SET_ALPHA },
    { 0x0000F800,0x000007E0,0x0000001F, 4, 0x000000FF,0x0000FF00,0x00FF0000,
      0, NULL, Blit_RGB565_32, SET_ALPHA },
    { 0x0000F800,0x000007E0,0x0000001F, 4, 0xFF000000,0x00FF0000,0x0000FF00,
      0, NULL, Blit_RGB565_32, SET_ALPHA },
    { 0x0000F800,0x000007E0,0x0000001F, 4, 0x0000FF00,0x00FF0000,0xFF000000,
      0, NULL, Blit_RGB565_32, SET_ALPHA },

    /* Default for 16-bit RGB source, used if no other blitter matches */
    { 0,0,0, 0, 0,0,0, 0, NULL, BlitNtoN, 0 }
};
static const struct blit_table normal_blit_3[] = {
	/* Default for 24-bit RGB source */
    { 0,0,0, 0, 0,0,0, 0, NULL, BlitNtoN, 0 }
};
static const struct blit_table normal_blit_4[] = {
#if SDL_HERMES_BLITTERS
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000F800,0x000007E0,0x0000001F,
      1, ConvertMMXpII32_16RGB565, ConvertMMX, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000F800,0x000007E0,0x0000001F,
      0, ConvertX86p32_16RGB565, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000001F,0x000007E0,0x0000F800,
      1, ConvertMMXpII32_16BGR565, ConvertMMX, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000001F,0x000007E0,0x0000F800,
      0, ConvertX86p32_16BGR565, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x00007C00,0x000003E0,0x0000001F,
      1, ConvertMMXpII32_16RGB555, ConvertMMX, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x00007C00,0x000003E0,0x0000001F,
      0, ConvertX86p32_16RGB555, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000001F,0x000003E0,0x00007C00,
      1, ConvertMMXpII32_16BGR555, ConvertMMX, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 2, 0x0000001F,0x000003E0,0x00007C00,
      0, ConvertX86p32_16BGR555, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 3, 0x00FF0000,0x0000FF00,0x000000FF,
      1, ConvertMMXpII32_24RGB888, ConvertMMX, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 3, 0x00FF0000,0x0000FF00,0x000000FF,
      0, ConvertX86p32_24RGB888, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 3, 0x000000FF,0x0000FF00,0x00FF0000,
      0, ConvertX86p32_24BGR888, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 4, 0x000000FF,0x0000FF00,0x00FF0000,
      0, ConvertX86p32_32BGR888, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 4, 0xFF000000,0x00FF0000,0x0000FF00,
      0, ConvertX86p32_32RGBA888, ConvertX86, NO_ALPHA },
    { 0x00FF0000,0x0000FF00,0x000000FF, 4, 0x0000FF00,0x00FF0000,0xFF000000,
      0, ConvertX86p32_32BGRA888, ConvertX86, NO_ALPHA },
#else
#if SDL_ALTIVEC_BLITTERS
    /* has-altivec | dont-use-prefetch */
    { 0x00000000,0x00000000,0x00000000, 4, 0x00000000,0x00000000,0x00000000,
      6, NULL, ConvertAltivec32to32_noprefetch, NO_ALPHA | COPY_ALPHA | SET_ALPHA },
    /* has-altivec */
    { 0x00000000,0x00000000,0x00000000, 4, 0x00000000,0x00000000,0x00000000,
      2, NULL, ConvertAltivec32to32_prefetch, NO_ALPHA | COPY_ALPHA | SET_ALPHA },
    /* has-altivec */
    { 0x00000000,0x00000000,0x00000000, 2, 0x0000F800,0x000007E0,0x0000001F,
      2, NULL, Blit_RGB888_RGB565Altivec, NO_ALPHA },
#endif
#endif
	/* Default for 32-bit RGB source, used if no other blitter matches */
	{ 0,0,0, 0, 0,0,0, 0, NULL, BlitNtoN, 0 }
};
static const struct blit_table *normal_blit[] = {
	normal_blit_1, normal_blit_2, normal_blit_3, normal_blit_4
};

/* Mask matches table, or table entry is zero */
#define MASKOK(x, y) (((x) == (y)) || ((y) == 0x00000000))

SDL_loblit SDL_CalculateBlitN(SDL_Surface *surface, int blit_index)
{
	struct private_swaccel *sdata;
	SDL_PixelFormat *srcfmt;
	SDL_PixelFormat *dstfmt;
	const struct blit_table *table;
	int which;
	struct pixel_moves moves;
	SDL_loblit blitfun;

	/* Set up data for choosing the blit */
	sdata = surface->map->sw_data;
	srcfmt = surface->format;
	dstfmt = surface->map->dst->format;

	if ( blit_index & 2 ) {
	        /* alpha or alpha+colorkey */
	        if ( srcfmt->BytesPerPixel == 2 &&
		     (srcfmt->Aloss == 4 || srcfmt->Aloss == 7) &&
		     srcfmt->Amask <= 0xffff &&
		     dstfmt->BytesPerPixel == 2 && dstfmt->Gmask == 0x7e0 &&
		     FindMoves(&moves, srcfmt, dstfmt, 16) ) {
			return Blit2to2PixelAlpha;
		}
	        return SDL_CalculateAlphaBlit(surface, blit_index);
	}

	/* We don't support destinations less than 8-bits */
	if ( dstfmt->BitsPerPixel < 8 ) {
		return(NULL);
	}
	
	if(blit_index == 1) {
	    /* colorkey blit: Here we don't have too many options, mostly
	       because RLE is the preferred fast way to deal with this.
	       If a particular case turns out to be useful we'll add it. */

	    if(srcfmt->BytesPerPixel == 2
	       && surface->map->identity)
		return Blit2to2Key;
	    else {
#if SDL_ALTIVEC_BLITTERS
        if((srcfmt->BytesPerPixel == 4) && (dstfmt->BytesPerPixel == 4) && SDL_HasAltiVec()) {
            return Blit32to32KeyAltivec;
        } else
#endif

		return BlitNtoNKey;
	    }
	}

	blitfun = NULL;
	if ( dstfmt->BitsPerPixel == 8 ) {
		/* We assume 8-bit destinations are palettized */
		blitfun = BlitNtoN;
	} else {
		/* Now the meat, choose the blitter we want */
		int a_need = NO_ALPHA;
		if(dstfmt->Amask)
		    a_need = srcfmt->Amask ? COPY_ALPHA : SET_ALPHA;
		table = normal_blit[srcfmt->BytesPerPixel-1];
		for ( which=0; table[which].dstbpp; ++which ) {
			if ( MASKOK(srcfmt->Rmask, table[which].srcR) &&
			    MASKOK(srcfmt->Gmask, table[which].srcG) &&
			    MASKOK(srcfmt->Bmask, table[which].srcB) &&
			    MASKOK(dstfmt->Rmask, table[which].dstR) &&
			    MASKOK(dstfmt->Gmask, table[which].dstG) &&
			    MASKOK(dstfmt->Bmask, table[which].dstB) &&
			    dstfmt->BytesPerPixel == table[which].dstbpp &&
			    (a_need & table[which].alpha) == a_need &&
			    ((table[which].blit_features & GetBlitFeatures()) == table[which].blit_features) )
				break;
		}
		sdata->aux_data = table[which].aux_data;
		blitfun = table[which].blitfunc;

		if(blitfun == BlitNtoN) {  /* default C fallback catch-all */
			/* Fastpath C fallback: 32bit RGB<->RGBA blit with matching RGB */
			if ( srcfmt->BytesPerPixel == 4 && dstfmt->BytesPerPixel == 4 &&
			     srcfmt->Rmask == dstfmt->Rmask &&
			     srcfmt->Gmask == dstfmt->Gmask &&
			     srcfmt->Bmask == dstfmt->Bmask ) {
				blitfun = Blit4to4MaskAlpha;
			} else if ( Find565Blit(srcfmt, dstfmt) ) {
				blitfun = Find565Blit(srcfmt, dstfmt);
			} else if ( srcfmt->BytesPerPixel == 2 &&
				    dstfmt->BytesPerPixel == 2 &&
				    FindMoves(&moves, srcfmt, dstfmt, 0) ) {
				blitfun = Blit2to2;
			}
#if defined(MPU_JZ4740) && !defined(NO_MXU)
			if ( CanConvertWithMXU(srcfmt, dstfmt) ) {
				sdata->aux_data = (void *)blitfun;
				blitfun = BlitMXUto565;
			}
#endif
		}
	}

#ifdef DEBUG_ASM
#if SDL_HERMES_BLITTERS
	if ( blitfun == ConvertMMX )
		fprintf(stderr, "Using mmx blit\n");
	else
	if ( blitfun == ConvertX86 )
		fprintf(stderr, "Using asm blit\n");
	else
#endif
	if ( blitfun == BlitNtoN )
		fprintf(stderr, "Using C blit\n");
	else
		fprintf(stderr, "Using optimized C blit\n");
#endif /* DEBUG_ASM */

	return(blitfun);
}
