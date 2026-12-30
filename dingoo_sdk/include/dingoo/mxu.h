#ifndef __dingoo_mxu_h__
#define __dingoo_mxu_h__

// The MXU of the JZ4740: instructions which work on the two halves or on the four bytes of a word at once, with registers of
// their own. No compiler knows them. These macros write them in the files .S, and in the asm statements of the files .c:
//
//	S32LDD	xr1, $5, 0			// xr1 = the word at $5
//	Q16ADD	xr1, xr1, xr2, xr0, AA, WW	// adds the halves of xr2 to its own
//
// Names and operands are the ones of the manufacturer, see dingoo/jz_mxu.h. Its manual, "SIMD/DSP Instruction Set", tells what
// each instruction does, and bench/mipsim.c gives the same results. These are the 58 instructions that the JZ4740 has: the ones
// that the manual marks with *1 only exist in later processors.
//
// - The registers are xr1 to xr15. xr0 is always 0, and what is written to it is lost. xr16 holds the settings.
// - An instruction waits for the results that it needs. The one of a product (D16MUL, Q8MAC, S16MAD...) comes after 3 cycles,
//   the one of S32LDD, S32I2M, S32MAX, D16MIN, D32ACC, Q16ACC, Q8ACCE or Q8SAD after 2, the one of S32M2I after 4, and the other
//   ones after 1. A product can start at each cycle, while mul can only do so every 4 cycles.
// - An instruction which gives two results needs two registers for them: a and d must not be the same, but for xr0.
// - Don't write an MXU instruction right after a branch: the programs of the manufacturer never do.
// - The compiler doesn't know that these registers exist, and any function may change them: SDL_MixAudio() does. A computation
//   must not leave a value in them while it calls something else. The other tasks don't matter, see mxu_usable().
// - Bit 0 of xr16 has to stay at 1: it turns the unit on, and the firmware reads the registers at each interrupt. When bit 1 is
//   1, D16MULF and D16MACF round to the nearest number: a half goes to the even one, or always up when bit 2 is 1. The firmware
//   sets xr16 to 3, but D32ADD may leave its carries in the two highest bits: never compare the whole value.
//
// They are worth it for a computation on pixels or on sounds. Copying or filling already goes as fast as the memory does. With a
// whole image, the order of what is asked to the cache matters as much as the instructions: first reserve the line that is going
// to be written (pref 30), and only then ask for the ones to read in advance (pref 4), each one far from the other ones.

#ifndef __ASSEMBLER__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

// Can this program use the MXU? The firmware has to give each task a unit which is turned on, and to keep its registers while
// other tasks and interrupts run: the ten versions which have been read do, from 1.01 to 1.22. The first call checks it with a
// small task, in about 10 ms; the next ones only return the answer. Compile the library c with -DNO_MXU, and it is always false.
// Compile all the libraries with it, and an application which draws takes 7 to 11 KB less.
#if defined(MPU_JZ4740) && !defined(NO_MXU)
extern bool mxu_usable();
#else
#define mxu_usable() false
#endif

// What several libraries use, for code which knows that the MXU is usable. The addresses are multiples of 4, and the counts are
// not 0.

// Adds 16 * inLines samples to the ones of ioDest, and keeps the sums within 16 bits.
extern void _mxu_add_s16(int16_t* ioDest, const int16_t* inSrc, uint32_t inLines);
// Same thing with inSrc * inVolume / 128, rounded towards 0. inVolume goes from 0 to 128.
extern void _mxu_mix_s16(int16_t* ioDest, const int16_t* inSrc, uint32_t inLines, uint32_t inVolume);

// Blends inCount RGB565 pixels, a multiple of 4, with the ones of ioDest: each component becomes ((inSrc * inLevel) + (ioDest *
// (32 - inLevel))) / 32, rounded down. inLevel goes from 0 to 32, and inSrc is any even address. The pixels which are inDestNext
// and inSrcNext bytes further are read from memory meanwhile.
extern void _mxu_blend_rgb565(uint16_t* ioDest, const uint16_t* inSrc, uint32_t inCount, uint32_t inLevel, int32_t inDestNext, int32_t inSrcNext);

