// Draws the lines of a triangle with a texture and a depth test: what most of the time of a 3D application is spent in. Same
// result as _fgl_raster_dw_dt_tn() of render.c, see there.
//
// A pixel is either behind what is already drawn or drawn, and there is a loop for each. What has to be loaded in advance is
// always inside of the line.
#ifdef MPU_JZ4740

#ifdef NO_PREF4
	#define load_ahead(address) nop
#else
	#define load_ahead(address) pref 4, address
#endif

	.text
	.set	noreorder
	.set	noat

// _fgl_lines_t
#define LEFT(a)		(4 * (a))
#define RIGHT(a)	(28 + (4 * (a)))
#define STEP_LEFT(a)	(56 + (4 * (a)))
#define STEP_RIGHT(a)	(84 + (4 * (a)))
#define LINES_ROW	112
#define LINES_PITCH	116
#define LINES_DEPTH	120
#define LINES_CLIP	124
#define LINES_DATA	128
#define LINES_WIDTH	132

// For all of the lines.
#define LINES	$4
#define COUNT	$5
#define X0	$16
#define X0_STEP	$17
#define X1	$18
#define X1_STEP	$19
#define ROW	$20
#define DEPTH	$21	// From a pixel to its depth.
#define CLIP	$22
#define INVERSE	$23
#define PITCH	$30
#define DATA	$14
#define WIDTH	$15

// For a line.
#define PD	$6	// Depth of the pixel.
#define PC	$7	// Color of the pixel.
#define END	$2	// Where PD ends.
#define STOP	$3	// Where PD stops, before the end, to load what comes next.
#define Z	$8
#define DZ	$9
#define U	$10
#define DU	$11
#define V	$12
#define DV	$13

#define A	$24
#define T	$25
#define C	$1
#define H	$31

// Goes to the next line, and leaves what the current one starts with in Z, U, V and changes by in DZ, DU, DV.
	.macro	advance
	lw	Z, LEFT(1)(LINES)
	lw	DZ, RIGHT(1)(LINES)
	lw	U, LEFT(2)(LINES)
	lw	DU, RIGHT(2)(LINES)
	lw	V, LEFT(3)(LINES)
	lw	DV, RIGHT(3)(LINES)
	lw	A, STEP_LEFT(1)(LINES)
	lw	T, STEP_RIGHT(1)(LINES)
	lw	C, STEP_LEFT(2)(LINES)
	lw	H, STEP_RIGHT(2)(LINES)
	addu	A, A, Z
	addu	T, T, DZ
	sw	A, LEFT(1)(LINES)
	sw	T, RIGHT(1)(LINES)
	lw	A, STEP_LEFT(3)(LINES)
	lw	T, STEP_RIGHT(3)(LINES)
	addu	C, C, U
	addu	H, H, DU
	sw	C, LEFT(2)(LINES)
	sw	H, RIGHT(2)(LINES)
	addu	A, A, V
	addu	T, T, DV
	sw	A, LEFT(3)(LINES)
	sw	T, RIGHT(3)(LINES)
	.endm

// void _fgl_raster_dw_dt_tn(_fgl_lines_t* ioLines, int32_t inCount);
	.globl	_fgl_raster_dw_dt_tn
	.type	_fgl_raster_dw_dt_tn, @function
	.ent	_fgl_raster_dw_dt_tn
_fgl_raster_dw_dt_tn:
	.frame	$29, 56, $31
	.mask	0xC0FF0000, -4
	addiu	$29, $29, -56
	sw	$31, 52($29)
	sw	$30, 48($29)
	sw	$23, 44($29)
	sw	$22, 40($29)
	sw	$21, 36($29)
	sw	$20, 32($29)
	sw	$19, 28($29)
	sw	$18, 24($29)
	sw	$17, 20($29)
	sw	$16, 16($29)
	lw	X0, LEFT(0)(LINES)
	lw	X1, RIGHT(0)(LINES)
	lw	X0_STEP, STEP_LEFT(0)(LINES)
	lw	X1_STEP, STEP_RIGHT(0)(LINES)
	lw	ROW, LINES_ROW(LINES)
	lw	DEPTH, LINES_DEPTH(LINES)
	jal	.Lconstants
	 nop
	b	.Lline
	 nop

.Lempty:
	advance
	addu	ROW, ROW, PITCH
.Lnext:
	addiu	COUNT, COUNT, -1
	beqz	COUNT, .Lreturn
	 nop
