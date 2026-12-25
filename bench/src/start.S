/* Point d'entrée des programmes de test. */
#ifdef FAST_STRING
#define MEMCPY n_memcpy
#define MEMSET n_memset
#else
#define MEMCPY _memcpy
#define MEMSET _memset
#endif
	.set noreorder
	.text
	.globl _start
	.ent _start
_start:
	lui	$29, %hi(_stack_top)
	addiu	$29, $29, %lo(_stack_top)
	jal	main
	nop
	move	$4, $2
	li	$2, 4001
	syscall
	nop
	.end _start
	/* mêmes sauts que ceux écrits par dl_patch() dans dingoo.o au lancement d'une application */
	.globl memcpy
	.ent memcpy
memcpy:	j MEMCPY
	nop
	.end memcpy
	.globl memset
	.ent memset
memset:	j MEMSET
	nop
	.end memset
	.bss
	.align 5
	.space 65536
_stack_top:
	.space 32
