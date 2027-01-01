/* L'écran d'erreur du SDK (src/libc/crash.c). L'application se trompe d'une façon différente à chaque lancement : l'option -k du
 * simulateur donne le numéro de l'essai. Avant cela, elle écrit dans un fichier ce que l'écran doit montrer, et le petit firmware compare
 * (voir src/erreur.h). Le joueur appuie sur A à 50 ms, sur B à 250 ms et de nouveau sur A à 500 ms. */
#include "sauts.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dingoo/cache.h>
#include <dingoo/fsys.h>
#include <dingoo/slcd.h>
#include <dingoo/ucos2.h>
#include <jz4740/tlb.h>

extern char* _app_path;
extern u32 _gp[];

/* ---- Ce que l'écran doit montrer ---- */
static FILE* wanted;
static void expect(const char* name, const char* format, ...) {
	va_list list;
	va_start(list, format);
	fprintf(wanted, "%s|", name);
	vfprintf(wanted, format, list);
	fputc('\n', wanted);
	va_end(list);
}
/* L'instruction fautive, et ce que l'écran en dit */
static void expect_at(const u32* at) { expect("adresse de l'erreur", "At %08X: %08X, in the application", (u32)at, *at); }

/* Les appels qui mènent à l'erreur, du plus ancien au dernier : chaque fonction note d'où elle a été appelée. Le compilateur peut remplacer
 * un appel par un saut, quand il termine une fonction : les deux notent alors la même adresse. */
static u32 calls[8], call_count;
#define CALLED() note((u32)__builtin_return_address(0) - 8)
static void note(u32 call) {
	if(!call_count || calls[call_count - 1] != call)
		calls[call_count++] = call;
}
/* L'écran les montre quatre par ligne, le dernier d'abord */
static void expect_calls(void) {
	char line[2][64];
	u32 i, n = 0;
	line[0][0] = line[1][0] = 0;
	for(i = call_count; i--; n++)
		if(n < 8)
			sprintf(line[n / 4] + strlen(line[n / 4]), " %08X", calls[i]);
	expect("appels", "Called from%s$", line[0]); /* $ : et rien d'autre sur la ligne */
	if(line[1][0])
		expect("appels, suite", "           %s$", line[1]);
}
/* main() et les fonctions données à atexit() sont appelées par GameMain(), et celle-ci par AppMain() */
extern int AppMain(char*), GameMain(char*);
extern void _atexit_run(void);
static const u32* call_of(const void* caller, const void* called) {
	const u32* p = caller;
	u32 i;
	for(i = 0; i < 4096; i++)
		if(p[i] == (0x0C000000 | ((u32)called >> 2 & 0x3FFFFFF)))
			return p + i;
	out(2, "  appel introuvable : FAUX\n");
	return 0;
}

/* ---- Instructions fautives. « xxx_at » est leur adresse. ---- */
typedef void (*fault_t)(void);
#define FAULT(name, before, code) \
	extern u32 name##_at[];       \
	void name(void);              \
	asm(".text\n.set push\n.set noreorder\n.set noat\n.globl " #name "\n.globl " #name "_at\n" #name ":\n" before "\n" #name "_at:\n" \
	    code "\njr $31\n nop\n.set pop\n")
/* Tous les registres ont une valeur connue, sauf la pile, l'adresse de retour et gp */
FAULT(all_registers,
      "li $8, 0x26262626\n mthi $8\n li $8, 0x27272727\n mtlo $8\n li $1, 0x01010101\n li $2, 0x02020202\n li $3, 0x03030303\n"
      "li $4, 0x04040404\n li $5, 0x05050505\n li $6, 0x06060606\n li $7, 0x07070707\n li $8, 0x08080808\n li $9, 0x09090909\n"
      "li $10, 0x10101010\n li $11, 0x11111111\n li $12, 0x12121212\n li $13, 0x13131313\n li $14, 0x14141414\n"
      "li $15, 0x15151515\n li $16, 0x16161616\n li $17, 0x17171717\n li $18, 0x18181818\n li $19, 0x19191919\n"
      "li $20, 0x20202020\n li $21, 0x21212121\n li $22, 0x22222222\n li $23, 0x23232323\n li $24, 0x24242424\n"
      "li $25, 0x25252525\n li $30, 0x30303030",
      "lw $2, 16($0)");
