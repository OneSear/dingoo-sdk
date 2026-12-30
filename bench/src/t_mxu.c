/* Les instructions du MXU que décrit dingoo/mxu.h. Chacune est exécutée 100 fois par variante avec des registres tirés au hasard :
 * la ligne donne l'empreinte de tous les registres et de la mémoire qui en résultent.
 * Avec l'option QEMU, qui laisse de côté une forme de Q16ADD, QEMU 8.2.2 donne les mêmes que le simulateur : qemu-mipsel -cpu
 * XBurstR1 programme. Le QEMU de l'image Docker, plus ancien, ne connaît pas ces instructions. */
#include "bench.h"
#include <dingoo/mxu.h>

#ifndef NEXT /* appelé avant chaque variante : vitesse/simd.c y montre où il en est */
#define NEXT(text, first)
#endif

/* Une instruction, avec son texte */
#define T(text) "	.word 1f, 2f\n	.text\n1:	" text "\n	jr	$31\n	nop\n2:	.asciiz \"" text "\"\n	.align 2\n	.data\n"
/* Opérations, moitiés de registres, décalages, formes de S32SFL */
#define E(before) T(before ", AA") T(before ", AS") T(before ", SA") T(before ", SS")
#define O(before) T(before ", WW") T(before ", LW") T(before ", HW") T(before ", XW")
#define EO(before) O(before ", AA") O(before ", AS") O(before ", SA") O(before ", SS")
#define N(before) T(before ", 0") T(before ", 1") T(before ", 7") T(before ", 8") T(before ", 15")
#define P(before) T(before ", ptn0") T(before ", ptn1") T(before ", ptn2") T(before ", ptn3")

/* Registres : ceux que l'instruction décale sur place, puis ses trois ou quatre opérandes */
#define ALL(a, b, c, d) FORMS(b ", " c, a ", " b ", " c, a ", " b ", " c ", " d)
#define FORMS(bc, abc, abcd) \
	O("D16MUL " abcd) O("D16MULF " abc) EO("D16MAC " abcd) EO("D16MACF " abcd) EO("D16MADL " abcd) \
	T("S16MAD " abcd ", A, HH") T("S16MAD " abcd ", A, LL") T("S16MAD " abcd ", A, HL") T("S16MAD " abcd ", A, LH") \
	T("S16MAD " abcd ", S, HH") T("S16MAD " abcd ", S, LL") T("S16MAD " abcd ", S, HL") T("S16MAD " abcd ", S, LH") \
	T("Q8MUL " abcd) E("Q8MAC " abcd) E("Q8MADL " abcd) \
	E("D32ADD " abcd) E("D32ACC " abcd) E("Q16ACC " abcd) \
	E("Q8ADD " abc) E("Q8ADDE " abcd) E("Q8ACCE " abcd) \
	T("S32MAX " abc) T("S32MIN " abc) T("D16MAX " abc) T("D16MIN " abc) T("Q8MAX " abc) T("Q8MIN " abc) \
	T("Q8SLT " abc) T("D16AVG " abc) T("D16AVGR " abc) T("Q8AVG " abc) T("Q8AVGR " abc) \
	T("S32CPS " abc) T("D16CPS " abc) T("Q8ABD " abc) T("Q16SAT " abc) T("Q8SAD " abcd) \
	N("D32SLL " abcd) N("D32SLR " abcd) N("D32SAR " abcd) N("Q16SLL " abcd) N("Q16SLR " abcd) \
	N("Q16SAR " abcd) N("D32SARL " abc) T("D32SARW " abc ", $5") \
	T("D32SLLV " bc ", $5") T("D32SLRV " bc ", $5") T("D32SARV " bc ", $5") \
	T("Q16SLLV " bc ", $5") T("Q16SLRV " bc ", $5") T("Q16SARV " bc ", $5") \
	P("S32SFL " abcd) T("S32ALN " abc ", $7")
#define NEAR(op) T(op " xr1, $6, 0") T(op " xr2, $6, 4") T(op " xr3, $6, -2048") T(op " xr4, $6, 2044") T(op " xr0, $6, 8")
#define FAR(op) T(op " xr1, $6, $7, 0") T(op " xr2, $6, $7, 1") T(op " xr3, $6, $7, 2")