.Lline:
	sra	PC, X0, 16
	sra	END, X1, 16
	subu	STOP, END, PC		// Pixels of the line, out of the image or not.
	addu	X0, X0, X0_STEP
	slt	T, CLIP, END
	movn	END, CLIP, T
	bltz	PC, .Lleft
	 addu	X1, X1, X1_STEP
	slt	T, PC, END
	beqz	T, .Lempty
	 sll	PC, PC, 1
	sll	END, END, 1
	addu	PC, PC, ROW
	addu	PD, PC, DEPTH
	load_ahead(0(PD))
	addu	END, END, ROW
	addu	END, END, DEPTH
	addu	ROW, ROW, PITCH

	// Divisions by the number of pixels: as _fgl_divide().
	addiu	T, STOP, -2
	sltiu	T, T, 319
	beqz	T, .Lunusual
	 sll	T, STOP, 2
	addu	T, T, INVERSE
	addiu	H, STOP, -1
	lw	STOP, 0(T)
	clz	H, H
	xori	H, H, 31
	lw	DZ, RIGHT(1)(LINES)
	lw	DU, RIGHT(2)(LINES)
	lw	DV, RIGHT(3)(LINES)
	lw	T, STEP_RIGHT(1)(LINES)
	mult	DZ, STOP
	lw	C, STEP_RIGHT(2)(LINES)
	lw	Z, LEFT(1)(LINES)
	addu	T, T, DZ
	mfhi	A
	mult	DU, STOP
	addu	C, C, DU
	sw	T, RIGHT(1)(LINES)
	addu	A, A, DZ
	mfhi	T
	mult	DV, STOP
	srav	A, A, H
	srl	DZ, DZ, 31
	addu	DZ, DZ, A
	mfhi	A
	sw	C, RIGHT(2)(LINES)
	addu	T, T, DU
	srav	T, T, H
	srl	DU, DU, 31
	addu	DU, DU, T
	lw	T, STEP_RIGHT(3)(LINES)
	lw	U, LEFT(2)(LINES)
	addu	A, A, DV
	srav	A, A, H
	addu	T, T, DV
	srl	DV, DV, 31
	addu	DV, DV, A
	lw	A, STEP_LEFT(1)(LINES)
	sw	T, RIGHT(3)(LINES)
	lw	V, LEFT(3)(LINES)
	lw	T, STEP_LEFT(2)(LINES)
	lw	C, STEP_LEFT(3)(LINES)
	addu	A, A, Z
	sw	A, LEFT(1)(LINES)
	addu	T, T, U
	addu	C, C, V
	sw	T, LEFT(2)(LINES)
	sw	C, LEFT(3)(LINES)

.Lpixels:
	lhu	H, 0(PD)
	sll	Z, Z, 1			// The depth is its high half.
	sll	DZ, DZ, 1
	srl	C, Z, 16
	sltu	T, H, C
	bnez	T, .Lhidden
	 sra	T, U, 16

// The pixel is drawn. C is its depth, T its u.
.Lvisible:
	sra	A, V, 16
	mul	A, A, WIDTH
	load_ahead(0(PC))
	ori	STOP, PD, 15
	addiu	STOP, STOP, 1
	addu	A, A, T
	sltu	T, END, STOP
	movn	STOP, END, T
	sll	A, A, 1
	addu	A, A, DATA
.Ldraw:
	lhu	T, 0(A)
	sh	C, 0(PD)
	addiu	PD, PD, 2
	addu	Z, Z, DZ
	addu	V, V, DV
	beq	PD, STOP, .Lstop
	 sh	T, 0(PC)
.Lresume:
	lhu	H, 0(PD)
	srl	C, Z, 16
	sra	A, V, 16
	mul	A, A, WIDTH
	addu	U, U, DU
	sra	T, U, 16
	addiu	PC, PC, 2
	sltu	H, H, C
	addu	A, A, T
	sll	A, A, 1
	beqz	H, .Ldraw
	 addu	A, A, DATA

// The pixel is behind what is already drawn.
.Lhidden0:
.Lhidden:
	subu	T, END, PD
	sltiu	T, T, 34
	beqz	T, .Lfar		// More than 16 pixels left.
	 nop