FAULT(write_nowhere, "li $4, 0x20000000", "sw $4, 4($4)");
FAULT(read_odd_word, "li $4, 0x80A00000", "lw $2, 2($4)");
FAULT(read_odd_half, "li $4, 0x80A00000", "lhu $2, 1($4)");
FAULT(write_odd_half, "li $4, 0x81000000", "sh $2, 3($4)");
FAULT(read_only, "li $4, 0x1FC00000", "sb $4, 5($4)");
FAULT(after_branch, "li $4, 0x20000000\n b 1f", "lb $2, 8($4)\n1:");
FAULT(after_call, "addiu $29, $29, -24\n sw $31, 20($29)\n li $4, 0x20000000\n jal 1f", "lb $2, 8($4)\n1:");
FAULT(break_seven, "", "break 7");
FAULT(break_five, "", "break 5");
FAULT(trap, "", ".set mips32\n teq $0, $0");
FAULT(unknown, "", ".word 0xFFFFFFFF");
FAULT(floating, "", ".word 0x46000000");
FAULT(overflow, "li $8, 0x7FFFFFFF", "add $9, $8, $8");
FAULT(system_call, "li $2, 5", "syscall");
FAULT(bad_stack, "li $29, 0x12345678", "lw $2, 16($0)");
FAULT(stack_at_end, "li $29, 0x81FFFFF8", "lw $2, 16($0)");
/* Comme dans une interruption : Status.EXL est à 1, et le registre gp n'est pas celui de l'application */
FAULT(interrupt, "la $8, interrupt\n mtc0 $8, $14\n li $28, 0x900dcafe\n mfc0 $8, $12\n ori $8, $8, 2\n mtc0 $8, $12\n nop\n nop\n nop\n nop",
      "lw $2, 16($0)");

/* through(erreur, prêt) appelle l'erreur si « prêt » n'est pas nul. Sinon, elle rend seulement l'adresse où elle reviendra. Elle met deux
 * valeurs connues dans sa pile. */
u32 through(fault_t fault, u32 ready);
extern u32 through_at[];
asm(".text\n.set push\n.set noreorder\n.globl through\n.globl through_at\nthrough:\n addiu $29, $29, -32\n sw $31, 28($29)\n"
    "li $8, 0x600DF00D\n sw $8, 16($29)\n li $8, 0x0DDBA115\n sw $8, 20($29)\n beqz $5, 1f\n move $2, $31\n move $25, $4\n"
    "through_at: jalr $25\n nop\n1: lw $31, 28($29)\n jr $31\n addiu $29, $29, 32\n.set pop\n");

/* Se trompe, après avoir écrit ce que l'écran doit en dire. « at » est l'instruction fautive, ou 0 si l'application a sauté à une adresse qui
 * n'existe pas. Sans « stack », la pile est perdue : seul le dernier appel est connu. « last » est la fin de l'écran, et « prepare » change
 * le firmware juste avant l'erreur, une fois les attentes écrites. */
static const char* last = "Written.";
static void (*prepare)(void);
static __attribute__((noinline)) void fail(fault_t fault, const u32* at, bool stack, const char* first, const char* second) {
	volatile u32 ready; /* le même appel sert aux deux tours : le premier donne son adresse, le second se trompe */
	CALLED();
	for(ready = 0; ready < 2; ready++) {
		u32 back = through(fault, ready);
		expect("nature", "%s", first);
		if(second)
			expect("explication", "%s", second);
		if(at)
			expect("adresse de l'erreur", "At %08X: %08X, in the application", (u32)at, *at);
		else
			expect("adresse de l'erreur", "At %08X: 00000000, %s the application", (u32)fault, (u32)fault >> 20 == 0x80A ? "in" : "outside of");
		note(back - 8);
		if(!stack)
			call_count = 0;
		note((u32)through_at);
		expect_calls();
		expect("- fin", "%s", last);
		fclose(wanted);
		if(prepare)
			prepare();
	}
}

static void division(void) {
	static volatile int zero, result;
	result = 1000 / zero;
}
/* L'instruction que le compilateur met après la division */
static const u32* division_at(void) {
	const u32* p = (const u32*)division;
	while((*p & 0xFC00003F) != 0x34 && (*p & 0xFC00003F) != 0x0D)
		p++;
	return p;
}

