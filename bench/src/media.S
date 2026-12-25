/* Fichier audio inclus dans le programme. MEDIA est défini par le Makefile. */
	.section .rodata
	.globl media_start
	.globl media_end
	.align 5
media_start:
	.incbin MEDIA
media_end:
	.byte 0