1:
	addiu	PD, PD, 2
	beq	PD, END, .Lnext
	 addu	Z, Z, DZ
	lhu	H, 0(PD)
	srl	C, Z, 16
	addu	U, U, DU
	addu	V, V, DV
	sltu	T, H, C
	bnez	T, 1b
	 sra	T, U, 16
	b	.Lvisible
	 subu	PC, PD, DEPTH
.Lfar:
	jal	.Lskip
	 sw	PD, 0($29)
	jal	.Lconstants
	 lw	T, 0($29)
	beq	PD, END, .Lnext
	 subu	T, PD, T
	srl	T, T, 1
	mul	A, T, DU
	mul	T, T, DV
	subu	PC, PD, DEPTH
	addu	U, U, A
	addu	V, V, T
	b	.Lvisible
	 sra	T, U, 16

// Every 8 pixels: loads what comes 16 pixels later in advance, the depth and the color in turn. If there are more of them, they
// are drawn 8 at a time.
.Lstop:
	beq	PD, END, .Lnext
	 addiu	STOP, END, -34
	sltu	T, STOP, PD
	beqz	T, .Leight
	 addiu	STOP, PD, 16
	andi	T, PD, 16
	movn	T, DEPTH, T
	addiu	A, PD, 32
	sltu	H, A, END
	movz	A, PD, H
	subu	A, A, T
	sltu	H, END, STOP
	load_ahead(0(A))
	b	.Lresume
	 movn	STOP, END, H

// One of 8 pixels: as from .Lresume to .Lstop.
	.macro	pixel index
	lhu	H, (2 * \index)(PD)
	srl	C, Z, 16
	sra	A, V, 16
	mul	A, A, WIDTH
	addu	U, U, DU
	sra	T, U, 16
	sltu	H, H, C
	bnez	H, .Lhidden\index
	 addu	A, A, T
	sll	A, A, 1
	addu	A, A, DATA
	lhu	T, 0(A)
	sh	C, (2 * \index)(PD)
	addu	Z, Z, DZ
	addu	V, V, DV
	sh	T, (2 * \index)(PC)
	.endm

.Leight:
	addiu	PC, PC, 2
	addiu	STOP, END, -34
1:
	load_ahead(32(PD))
	pixel	0
	pixel	1
	pixel	2
	pixel	3
	load_ahead(32(PC))
	pixel	4
	pixel	5
	pixel	6
	pixel	7
	addiu	PD, PD, 16
	sltu	T, STOP, PD
	beqz	T, 1b
	 addiu	PC, PC, 16
	b	.Lstop
	 addiu	PC, PC, -2

	.irp	index, 1, 2, 3, 4, 5, 6, 7
.Lhidden\index:
	b	.Lhidden
	 addiu	PD, PD, 2 * \index
	.endr

// Lines that start out of the image, or that have a single pixel or more than the table.
.Lleft:
	blez	END, .Lempty
	 sw	PC, 0($29)
	move	PC, ROW
	sll	END, END, 1
	addu	PD, PC, DEPTH
	load_ahead(0(PD))
	addu	END, END, ROW
	addu	END, END, DEPTH
	b	1f
	 addu	ROW, ROW, PITCH
.Lunusual:
	sw	$0, 0($29)
1:
	advance
	addiu	T, STOP, -2
	bltz	T, .Lpixels		// A single pixel does not need what comes next.
	 sltiu	T, T, 319
	beqz	T, 2f
	 sll	T, STOP, 2
	addu	T, T, INVERSE
	addiu	H, STOP, -1
	lw	STOP, 0(T)
	clz	H, H
	xori	H, H, 31
	nop
	.irp	d, $9, $11, $13
	mult	\d, STOP
	srl	T, \d, 31
	mfhi	A
	addu	A, A, \d
	srav	A, A, H
	addu	\d, A, T
	.endr
	b	3f
	 nop
2:
	.irp	d, $9, $11, $13
	div	$0, \d, STOP
	mflo	\d
	.endr
3:
	lw	T, 0($29)
	nop
	beqz	T, .Lpixels
	 nop
	mul	A, T, DZ
	subu	Z, Z, A
	mul	A, T, DU
	subu	U, U, A
	mul	A, T, DV
	b	.Lpixels
	 subu	V, V, A

// What .Lskip needs the registers of.
.Lconstants:
	lui	INVERSE, %hi(_fgl_inverse_small)
	addiu	INVERSE, INVERSE, %lo(_fgl_inverse_small)
	lw	PITCH, LINES_PITCH(LINES)
	lw	CLIP, LINES_CLIP(LINES)
	lw	DATA, LINES_DATA(LINES)
	jr	$31
	 lw	WIDTH, LINES_WIDTH(LINES)