/* ---- Les erreurs, une par lancement ---- */
static const char null[] = "There is no memory there: a null pointer?", none[] = "There is no memory there", odd[] = "This address is not aligned";
static const struct {
	const char* name;
	fault_t fault;
	const u32* at;
	bool stack;
	const char *first, *second;
} simple[] = {
    {"Lecture par un pointeur nul", all_registers, all_registers_at, true, "Read at 00000010", null},
    {"Ecriture sans memoire", write_nowhere, write_nowhere_at, true, "Write at 20000004", none},
    {"Lecture d'un mot mal aligne", read_odd_word, read_odd_word_at, true, "Read at 80A00002", odd},
    {"Lecture d'un demi-mot mal aligne", read_odd_half, read_odd_half_at, true, "Read at 80A00001", odd},
    {"Ecriture d'un demi-mot mal aligne", write_odd_half, write_odd_half_at, true, "Write at 81000003", odd},
    {"Ecriture dans une page en lecture seule", read_only, read_only_at, true, "Write at 1FC00005", "This memory can only be read"},
    {"Instruction qui suit un branchement", after_branch, after_branch_at, true, "Read at 20000008", none},
    {"Instruction qui suit un appel", after_call, after_call_at, true, "Read at 20000008", none},
    {"Appel d'une fonction nulle", 0, 0, true, "Jump to 00000000", null},
    {"Saut sans memoire", (fault_t)0x20000000, 0, true, "Jump to 20000000", none},
    {"Saut mal aligne", (fault_t)0x80A00002, 0, true, "Jump to 80A00002", odd},
    {"Division par zero, en C", division, 0, true, "Division by zero", 0},
    {"Division par zero, signalee par break", break_seven, break_seven_at, true, "Division by zero", 0},
    {"Instruction break", break_five, break_five_at, true, "Instruction break", 0},
    {"Instruction teq", trap, trap_at, true, "Instruction trap", 0},
    {"Instruction inconnue", unknown, unknown_at, true, "Unknown instruction", 0},
    {"Instruction flottante", floating, floating_at, true, "Floating-point instruction: this console has none", 0},
    {"Addition qui deborde", overflow, overflow_at, true, "Overflow of a signed addition", 0},
    {"Appel systeme", system_call, system_call_at, true, "System call", 0},
    {"Pile a une adresse impossible", bad_stack, bad_stack_at, false, "Read at 00000010", null},
    {"Pile a la fin de la memoire", stack_at_end, stack_at_end_at, false, "Read at 00000010", null},
};
#define SIMPLE (sizeof simple / sizeof simple[0])
static __attribute__((noinline)) void fail_simply(u32 i) {
	CALLED();
	fail(simple[i].fault, simple[i].fault == division ? division_at() : simple[i].at, simple[i].stack, simple[i].first, simple[i].second);
}

/* ---- Les mêmes, dans d'autres circonstances ---- */
static OS_STK stack[2048] __attribute__((aligned(8)));
static void other_task(void* data) {
	call_count = 0;
	fail_simply(0);
	out(2, "la tache continue\n"); /* pour que le compilateur ne remplace pas l'appel par un saut */
}
static void late_task(void* data) {
	OSTimeDly(1);
	out(2, "  une autre tache se trompe pendant l'ecriture\n");
	write_nowhere();
}
/* Remplace une fonction du firmware */
static void replace(void* function, void* other) {
	((u32*)function)[0] = 0x08000000 | ((u32)other >> 2 & 0x3FFFFFF);
	__icache_invalidate_range(function, 8);
}
static int write_less(const void* data, size_t size, size_t number, void* file) { return number - 1; }
static void leave(void) {
	call_count = 1; /* main() est terminée */
	note((u32)call_of(GameMain, _atexit_run));
	CALLED();
	fail_simply(0);
}