// Makes 16 * inBlocks RGB565 pixels. outDest is a multiple of 32: these pixels fill lines of the cache. The ones which are inNext
// bytes further in the image are read from memory meanwhile: the next line, or 0 if there is none.
typedef void mxu_convert_t(uint16_t* outDest, const void* inSrc, uint32_t inBlocks, int32_t inNext, const uint32_t* inColors);
// - rgb24, rgb32: the first byte of a pixel is red, and the third one is blue. bgr24, bgr32: the opposite.
extern mxu_convert_t _mxu_convert_rgb24, _mxu_convert_bgr24, _mxu_convert_rgb32, _mxu_convert_bgr32;
// - rgba5551: red is in the high bits. The highest bit of green becomes the lowest one too.
// - rgb555, bgr555: blue or red is in the low bits, and the highest one is not used. The lowest bit of green becomes 0.
extern mxu_convert_t _mxu_convert_rgba5551, _mxu_convert_rgb555, _mxu_convert_bgr555;
// - clut8: each byte is the number of a color, of any format of 16 bits, and inSrc is any address. inColors comes from
//   _mxu_convert_colors(). The other functions don't use it.
extern mxu_convert_t _mxu_convert_clut8;
// Makes 256 words, each of them with a color of the palette twice. outColors is a multiple of 32.
extern void _mxu_convert_colors(uint32_t* outColors, const uint16_t* inPalette);

#ifdef __cplusplus
}
#endif

#endif

#if defined(MPU_JZ4740) || defined(__mips__)

// Below, a, b, c and d are xra, xrb, xrc and xrd in the manual. The first operation gives a, the second one gives d.
// \e: AA, AS, SA or SS, to add or to subtract in each of them. S16MAD, which has a single one, takes A or S.
// \o: WW, LW, HW or XW, for the halves of b that go with the high and the low half of c: both, low, high or crossed. S16MAD
// takes HH, LL, HL or LH.
#ifdef __ASSEMBLER__

	.irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
	.Lmxu_xr\n = \n
	.endr
	.irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
	.Lmxu_$\n = \n
	.endr
	.Lmxu_$zero = 0; .Lmxu_$at = 1; .Lmxu_$v0 = 2; .Lmxu_$v1 = 3; .Lmxu_$a0 = 4; .Lmxu_$a1 = 5
	.Lmxu_$a2 = 6; .Lmxu_$a3 = 7; .Lmxu_$t0 = 8; .Lmxu_$t1 = 9; .Lmxu_$t2 = 10; .Lmxu_$t3 = 11
	.Lmxu_$t4 = 12; .Lmxu_$t5 = 13; .Lmxu_$t6 = 14; .Lmxu_$t7 = 15; .Lmxu_$s0 = 16; .Lmxu_$s1 = 17
	.Lmxu_$s2 = 18; .Lmxu_$s3 = 19; .Lmxu_$s4 = 20; .Lmxu_$s5 = 21; .Lmxu_$s6 = 22; .Lmxu_$s7 = 23
	.Lmxu_$t8 = 24; .Lmxu_$t9 = 25; .Lmxu_$k0 = 26; .Lmxu_$k1 = 27; .Lmxu_$gp = 28; .Lmxu_$sp = 29
	.Lmxu_$fp = 30; .Lmxu_$s8 = 30; .Lmxu_$ra = 31
	.Lmxu_WW = 0; .Lmxu_LW = 1; .Lmxu_HW = 2; .Lmxu_XW = 3; .Lmxu_AA = 0; .Lmxu_AS = 1
	.Lmxu_SA = 2; .Lmxu_SS = 3
	.Lmxu_ptn0 = 0; .Lmxu_ptn1 = 1; .Lmxu_ptn2 = 2; .Lmxu_ptn3 = 3
	.Lmxu_1A = 0; .Lmxu_1S = 1; .Lmxu_1HH = 0; .Lmxu_1LL = 1; .Lmxu_1HL = 2; .Lmxu_1LH = 3