asm("	.set	noreorder\n	.data\n	.align 2\n	.globl list\nlist:\n"
	ALL("xr1", "xr2", "xr3", "xr4") EO("Q16ADD xr1, xr2, xr3, xr4")
	/* Résultats rangés dans les registres lus */
	ALL("xr6", "xr6", "xr7", "xr7") EO("Q16ADD xr6, xr6, xr7, xr7")
	/* Ce qui est écrit dans xr0 est perdu */
	ALL("xr0", "xr11", "xr12", "xr13")
	NEAR("S32LDD") NEAR("S32STD") NEAR("S32LDI") NEAR("S32SDI")
	FAR("S32LDDV") FAR("S32STDV") FAR("S32LDIV") FAR("S32SDIV")
	T("S32I2M xr9, $5") T("S32I2M xr0, $5") T("S32M2I xr9, $5") T("S32M2I xr0, $5") T("S32M2I xr16, $5")
#ifndef QEMU /* ces formes l'arrêtent */
	EO("Q16ADD xr0, xr11, xr12, xr13") EO("Q16ADD xr10, xr11, xr12, xr0")
#endif
	"	.word 0\n	.text\n"
	/* Donne leurs valeurs aux registres, appelle la fonction, puis relit les registres, l'avance de $6 et $5. Avant cela, D32ADD met
	 * ses deux retenues à 1 : si la puce les garde, elles restent dans xr16, et aucun résultat ne doit en dépendre. */
	"	.globl	run\nrun:\n"
	"	addiu	$29, $29, -32\n	sw	$31, 28($29)\n	sw	$4, 24($29)\n	sw	$6, 20($29)\n	lw	$8, 48($29)\n"
	"	li	$9, -1\n	S32I2M	xr1, $9\n	D32ADD	xr1, xr1, xr1, xr2, AA\n"
	"	.irp	n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15\n	S32LDD	xr\\n, $4, 4*\\n-4\n	.endr\n"
	"	jalr	$8\n	nop\n	lw	$4, 24($29)\n	lw	$8, 20($29)\n"
	"	.irp	n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15\n	S32STD	xr\\n, $4, 4*\\n-4\n	.endr\n"
	"	subu	$8, $6, $8\n	xor	$8, $8, $5\n	sw	$8, 60($4)\n	lw	$31, 28($29)\n	jr	$31\n	addiu	$29, $29, 32\n"
	"	.globl	start_mxu\nstart_mxu:\n	li	$8, 3\n	S32I2M	xr16, $8\n	jr	$31\n	nop\n	.set	reorder\n");

extern const struct {
	void (*code)(void);
	const char* text;
} list[];
void run(u32* registers, u32 shift, u32* address, u32 index, void (*code)(void));
void start_mxu(void);

static struct {
	const char* name;
	u32 variants, sum;
} result[64];

/* Valeurs qui montrent les erreurs : nombres au hasard, moitiés et octets au bord des nombres signés */
static u32 value(void) {
	static const u16 edges[8] = {0, 1, 0x7fff, 0x8000, 0xffff, 0x7f80, 0x80ff, 0xff00};
	u32 r = rnd();
	return r & 1 << 30 ? rnd() * 2654435761u : (u32)edges[r & 7] << 16 | edges[r >> 3 & 7];
}

int main(void) {
	static u32 memory[1200], registers[16];
	int i, k, n, names = 0;
	start_mxu();
	for(i = 0; list[i].code; i++) {
		const char *a = list[i].text, *b;
		for(n = 0; n < names; n++) {
			for(k = 0, b = result[n].name; a[k] == b[k] && a[k] != ' '; k++) {
			}
			if(a[k] == b[k])
				break;
		}
		NEXT(a, n == names);
		if(n == names)
			result[names++].name = a;
		for(k = 0; k < 100; k++) {
			u32 shift = value(), index = rnd() >> 5 & 3;
			int m;
			for(m = 0; m < 15; m++)
				registers[m] = value();
			for(m = 0; m < 20; m++)
				memory[600 - 512 + m] = value(), memory[600 - 8 + m] = value(), memory[600 + 500 + m] = value();
			if(a[6] == 'V') /* S32LDDV... : l'adresse doit rester un multiple de 4 */
				index *= 4;
			run(registers, shift, memory + 600, index, list[i].code);
			if(a[4] == '2' && a[10] == '6') /* S32M2I xr16 : sans les deux bits de ces retenues */
				registers[15] &= ~(3u << 30);
			result[n].sum = (result[n].sum ^ crc(registers, sizeof registers) ^ crc(memory, sizeof memory)) * 16777619u;
		}
		result[n].variants++;
	}
	for(n = 0; n < names; n++) {
		char name[8];
		for(k = 0; k < 7 && result[n].name[k] != ' '; k++)
			name[k] = result[n].name[k];
		name[k] = 0;
		out(1, name);
		out(1, " : ");
		outu(1, result[n].variants, 0);
		out(1, " variantes, ");
		outx(1, result[n].sum);
		out(1, "\n");
	}
	return 0;
}
