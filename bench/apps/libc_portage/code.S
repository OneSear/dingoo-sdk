/* Comme gpSP : la place du code que fait un recompilateur */
	.section .jit,"awx",%nobits
	.globl _jit_place
	.align 5
_jit_place:
	.space 0x20000
