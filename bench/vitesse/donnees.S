/* Fichiers inclus dans le programme : ceux des exemples du SDK, et la musique du banc */
	.section .rodata
	.macro file name, path
	.globl \name, \name\()_end
	.align 5
\name:
	.incbin "\path"
\name\()_end:
	.byte 0
	.endm
	file font_tga, "font.tga"
	file sprite_tga, "sprite0.tga"
	file image_png, "splash.png"
	file police_ttf, "Share-TechMono.ttf"
	file son_mp3, "t.mp3"
	file son_ogg, "t.ogg"
