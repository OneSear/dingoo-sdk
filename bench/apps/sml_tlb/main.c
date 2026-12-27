/* Mémoire de l'application vue à des adresses choisies, sous 0x80000000, grâce à la table de traduction du processeur (TLB) :
 * ce qu'un émulateur demande pour donner à la mémoire de sa machine les adresses que son code attend. Le simulateur traduit
 * ces adresses comme le processeur, et s'arrête sur une adresse sans page ou sur deux entrées pour la même adresse. */
#include "bench.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jz4740/tlb.h>

static void ok(const char* what, long got, long wanted) {
	char s[200];
	if(got == wanted)
		sprintf(s, "%s : ok\n", what);
	else
		sprintf(s, "%s : FAUX (obtenu %ld, attendu %ld)\n", what, got, wanted);
	out(2, s);
}
#define KB 1024
#define MB (1024 * 1024)

int main(int argc, char** argv) {
	u8* ram = memalign(1 * MB, 2 * MB);  /* la mémoire d'une PlayStation : 2 Mo */
	u8* rom = memalign(256 * KB, 512 * KB);
	u8* small = memalign(4096, 3 * 4096);
	/* Pour le compilateur, deux adresses différentes sont deux mémoires différentes : il lit l'une avant d'écrire l'autre si
	 * cela l'arrange. « volatile » l'oblige à suivre l'ordre du programme. */
	volatile u8* psx = (volatile u8*)0x10000000;
	u32 i, bad, c, t;
	if(!ram || !rom || !small)
		return 1;
	ok("entrees libres au depart", tlb_free(), 32);

	/* 2 Mo en pages de 1 Mo : une entrée */
	ok("2 Mo a l'adresse 0x10000000, pages de 1 Mo", tlb_map((void*)psx, ram, 2 * MB, 1 * MB, true), 1);
	ok("  une entree prise", tlb_free(), 31);
	for(i = 0; i < 2 * MB; i += 4096)
		*(u32*)(psx + i) = i ^ 0x5A5A5A5A;
	for(i = bad = 0; i < 2 * MB; i += 4096)
		bad += *(u32*)(ram + i) != (i ^ 0x5A5A5A5A);
	ok("  ecrit par l'adresse choisie, relu par l'adresse reelle : differences", bad, 0);
	ram[12345] = 77;
	ok("  ecrit par l'adresse reelle, relu par l'adresse choisie", psx[12345], 77);

	/* La même mémoire trois autres fois à la suite, comme sur la machine d'origine */
	for(i = 1, bad = 0; i < 4; i++)
		bad += !tlb_map((void*)(psx + i * 2 * MB), ram, 2 * MB, 1 * MB, true);
	ok("la meme memoire a trois autres adresses : refus", bad, 0);
	psx[6 * MB + 100] = 99;
	ok("  ecrit a la quatrieme, relu a la premiere", psx[100], 99);
	ok("  quatre entrees prises", tlb_free(), 28);

	/* Une mémoire morte : 512 Ko en pages de 256 Ko, en lecture seule */
	memset(rom, 0x42, 512 * KB);
	ok("512 Ko en lecture seule a 0x1FC00000, pages de 256 Ko", tlb_map((void*)0x1FC00000, rom, 512 * KB, 256 * KB, false), 1);
	ok("  lecture", *(u8*)0x1FC7FFFF, 0x42);

	/* Trois pages de 4 Ko qui commencent sur une page impaire : deux entrées, dont les moitiés inutiles ne traduisent rien */
	for(i = 0; i < 3 * 4096; i++)
		small[i] = i >> 12;
	ok("trois pages de 4 Ko a 0x30001000", tlb_map((void*)0x30001000, small, 3 * 4096, 4096, true), 1);
	ok("  chaque page a sa place", *(u8*)0x30001000 * 100 + *(u8*)0x30002FFF * 10 + *(u8*)0x30003000, 12);
	ok("  deux entrees prises", tlb_free(), 25);

	/* Refus : rien ne change */
	ok("adresse deja prise : refus", tlb_map((void*)(psx + 1 * MB), ram, 1 * MB, 1 * MB, true), 0);
	ok("page voisine d'une page prise, dans la meme entree : refus", tlb_map((void*)0x30000000, small, 4096, 4096, true), 0);
	ok("adresse qui n'est pas un multiple de la page : refus", tlb_map((void*)0x40001000, ram, 1 * MB, 1 * MB, true), 0);
	ok("memoire qui n'est pas un multiple de la page : refus", tlb_map((void*)0x40000000, ram + 4096, 1 * MB, 1 * MB, true), 0);
	ok("page de 8 Ko, que le processeur n'a pas : refus", tlb_map((void*)0x40000000, small, 8192, 8192, true), 0);
	ok("adresse au-dessus de 0x80000000 : refus", tlb_map((void*)0x90000000, ram, 1 * MB, 1 * MB, true), 0);
	ok("memoire donnee par une adresse traduite : refus", tlb_map((void*)0x40000000, (void*)psx, 1 * MB, 1 * MB, true), 0);
	ok("plus de pages que d'entrees libres (60 pages de 4 Ko) : refus", tlb_map((void*)0x50000000, ram, 60 * 4096, 4096, true), 0);
	ok("  entrees libres inchangees", tlb_free(), 25);
	ok("50 pages de 4 Ko : les 25 entrees qui restent", tlb_map((void*)0x50000000, ram, 50 * 4096, 4096, true), 1);
	ok("  plus aucune entree", tlb_free(), 0);
	ok("  une de plus : refus", tlb_map((void*)0x60000000, small, 4096, 4096, true), 0);
	ok("  la derniere page se lit", *(u32*)(0x50000000 + 49 * 4096), *(u32*)(ram + 49 * 4096));

	/* Durée d'une lecture : la même par les deux adresses */
	for(i = 0; i < 65536; i += 4)
		*(u32*)(ram + i) = i;
	COLD();
	t = CYC();
	for(i = c = 0; i < 65536; i += 4)
		c += *(u32*)(ram + i);
	row("lire 64 Ko par l'adresse reelle", CYC() - t);
	COLD();
	t = CYC();
	for(i = 0; i < 65536; i += 4)
		c -= *(u32*)(psx + i);
	row("lire 64 Ko par l'adresse choisie", CYC() - t);
	ok("meme contenu par les deux adresses", c, 0);

	tlb_reset();
	ok("tlb_reset() : toutes les entrees sont libres", tlb_free(), 32);
	ok("  la meme adresse se reprend, vers une autre memoire", tlb_map((void*)psx, rom, 512 * KB, 256 * KB, true), 1);
	ok("  et montre cette memoire", psx[5], 0x42);
	/* les pages restent en place : la bibliothèque les retire à la fin de l'application */
	free(small);
	return 0;
}