// Memory. The address, a multiple of 4, is \base + \offset, a multiple of 4 from -2048 to 2044, or \base + (\index << \n), where
// \n is 0, 1 or 2. S32LDI, S32SDI, S32LDIV and S32SDIV leave this address in \base.
	.macro	S32LDD a, base, offset
	.word	0x70000010 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | ((\offset) & 0xffc) << 8
	.endm
	.macro	S32STD a, base, offset
	.word	0x70000011 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | ((\offset) & 0xffc) << 8
	.endm
	.macro	S32LDI a, base, offset
	.word	0x70000014 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | ((\offset) & 0xffc) << 8
	.endm
	.macro	S32SDI a, base, offset
	.word	0x70000015 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | ((\offset) & 0xffc) << 8
	.endm
	.macro	S32LDDV a, base, index, n
	.word	0x70000012 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | .Lmxu_\index << 16 | (\n) << 14
	.endm
	.macro	S32STDV a, base, index, n
	.word	0x70000013 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | .Lmxu_\index << 16 | (\n) << 14
	.endm
	.macro	S32LDIV a, base, index, n
	.word	0x70000016 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | .Lmxu_\index << 16 | (\n) << 14
	.endm
	.macro	S32SDIV a, base, index, n
	.word	0x70000017 | .Lmxu_\a << 6 | .Lmxu_\base << 21 | .Lmxu_\index << 16 | (\n) << 14
	.endm

// From and to an ordinary register. \a may be xr16.
	.macro	S32I2M a, r
	.word	0x7000002f | .Lmxu_\a << 6 | .Lmxu_\r << 16
	.endm
	.macro	S32M2I a, r
	.word	0x7000002e | .Lmxu_\a << 6 | .Lmxu_\r << 16
	.endm

// Products of 16-bit halves, with their sign. \o tells which halves of \b go with the high and with the low half of \c.
	.macro	D16MUL a, b, c, d, o
	.word	0x70000008 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\o << 22
	.endm
	.macro	D16MULF a, b, c, o
	.word	0x70000009 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\o << 22
	.endm
	.macro	D16MAC a, b, c, d, e, o
	.word	0x7000000a | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24 | .Lmxu_\o << 22
	.endm
	.macro	D16MACF a, b, c, d, e, o
	.word	0x7000000b | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24 | .Lmxu_\o << 22
	.endm
	.macro	D16MADL a, b, c, d, e, o
	.word	0x7000000c | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24 | .Lmxu_\o << 22
	.endm
	.macro	S16MAD a, b, c, d, e, o
	.word	0x7000000d | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_1\e << 24 | .Lmxu_1\o << 22
	.endm

// Products of bytes, without sign.
	.macro	Q8MUL a, b, c, d
	.word	0x70000038 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18
	.endm
	.macro	Q8MAC a, b, c, d, e
	.word	0x7000003a | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm
	.macro	Q8MADL a, b, c, d, e
	.word	0x7000003c | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm

// Additions and subtractions, as \e tells. ACC: added to what \a and \d hold.
	.macro	D32ADD a, b, c, d, e
	.word	0x70000018 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm
	.macro	D32ACC a, b, c, d, e
	.word	0x70000019 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm
	.macro	Q16ADD a, b, c, d, e, o
	.word	0x7000000e | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24 | .Lmxu_\o << 22
	.endm
	.macro	Q16ACC a, b, c, d, e
	.word	0x7000001b | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm
	.macro	Q8ADD a, b, c, e
	.word	0x70000006 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 7 << 18 | .Lmxu_\e << 24
	.endm
	.macro	Q8ADDE a, b, c, d, e
	.word	0x7000001c | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm
	.macro	Q8ACCE a, b, c, d, e
	.word	0x7000001d | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\e << 24
	.endm