.Lreturn:
	sw	X0, LEFT(0)(LINES)
	sw	X1, RIGHT(0)(LINES)
	sw	ROW, LINES_ROW(LINES)
	lw	$31, 52($29)
	lw	$30, 48($29)
	lw	$23, 44($29)
	lw	$22, 40($29)
	lw	$21, 36($29)
	lw	$20, 32($29)
	lw	$19, 28($29)
	lw	$18, 24($29)
	lw	$17, 20($29)
	lw	$16, 16($29)
	jr	$31
	 addiu	$29, $29, 56
	.end	_fgl_raster_dw_dt_tn
	.size	_fgl_raster_dw_dt_tn, .-_fgl_raster_dw_dt_tn



// const uint16_t* _fgl_hidden(const uint16_t* inPtr, const uint16_t* inEnd, uint32_t inDepth, uint32_t inStep);
	.globl	_fgl_hidden
	.type	_fgl_hidden, @function
	.ent	_fgl_hidden
_fgl_hidden:
	.frame	$29, 32, $31
	.mask	0xC0C00000, -4
	addiu	$29, $29, -32
	sw	$31, 28($29)
	sw	$30, 24($29)
	sw	$23, 20($29)
	sw	$22, 16($29)
	move	Z, $6
	move	DZ, $7
	move	PD, $4
	jal	.Lskip
	 move	END, $5
	lw	$31, 28($29)
	lw	$30, 24($29)
	lw	$23, 20($29)
	lw	$22, 16($29)
	addiu	$29, $29, 32
	jr	$31
	 move	$2, PD
	.end	_fgl_hidden
	.size	_fgl_hidden, .-_fgl_hidden

// PD is hidden: goes to the first pixel that is not, or to END. Z is the depth there, and C its high half. Uses the registers
// below, A, T, H, and two words of the stack.
//
// 8 pixels are compared at once, two in a word, with the nearest depth that the line has there or a little less. A pixel is
// hidden if what is already drawn is at most BOUND, the depth just before. In a half of a word, with a sign bit for each:
// - when BOUND is in the farther half of the depths, as most of a scene, the pixel is not hidden if both BOUND minus what is
//   already drawn and what is already drawn have their sign bit.
// - when it is in the nearer half, the pixel is not hidden if any of them has it.
// When one of the 8 pixels may not be hidden, 16 pixels are compared one by one.
#define BOUND	$14	// Twice, one in each half.
#define STEP8	$15	// What BOUND changes by after 8 pixels, at most.
#define SIGNS	$22
#define LIMIT	$23	// Where BOUND goes to the other half.
#define FIRST	$30
#define LAST	$7
#define S	$3
#define MARGIN	0x200	// BOUND may be lower than needed by one after 8 pixels, two after 16...

	.macro	compare8 at, sign, other
	lw	A, (\at)(PD)
	lw	T, (\at + 4)(PD)
	lw	C, (\at + 8)(PD)
	lw	H, (\at + 12)(PD)
	subu	S, BOUND, A
	\sign	A, A, S
	subu	S, BOUND, T
	\sign	T, T, S
	subu	S, BOUND, C
	\sign	C, C, S
	subu	S, BOUND, H
	\sign	H, H, S
	or	A, A, T
	or	C, C, H
	or	A, A, C
	and	A, A, SIGNS
	bnez	A, \other
	 addu	BOUND, BOUND, STEP8
	.endm

// From PD to LIMIT: 8 pixels at least.
	.macro	compare sign
	addiu	T, LAST, -82
	bltz	T, 2f			// Little to load in advance.
	 srl	T, T, 5
	sll	T, T, 5
	addiu	T, T, 32
	addu	LAST, PD, T
1:
	compare8 0, \sign, .Lother
	compare8 16, \sign, .Lother16
	addiu	PD, PD, 32
	bne	PD, LAST, 1b
	 load_ahead(48(PD))
	load_ahead(-2(LIMIT))
2:
	subu	LAST, LIMIT, PD
	srl	LAST, LAST, 4
	sll	LAST, LAST, 4
	addu	LAST, LAST, PD