static void in_other_task(void) {
	os_task_create(other_task, 0, stack, 2048, 20);
	OSTimeDly(10000);
}
static void in_interrupt(void) {
	CALLED();
	last = "In an interrupt, or in a task of the firmware.";
	fail(interrupt, (const u32*)interrupt, true, "Read at 00000010", null);
}
static void in_firmware(void) {
	void* file = fsys_fopen("A:\\GAME\\touches.txt", "rb");
	expect("nature", "Write at 00000010");
	expect("- fin", "Writing A:\\GAME\\crash.txt");
	fclose(wanted); /* le petit firmware n'est pas à la place du vrai : l'écran ne lit pas son code, et ne sait pas qui l'a appelé */
	fsys_fread((void*)0x10, 1, 4, file);
}
/* Une fonction du firmware, à sa place, qui en appelle une autre : celle-ci se trompe */
asm(".globl firmware_code\nfirmware_code = 0x80010000");
extern void firmware_code(void*);
static void in_firmware_code(void) {
	static const u32 code[] = {
	    0x27BDFFE0, 0xAFBF0018, 0x0C004006, 0xAFA00010, 0x8FBF0018, 0x03E00008, /* addiu, sw, jal, sw, lw, jr */
	    0x8C820010, 0x03E00008, 0x00000000};                                   /* lw $2, 16($4) ; jr */
	u32* place = (u32*)firmware_code;
	CALLED();
	memcpy(place, code, sizeof code);
	__icache_invalidate_range(place, sizeof code);
	expect("nature", "Read at 00000010");
	expect("adresse de l'erreur", "At 80010018: 8C820010, outside of the application");
	note((u32)call_of(in_firmware_code, place));
	expect_calls();
	expect("- fin", "%s", last);
	fclose(wanted);
	firmware_code(0);
	out(2, "elle continue\n");
}
static void refused(void) {
	CALLED();
	strcpy(_app_path, "A:\\sans_memoire\\");
	last = "The file could not be written.";
	fail_simply(0);
}
static void no_path(void) {
	CALLED();
	_app_path = (char*)0x12345678;
	last = "A: write this in A:\\crash.txt";
	OSTimeDly(10);
	fail_simply(0);
}
static void fill_card(void) { replace(fsys_fwrite, write_less); }
static void card_full(void) {
	CALLED();
	prepare = fill_card;
	last = "The file could not be written.";
	fail_simply(0);
}
static void twice_writing(void) {
	CALLED();
	replace(fsys_fopen, write_nowhere);
	last = "The file could not be written.";
	fail_simply(0);
}
static void twice_other_task(void) {
	CALLED();
	os_task_create(late_task, 0, stack, 2048, 10);
	fail_simply(0);
}
static void twice_drawing(void) {
	replace(lcd_get_frame, write_nowhere);
	fclose(fopen("A:\\GAME\\muet_redemarre.txt", "w")); /* rien à l'écran : la console redémarre aussitôt */
	all_registers();
}
/* Les touches de touches.txt : seules comptent celles que l'on enfonce après l'erreur */
static void a_held(void) {
	CALLED();
	OSTimeDly(10);
	last = "Other keys: restart the console";
	fail_simply(0);
}
static void other_held(void) {
	CALLED();
	OSTimeDly(30);
	fail_simply(0);
}
static void at_exit(void) { atexit(leave); }
static const struct {
	const char* name;
	void (*run)(void);
} special[] = {
    {"Dans une autre tache", in_other_task},
    {"Dans une interruption : pas de fichier", in_interrupt},
    {"Dans une fonction de fichiers du firmware : il n'en ouvre plus", in_firmware},
    {"Dans une autre fonction du firmware", in_firmware_code},
    {"Fichier refuse", refused},
    {"Dossier de l'application perdu : a la racine de la carte", no_path},
    {"Carte pleine", card_full},
    {"Seconde erreur, pendant l'ecriture du fichier", twice_writing},
    {"Seconde erreur, dans une autre tache, pendant l'ecriture du fichier", twice_other_task},
    {"Seconde erreur, pendant le dessin", twice_drawing},
    {"A deja enfoncee, puis une autre touche : pas de fichier", a_held},
    {"Autre touche deja enfoncee, puis A", other_held},
    {"Dans une fonction donnee a atexit()", at_exit},
};
#define SPECIAL (sizeof special / sizeof special[0])

static void expect_registers(void) {
	expect("registres 1", "at 01010101  t0 08080808  s0 16161616  t8 24242424");
	expect("registres 2", "v0 02020202  t1 09090909  s1 17171717  t9 25252525");
	expect("registres 3", "v1 03030303  t2 10101010  s2 18181818  gp %08X", (u32)_gp);
	expect("registres 4", "a0 04040404  t3 11111111  s3 19191919  sp 806B");
	expect("registres 5", "a1 05050505  t4 12121212  s4 20202020  fp 30303030");
	expect("registres 6", "a2 06060606  t5 13131313  s5 21212121  ra %08X", (u32)through_at + 8);
	expect("registres 7", "a3 07070707  t6 14141414  s6 22222222  hi 26262626");
	expect("registres 8", "pc %08X  t7 15151515  s7 23232323  lo 27272727", (u32)all_registers_at);
	expect("registres 9", "cause 00800008  status 10000403  address 00000010");
	expect("* pile", "600DF00D 0DDBA115");
}

int main(void) {
	u32 number = sc(9018, 0, 0, 0);
	void* page;
	note((u32)call_of(AppMain, GameMain));
	CALLED();
	if(!number) { /* fin normale : le petit firmware contrôle aussi qu'il retrouve ses sauts */
		out(2, jumps());
		return 0;
	}
	if(number > SIMPLE + SPECIAL)
		return 1;
	out(2, number <= SIMPLE ? simple[number - 1].name : special[number - 1 - SIMPLE].name);
	out(2, "\n");
	wanted = fopen("A:\\GAME\\muet_attendu.txt", "w");
	expect("titre", "ESSAI.APP stopped on an error");
	if(number == 1)
		expect_registers();
	page = memalign(4096, 8192);
	tlb_map((void*)0x1FC00000, page, 8192, 4096, false);
	if(number <= SIMPLE)
		fail_simply(number - 1);
	else
		special[number - 1 - SIMPLE].run();
	return 0;
}