// Comparisons, averages, signs and saturation.
	.macro	S32MAX a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 0 << 18
	.endm
	.macro	S32MIN a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 1 << 18
	.endm
	.macro	D16MAX a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 2 << 18
	.endm
	.macro	D16MIN a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 3 << 18
	.endm
	.macro	Q8MAX a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 4 << 18
	.endm
	.macro	Q8MIN a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 5 << 18
	.endm
	.macro	Q8SLT a, b, c
	.word	0x70000003 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 6 << 18
	.endm
	.macro	D16AVG a, b, c
	.word	0x70000006 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 2 << 18
	.endm
	.macro	D16AVGR a, b, c
	.word	0x70000006 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 3 << 18
	.endm
	.macro	Q8AVG a, b, c
	.word	0x70000006 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 4 << 18
	.endm
	.macro	Q8AVGR a, b, c
	.word	0x70000006 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 5 << 18
	.endm
	.macro	S32CPS a, b, c
	.word	0x70000007 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 0 << 18
	.endm
	.macro	D16CPS a, b, c
	.word	0x70000007 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 2 << 18
	.endm
	.macro	Q8ABD a, b, c
	.word	0x70000007 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 4 << 18
	.endm
	.macro	Q16SAT a, b, c
	.word	0x70000007 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 6 << 18
	.endm
	.macro	Q8SAD a, b, c, d
	.word	0x7000003e | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18
	.endm

// Shifts by \n, from 0 to 15, or by the value of \r: SLL to the left, SLR to the right, SAR to the right with the sign.
	.macro	D32SLL a, b, c, d, n
	.word	0x70000030 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	D32SLR a, b, c, d, n
	.word	0x70000031 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	D32SAR a, b, c, d, n
	.word	0x70000033 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	Q16SLL a, b, c, d, n
	.word	0x70000034 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	Q16SLR a, b, c, d, n
	.word	0x70000035 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	Q16SAR a, b, c, d, n
	.word	0x70000037 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | (\n) << 22
	.endm
	.macro	D32SLLV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 0 << 18 | .Lmxu_\r << 21
	.endm
	.macro	D32SLRV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 1 << 18 | .Lmxu_\r << 21
	.endm
	.macro	D32SARV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 3 << 18 | .Lmxu_\r << 21
	.endm
	.macro	Q16SLLV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 4 << 18 | .Lmxu_\r << 21
	.endm
	.macro	Q16SLRV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 5 << 18 | .Lmxu_\r << 21
	.endm
	.macro	Q16SARV a, d, r
	.word	0x70000036 | .Lmxu_\a << 10 | .Lmxu_\d << 14 | 7 << 18 | .Lmxu_\r << 21
	.endm
	.macro	D32SARL a, b, c, n
	.word	0x70000032 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | (\n) << 22
	.endm
	.macro	D32SARW a, b, c, r
	.word	0x70000027 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\r << 21
	.endm

// Bytes in another order.
	.macro	S32SFL a, b, c, d, n
	.word	0x7000003d | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | .Lmxu_\d << 18 | .Lmxu_\n << 24
	.endm
	.macro	S32ALN a, b, c, r
	.word	0x70000027 | .Lmxu_\a << 6 | .Lmxu_\b << 10 | .Lmxu_\c << 14 | 1 << 18 | .Lmxu_\r << 21
	.endm

#else

