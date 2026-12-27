/* Bibliothèque jz4740 : durée d'attente de dma_wait() quand elle est limitée, et texte des instructions de asm_disassemble().
 * Le registre du DMA est une simple case de mémoire : une tâche y écrit la fin du transfert, comme le ferait le contrôleur. */
#include "bench.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/jz4740.h>
#include <dingoo/ucos2.h>
#include <jz4740/dma.h>
#include <jz4740/asm.h>
#define CHANNEL 2
#define PRIORITY 20 /* de la tâche */
static char line[200];

static void check(const char* name, int32_t got, int32_t want) {
	if(got == want)
		sprintf(line, "%s : ok\n", name);
	else
		sprintf(line, "%s : FAUX (obtenu %d, attendu %d)\n", name, (int)got, (int)want);
	out(2, line);
}

static OS_STK stack[1024];
static void controller(void* ticks) {
	OSTimeDly((int)ticks);
	REG_DMAC_DCCSR(CHANNEL) = DMAC_DCCSR_NDES | DMAC_DCCSR_EN | DMAC_DCCSR_TT;
	OSTaskDel(PRIORITY);
}
/* ticks : durée du transfert, 0 s'il ne finit pas */
static void transfer(int ticks) {
	REG_DMAC_DCCSR(CHANNEL) = DMAC_DCCSR_NDES | DMAC_DCCSR_EN;
	if(ticks != 0)
		OSTaskCreate(controller, (void*)ticks, OS_STK_TOP(stack, 1024), PRIORITY);
}
static bool finished(void) { return (REG_DMAC_DCCSR(CHANNEL) & DMAC_DCCSR_TT) != 0; }

static void waits(void) {
	static const int limits[3] = {1, 2, 10};
	char name[80];
	u32 from;
	bool done;
	int i;
	for(i = 0; i < 3; i++) {
		transfer(0);
		OSTimeDly(1);
		from = OSTimeGet();
		done = dma_wait(CHANNEL, limits[i]);
		sprintf(name, "dma_wait(canal, %d), transfert sans fin : ticks d'attente", limits[i]);
		check(name, OSTimeGet() - from, limits[i]);
		check("   renvoie false", done, 0);
	}
	transfer(2);
	done = dma_wait(CHANNEL, 1);
	check("transfert de 2 ticks, dma_wait(canal, 1) : renvoie false", done, 0);
	check("   et le transfert n'est pas fini", finished(), 0);
	check("   dma_wait(canal, 0) attend la fin", dma_wait(CHANNEL, 0) && finished(), 1);
	transfer(2);
	check("transfert de 2 ticks, dma_wait(canal, 5) : renvoie true", dma_wait(CHANNEL, 5) && finished(), 1);
}

static void texts(void) {
	static const struct {
		u32 word;
		const char* text;
	} t[] = {{0x8FA40008, "lw $a0, 8($sp)"},       {0xAFBF0010, "sw $ra, 16($sp)"},      {0x84620006, "lh $v0, 6($v1)"},
	         {0x9462FFFE, "lhu $v0, -2($v1)"},     {0xA4620006, "sh $v0, 6($v1)"},       {0x80620003, "lb $v0, 3($v1)"},
	         {0x0C280384, "jal 0x80A00E10"},       {0x08280384, "j 0x80A00E10"},         {0x42000018, "eret"},
	         {0x42000002, "tlbwi"},                {0x27BDFFE0, "addiu $sp, $sp, -32"},  {0x2C62FFFF, "sltiu $v0, $v1, -1"},
	         {0x00641020, "add $v0, $v1, $a0"},    {0x00031102, "srl $v0, $v1, 4"},      {0x00231102, "rotr $v0, $v1, 4"},
	         {0x00831006, "srlv $v0, $v1, $a0"},   {0x00831046, "rotrv $v0, $v1, $a0"},  {0x7C031420, "SEB $v0, $v1"},
	         {0x7C031620, "SEH $v0, $v1"},         {0x7C0310A0, "WSBH $v0, $v1"},        {0x7C623900, "EXT $v0, $v1, 4, 8"},
	         {0x7C625904, "INS $v0, $v1, 4, 8"},   {0x7C03E83B, "RDHWR $v1, $29"},       {0x41626020, "EI $v0"},
	         {0x41626000, "DI $v0"},               {0x00000000, "nop"},                  {0xFC000000, ".word 0xFC000000"}};
	int i;
	for(i = 0; i < (int)(sizeof t / sizeof *t); i++) {
		char* s = asm_disassemble(0x80A00000, t[i].word);
		if(s && !strcmp(s, t[i].text))
			sprintf(line, "asm_disassemble() : %s : ok\n", t[i].text);
		else
			sprintf(line, "asm_disassemble() : FAUX (obtenu %s, attendu %s)\n", s ? s : "NULL", t[i].text);
		out(2, line);
		free(s);
	}
}

int main(void) {
	waits();
	texts();
	return 0;
}