3:
	compare8 0, \sign, .Lother
	addiu	PD, PD, 16
	bne	PD, LAST, 3b
	 nop
	b	.Lother
	 nop
	.endm

	.macro	compare1 old, found
	srl	C, Z, 16
	sltu	T, \old, C
	beqz	T, \found
	 addu	Z, Z, DZ
	.endm

// From PD to LAST: a multiple of 4 pixels, not 0.
	.macro	compare4
1:
	lhu	A, 0(PD)
	lhu	H, 2(PD)
	lhu	S, 4(PD)
	lhu	BOUND, 6(PD)
	compare1 A, .Lskipped0
	compare1 H, .Lskipped1
	compare1 S, .Lskipped2
	compare1 BOUND, .Lskipped3
	addiu	PD, PD, 8
	bne	PD, LAST, 1b
	 nop
	.endm

.Lskip:
	sw	$31, 4($29)
	addiu	PD, PD, 2
	andi	T, PD, 2
	beqz	T, 1f			// To have two pixels in each word.
	 addu	Z, Z, DZ
	beq	PD, END, .Lskipped
	 nop
	lhu	A, 0(PD)
	nop
	nop
	compare1 A, .Lskipped0
	addiu	PD, PD, 2
1:
	subu	LAST, END, PD
	sltiu	T, LAST, 16
	bnez	T, .Lone
	 srl	T, LAST, 1
	mult	T, DZ			// Where does the depth go from here to the end?
	sra	STEP8, DZ, 13
	sll	A, STEP8, 16
	addu	STEP8, STEP8, A
	mflo	T
	mfhi	H
	lui	SIGNS, 0x8000
	ori	SIGNS, SIGNS, 0x8000
	addu	C, T, Z
	sra	A, T, 31
	bne	A, H, .Lone		// Through a half of the whole range at least.
	 sltu	H, C, Z
	addu	H, H, A
	bnez	H, .Lone		// Out of range: only in a triangle of thousands of lines.
	 lui	T, MARGIN
	sltu	A, C, T
	sltu	H, Z, T
	or	A, A, H
	bnez	A, .Lone		// Too near.
	 sw	C, 8($29)
.Lagain:				// LAST is the size of what is left, 8 pixels at least.
	lui	T, MARGIN
	subu	H, Z, T
	sltiu	A, LAST, 4096
	ori	S, $0, 4096
	movz	LAST, S, A		// Not to go beyond the margin.
	move	FIRST, PD
	sra	A, DZ, 31
	sll	S, DZ, 3
	subu	S, S, DZ
	and	A, A, S
	addu	A, A, Z			// The nearest depth of 8 pixels.
	srl	BOUND, A, 16
	addiu	BOUND, BOUND, -1
	sll	A, BOUND, 16
	addu	BOUND, BOUND, A
	bgez	H, .Lnearer
	 addu	LIMIT, PD, LAST
	lw	C, 8($29)
	nop
	nop
	nop
	subu	C, C, T
	bltz	C, .Lfarther
	 sll	H, H, 1			// How many pixels in the farther half?
	srl	H, H, 1
	subu	A, $0, DZ
	divu	$0, H, A
	mflo	A
	sll	A, A, 1
	sltu	T, A, LAST
	movn	LAST, A, T
	sltiu	T, LAST, 16
	bnez	T, .Lother
	 addu	LIMIT, PD, LAST
.Lfarther:
	compare and
.Lnearer:
	compare or
.Lother16:
	addiu	PD, PD, 16
.Lother:
	subu	T, PD, FIRST
	srl	T, T, 1
	mul	T, T, DZ
	subu	LAST, END, PD
	sltiu	A, LAST, 48
	nop
	bnez	A, .Lone
	 addu	Z, Z, T
	addiu	LAST, PD, 32
	compare4
	b	.Lagain
	 subu	LAST, END, PD

.Lone:
	srl	LAST, LAST, 3
	beqz	LAST, 2f
	 sll	LAST, LAST, 3
	addu	LAST, LAST, PD
	compare4
2:
	beq	PD, END, .Lskipped
	 nop
	lhu	A, 0(PD)
	nop
	nop
	compare1 A, .Lskipped0
	b	2b
	 addiu	PD, PD, 2
.Lskipped3:
	addiu	PD, PD, 2
.Lskipped2:
	addiu	PD, PD, 2
.Lskipped1:
	addiu	PD, PD, 2
.Lskipped0:
	subu	Z, Z, DZ
.Lskipped:
	lw	$31, 4($29)
	nop
	jr	$31
	 nop

#endif