// The same ones, for the compiler.
__asm__(
	".irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16\n"
	".Lmxu_xr\\n = \\n\n"
	".endr\n"
	".irp n, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31\n"
	".Lmxu_$\\n = \\n\n"
	".endr\n"
	".Lmxu_$zero = 0; .Lmxu_$at = 1; .Lmxu_$v0 = 2; .Lmxu_$v1 = 3; .Lmxu_$a0 = 4; .Lmxu_$a1 = 5\n"
	".Lmxu_$a2 = 6; .Lmxu_$a3 = 7; .Lmxu_$t0 = 8; .Lmxu_$t1 = 9; .Lmxu_$t2 = 10; .Lmxu_$t3 = 11\n"
	".Lmxu_$t4 = 12; .Lmxu_$t5 = 13; .Lmxu_$t6 = 14; .Lmxu_$t7 = 15; .Lmxu_$s0 = 16; .Lmxu_$s1 = 17\n"
	".Lmxu_$s2 = 18; .Lmxu_$s3 = 19; .Lmxu_$s4 = 20; .Lmxu_$s5 = 21; .Lmxu_$s6 = 22; .Lmxu_$s7 = 23\n"
	".Lmxu_$t8 = 24; .Lmxu_$t9 = 25; .Lmxu_$k0 = 26; .Lmxu_$k1 = 27; .Lmxu_$gp = 28; .Lmxu_$sp = 29\n"
	".Lmxu_$fp = 30; .Lmxu_$s8 = 30; .Lmxu_$ra = 31\n"
	".Lmxu_WW = 0; .Lmxu_LW = 1; .Lmxu_HW = 2; .Lmxu_XW = 3; .Lmxu_AA = 0; .Lmxu_AS = 1\n"
	".Lmxu_SA = 2; .Lmxu_SS = 3\n"
	".Lmxu_ptn0 = 0; .Lmxu_ptn1 = 1; .Lmxu_ptn2 = 2; .Lmxu_ptn3 = 3\n"
	".Lmxu_1A = 0; .Lmxu_1S = 1; .Lmxu_1HH = 0; .Lmxu_1LL = 1; .Lmxu_1HL = 2; .Lmxu_1LH = 3\n"
	".macro S32LDD a, base, offset\n .word 0x70000010 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | ((\\offset) & 0xffc) << 8\n.endm\n"
	".macro S32STD a, base, offset\n .word 0x70000011 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | ((\\offset) & 0xffc) << 8\n.endm\n"
	".macro S32LDI a, base, offset\n .word 0x70000014 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | ((\\offset) & 0xffc) << 8\n.endm\n"
	".macro S32SDI a, base, offset\n .word 0x70000015 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | ((\\offset) & 0xffc) << 8\n.endm\n"
	".macro S32LDDV a, base, index, n\n .word 0x70000012 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | .Lmxu_\\index << 16 | (\\n) << 14\n.endm\n"
	".macro S32STDV a, base, index, n\n .word 0x70000013 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | .Lmxu_\\index << 16 | (\\n) << 14\n.endm\n"
	".macro S32LDIV a, base, index, n\n .word 0x70000016 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | .Lmxu_\\index << 16 | (\\n) << 14\n.endm\n"
	".macro S32SDIV a, base, index, n\n .word 0x70000017 | .Lmxu_\\a << 6 | .Lmxu_\\base << 21 | .Lmxu_\\index << 16 | (\\n) << 14\n.endm\n"
	".macro S32I2M a, r\n .word 0x7000002f | .Lmxu_\\a << 6 | .Lmxu_\\r << 16\n.endm\n"
	".macro S32M2I a, r\n .word 0x7000002e | .Lmxu_\\a << 6 | .Lmxu_\\r << 16\n.endm\n"
	".macro D16MUL a, b, c, d, o\n .word 0x70000008 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\o << 22\n.endm\n"
	".macro D16MULF a, b, c, o\n .word 0x70000009 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\o << 22\n.endm\n"
	".macro D16MAC a, b, c, d, e, o\n .word 0x7000000a | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24 | .Lmxu_\\o << 22\n.endm\n"
	".macro D16MACF a, b, c, d, e, o\n .word 0x7000000b | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24 | .Lmxu_\\o << 22\n.endm\n"
	".macro D16MADL a, b, c, d, e, o\n .word 0x7000000c | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24 | .Lmxu_\\o << 22\n.endm\n"
	".macro S16MAD a, b, c, d, e, o\n .word 0x7000000d | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_1\\e << 24 | .Lmxu_1\\o << 22\n.endm\n"
	".macro Q8MUL a, b, c, d\n .word 0x70000038 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18\n.endm\n"
	".macro Q8MAC a, b, c, d, e\n .word 0x7000003a | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro Q8MADL a, b, c, d, e\n .word 0x7000003c | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro D32ADD a, b, c, d, e\n .word 0x70000018 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro D32ACC a, b, c, d, e\n .word 0x70000019 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro Q16ADD a, b, c, d, e, o\n .word 0x7000000e | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24 | .Lmxu_\\o << 22\n.endm\n"
	".macro Q16ACC a, b, c, d, e\n .word 0x7000001b | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro Q8ADD a, b, c, e\n .word 0x70000006 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 7 << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro Q8ADDE a, b, c, d, e\n .word 0x7000001c | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro Q8ACCE a, b, c, d, e\n .word 0x7000001d | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\e << 24\n.endm\n"
	".macro S32MAX a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 0 << 18\n.endm\n"
	".macro S32MIN a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 1 << 18\n.endm\n"
	".macro D16MAX a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 2 << 18\n.endm\n"
	".macro D16MIN a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 3 << 18\n.endm\n"
	".macro Q8MAX a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 4 << 18\n.endm\n"
	".macro Q8MIN a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 5 << 18\n.endm\n"
	".macro Q8SLT a, b, c\n .word 0x70000003 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 6 << 18\n.endm\n"
	".macro D16AVG a, b, c\n .word 0x70000006 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 2 << 18\n.endm\n"
	".macro D16AVGR a, b, c\n .word 0x70000006 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 3 << 18\n.endm\n"
	".macro Q8AVG a, b, c\n .word 0x70000006 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 4 << 18\n.endm\n"
	".macro Q8AVGR a, b, c\n .word 0x70000006 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 5 << 18\n.endm\n"
	".macro S32CPS a, b, c\n .word 0x70000007 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 0 << 18\n.endm\n"
	".macro D16CPS a, b, c\n .word 0x70000007 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 2 << 18\n.endm\n"
	".macro Q8ABD a, b, c\n .word 0x70000007 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 4 << 18\n.endm\n"
	".macro Q16SAT a, b, c\n .word 0x70000007 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 6 << 18\n.endm\n"
	".macro Q8SAD a, b, c, d\n .word 0x7000003e | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18\n.endm\n"
	".macro D32SLL a, b, c, d, n\n .word 0x70000030 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro D32SLR a, b, c, d, n\n .word 0x70000031 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro D32SAR a, b, c, d, n\n .word 0x70000033 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro Q16SLL a, b, c, d, n\n .word 0x70000034 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro Q16SLR a, b, c, d, n\n .word 0x70000035 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro Q16SAR a, b, c, d, n\n .word 0x70000037 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | (\\n) << 22\n.endm\n"
	".macro D32SLLV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 0 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro D32SLRV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 1 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro D32SARV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 3 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro Q16SLLV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 4 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro Q16SLRV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 5 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro Q16SARV a, d, r\n .word 0x70000036 | .Lmxu_\\a << 10 | .Lmxu_\\d << 14 | 7 << 18 | .Lmxu_\\r << 21\n.endm\n"
	".macro D32SARL a, b, c, n\n .word 0x70000032 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | (\\n) << 22\n.endm\n"
	".macro D32SARW a, b, c, r\n .word 0x70000027 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\r << 21\n.endm\n"
	".macro S32SFL a, b, c, d, n\n .word 0x7000003d | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | .Lmxu_\\d << 18 | .Lmxu_\\n << 24\n.endm\n"
	".macro S32ALN a, b, c, r\n .word 0x70000027 | .Lmxu_\\a << 6 | .Lmxu_\\b << 10 | .Lmxu_\\c << 14 | 1 << 18 | .Lmxu_\\r << 21\n.endm\n");

#endif

#endif

#endif
