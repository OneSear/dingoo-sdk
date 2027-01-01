/*
 * The error screen, see crash.c: where the processor goes when a program makes an error. The registers $26 and $27 are free: the
 * firmware and the compiler never keep anything in them.
 */
#ifdef __mips__

#define STATE 0x400    /* _CRASH of crash.c, from 0x80000000 */
#define STACK 0x3FF0

	.set	noreorder
	.set	noat

/* The two instructions which replace the ones of the firmware, at the addresses where the processor goes */
	.section .text._crash_jump, "ax", @progbits
	.align	2
	.globl	_crash_jump
_crash_jump:
	lui	$26, %hi(_crash_entry)
	addiu	$26, $26, %lo(_crash_entry)

	.section .text._crash_entry, "ax", @progbits
	.align	2
	.globl	_crash_entry
	.type	_crash_entry, @function
_crash_entry:
	lui	$26, 0x8000
	lw	$27, STATE($26)
	bnez	$27, 1f
	nop

	/* The first error: keeps all the registers, in the order of crash.c */
	sw	$0, STATE+4($26)
	sw	$1, STATE+8($26)
	sw	$2, STATE+12($26)
	sw	$3, STATE+16($26)
	sw	$4, STATE+20($26)
	sw	$5, STATE+24($26)
	sw	$6, STATE+28($26)
	sw	$7, STATE+32($26)
	sw	$8, STATE+36($26)
	sw	$9, STATE+40($26)
	sw	$10, STATE+44($26)
	sw	$11, STATE+48($26)
	sw	$12, STATE+52($26)
	sw	$13, STATE+56($26)
	sw	$14, STATE+60($26)
	sw	$15, STATE+64($26)
	sw	$16, STATE+68($26)
	sw	$17, STATE+72($26)
	sw	$18, STATE+76($26)
	sw	$19, STATE+80($26)
	sw	$20, STATE+84($26)
	sw	$21, STATE+88($26)
	sw	$22, STATE+92($26)
	sw	$23, STATE+96($26)
	sw	$24, STATE+100($26)
	sw	$25, STATE+104($26)
	sw	$28, STATE+116($26)
	sw	$29, STATE+120($26)
	sw	$30, STATE+124($26)
	sw	$31, STATE+128($26)
	mfhi	$8
	mflo	$9
	mfc0	$10, $13	/* Cause */
	mfc0	$11, $12	/* Status */
	mfc0	$12, $14	/* EPC */
	mfc0	$13, $8		/* BadVAddr */
	sw	$8, STATE+108($26)
	sw	$9, STATE+112($26)
	sw	$10, STATE+132($26)
	sw	$11, STATE+136($26)
	sw	$12, STATE+140($26)
	sw	$13, STATE+144($26)
	la	$25, _crash_first
	b	2f
	nop

	/* Another error: the screen itself made it if the stack is its own one, which is below the firmware */
1:	la	$25, _crash_again
	ori	$27, $26, 0x4000
	sltu	$27, $27, $29
	beqz	$27, 2f
	nop

	/* Otherwise, it comes from another task while crash.txt is being written. This task stops there. */
	la	$25, _crash_sleep
	b	3f
	nop

2:	ori	$29, $26, STACK
	la	$28, _gp
	jr	$25
	nop

/* void _crash_resume(void (*function)(void)): calls the function at the top of the stack of the error screen, with the interrupts
   and the other tasks */
	.globl	_crash_resume
	.type	_crash_resume, @function
_crash_resume:
	lui	$29, 0x8000
	ori	$29, $29, STACK
	move	$25, $4
	/* No interrupt may come before eret, which would change EPC: the bit EXL of Status forbids them until then. */
3:	mfc0	$27, $12
	ori	$27, $27, 0x403
	mtc0	$27, $12
	mtc0	$25, $14
	.set	push
	.set	mips32
	ssnop
	ssnop
	ssnop
	ssnop
	eret
	.set	pop

#endif
