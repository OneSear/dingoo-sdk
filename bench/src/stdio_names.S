/* Redirige fread, fwrite et fseek vers les versions du SDK, comme dl_patch(). */
	.set noreorder
	.text
	.globl fread
	.ent fread
fread:	j _fread
	nop
	.end fread
	.globl fwrite
	.ent fwrite
fwrite:	j _fwrite
	nop
	.end fwrite
	.globl fseek
	.ent fseek
fseek:	j _fseek
	nop
	.end fseek
