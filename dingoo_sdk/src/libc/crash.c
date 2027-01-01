#include <dingoo/entry.h>

#ifdef MPU_JZ4740

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <dingoo/cache.h>
#include <dingoo/fsys.h>
#include <dingoo/jz4740.h>
#include <dingoo/keyboard.h>
#include <dingoo/slcd.h>
#include <dingoo/ucos2.h>
#include "crash_font.inc"

// The error screen.
//
// When a program makes an error, such as reading through a null pointer or dividing by zero, the processor goes to 0x80000000
// or to 0x80000180. The firmware of the A320 has put there a jump to a loop without end: the console stops without a word. While
// an application of the SDK runs, these two jumps go to _crash_entry(), in crash_entry.S, instead. The screen then tells what
// happened and where, and a key writes it in a file or restarts the console. The interrupts go to 0x80000200, which doesn't
// change: nothing is slower.
//
// This takes no memory from the applications, except for its code: everything else is below the firmware, in the first 16 KB,
// of which the ten versions that were read only use the three places given above. _CRASH comes first, then the stack, which
// goes down from 0x80004000. Nothing here calls malloc() or the functions of the SDK which do: their memory may be damaged.

#define _CRASH_RAM_END 0x82000000
#define _CRASH_COLUMNS 52
#define _CRASH_PATH    240

typedef struct {
	uint32_t state;   // crash_entry.S also knows the places of the first six ones.
	uint32_t reg[32]; // HI and LO are in the places of $26 and $27.
	uint32_t cause;
	uint32_t status;
	uint32_t epc;
	uint32_t address;

	char*    end;     // Where the next letter goes.
	char*    ask;     // The last lines of the text, which say what the keys do.
	char     path[_CRASH_PATH + 16];
	char     text[2400];
} _crash_data;

#define _CRASH ((_crash_data*)0x80000400)

enum {
	_CRASH_NONE = 0,
	_CRASH_SHOWN,
	_CRASH_WRITING
};

extern char* _app_name;
extern char* _app_path;
extern uint8_t _ftext[], _end[], _gp[]; // From dingoo.xn.
extern uint8_t _etext[] __attribute__((weak)); // An application may have its own copy of an older dingoo.xn.

// From crash_entry.S.
extern const uint32_t _crash_jump[2];
extern void _crash_resume(void (*inFunction)(void)) __attribute__((noreturn));

static uint32_t _crash_old[2];

static void _crash_jump_set(const uint32_t* inJump) {
	uintptr_t tempVector;
	for(tempVector = 0x80000000; tempVector <= 0x80000180; tempVector += 0x180) {
		((uint32_t*)tempVector)[0] = inJump[0];
		((uint32_t*)tempVector)[1] = inJump[1];
		__icache_invalidate_range((void*)tempVector, 8);
	}
}

// Called by GameMain(). Does nothing if the firmware isn't like the ones which were read: in all of them, the jumps are the same
// four instructions, and the bit 23 of Cause sends the interrupts to 0x80000200.
void _crash_install(void) {
	const uint32_t* tempFirst  = (const uint32_t*)0x80000000;
	const uint32_t* tempSecond = (const uint32_t*)0x80000180;
	uint32_t tempCause;
	__asm__ __volatile__("mfc0 %0, $13" : "=r" (tempCause));
	if(!(tempCause & (1 << 23))
		|| ((tempFirst[0] >> 16) != 0x3C1A) || ((tempFirst[1] >> 16) != 0x275A) || (tempFirst[2] != 0x03400008)
		|| (tempFirst[0] != tempSecond[0]) || (tempFirst[1] != tempSecond[1]) || (tempFirst[2] != tempSecond[2]))
		return;

	_CRASH->state = _CRASH_NONE;
	_crash_old[0] = tempFirst[0];
	_crash_old[1] = tempFirst[1];
	_crash_jump_set(_crash_jump);
}

void _crash_remove(void) {
	if(_crash_old[0] != 0)
		_crash_jump_set(_crash_old);
}



static void _crash_put(const char* inText) {
	char* tempEnd = _CRASH->end;
	while(*inText != '\0')
		*tempEnd++ = *inText++;
	*tempEnd = '\0';
	_CRASH->end = tempEnd;
}

static void _crash_hex(const char* inText, uint32_t inValue) {
	char tempHex[9];
	uintptr_t i;
	for(i = 0; i < 8; i++) {
		tempHex[i] = "0123456789ABCDEF"[inValue >> 28];
		inValue <<= 4;
	}
	tempHex[8] = '\0';
	_crash_put(inText);
	_crash_put(tempHex);
}

// Copies a string of the application, if its address still looks like one.
static void _crash_copy(char* outText, const char* inText, uintptr_t inLength) {
	uintptr_t i = 0;
	if(((uintptr_t)inText >= 0x80000000) && ((uintptr_t)inText < (_CRASH_RAM_END - _CRASH_PATH))) {
		for(; (i < inLength) && (inText[i] != '\0'); i++)
			outText[i] = inText[i];
	}
	outText[i] = '\0';
}

static uint32_t _crash_word(uint32_t inAddress) {
	if(((inAddress & 3) != 0) || (inAddress < 0x80000000) || (inAddress >= _CRASH_RAM_END))
		return 0;
	return *(uint32_t*)inAddress;
}

static bool _crash_inside(uint32_t inAddress) {
	return ((inAddress >= (uintptr_t)_ftext) && (inAddress < (uintptr_t)_end));
}

// The code which can be read: the one of the application, and the one of the firmware, which ends before 0x80180000.
static uint32_t _crash_code(uint32_t inAddress) {
	if(_crash_inside(inAddress) || ((inAddress >= 0x80004000) && (inAddress < 0x80180000)))
		return _crash_word(inAddress);
	return 0;
}

// Is there a call, jal or jalr, before this return address?
static bool _crash_called(uint32_t inReturn) {
	uint32_t tempWord = _crash_code(inReturn - 8);
	return (((tempWord >> 26) == 0x03) || ((tempWord & 0xFC00003F) == 0x00000009));
}

// The address that the instruction jal at this address calls, or 0 if it is another instruction.
static uint32_t _crash_target(uint32_t inAddress) {
	uint32_t tempWord = _crash_code(inAddress);
	return (((tempWord >> 26) == 0x03) ? (0x80000000 | ((tempWord << 6) >> 4)) : 0);
}

// Where the function which holds this address of the application begins and ends: the last address up to there, and the first one
// after, which an instruction jal calls. A function that nothing calls by its name is not seen: it is a part of the one before.
static void _crash_function(uint32_t inPC, uint32_t* outFirst, uint32_t* outEnd) {
	uint32_t tempAt    = (uintptr_t)_ftext;
	uint32_t tempLimit = ((_etext != NULL) ? (uintptr_t)_etext : (uintptr_t)_end);
	*outFirst = 0;
	*outEnd   = tempLimit;
	for(; tempAt < tempLimit; tempAt += 4) {
		uint32_t tempTarget = _crash_target(tempAt);
		if((tempTarget <= inPC) && (tempTarget > *outFirst))
			*outFirst = tempTarget;
		if((tempTarget > inPC) && (tempTarget < *outEnd))
			*outEnd = tempTarget;
	}
}

// The calls which led to the error, the last one first. A function which calls others begins by making room in the stack, with
// addiu $29, $29, -size, and by keeping there the address where it returns, with sw $31, place($29): these two instructions, the
// last ones before the place where it was, tell where its caller was. The function of the error itself may have neither, when it
// calls nothing: $31 is then the address where it returns. If this leads nowhere from the start, because the stack is damaged,
// the first address in the stack which follows a call is shown instead, as a guess: it may be the one of a call which is over.
static void _crash_callers(uint32_t inPC) {
	uint32_t  tempStack  = _CRASH->reg[29];
	uint32_t  tempReturn = _CRASH->reg[31];
	uint32_t  tempFrame  = _CRASH->reg[30];
	uint32_t  tempFirst, tempEnd;
	uintptr_t i, tempCount = 0;
	bool      tempGuess  = false;
	_crash_function(inPC, &tempFirst, &tempEnd);
	for(i = 0; (i < 32) && (tempCount < 8); i++) {
		uint32_t tempSize = 0, tempPlace = 0, tempOld = 0, tempAt = inPC, tempWord;
		bool     tempExit = false;
		while((tempAt > tempFirst) && ((tempWord = _crash_code(tempAt -= 4)) != 0 || _crash_inside(tempAt))) {
			if((tempWord & ~4) == 0x03A0F021) // move $30, $29: the place of the variables of alloca() comes later.
				tempStack = tempFrame;
			if((tempWord >> 16) == 0xAFBE)
				tempOld = (tempWord & 0xFFFF);
			if((tempWord >> 16) == 0xAFBF)
				tempPlace = (tempWord & 0xFFFF);
			if(tempWord == 0x03E00008)
				tempExit = true;
			if((tempWord >> 15) == (0x27BD8000 >> 15)) {
				tempSize = 0x10000 - (tempWord & 0xFFFF);
				break;
			}
		}
		if(i != 0) {
			tempReturn = _crash_word(tempStack + tempPlace);
		} else if(tempPlace != 0) {
			// They may not be the ones of the place where the error is: a function can also do its simplest work before, or without,
			// these two instructions, and the one which nothing calls by its name can't be told from the function before. Then $31
			// is right: it comes from the call of this very function, or from a jalr which is elsewhere.
			uint32_t tempSaved = _crash_word(tempStack + tempPlace);
			uint32_t tempCall  = tempReturn - 8;
			if((tempSaved != tempReturn) && _crash_called(tempReturn) && ((tempCall < tempAt) || (tempCall >= tempEnd))
				&& (!_crash_called(tempSaved) || (_crash_target(tempCall) == tempFirst) || (tempExit && (_crash_target(tempCall) == 0))))
				tempSize = tempOld = 0;
			else
				tempReturn = tempSaved;
		}
		if(tempOld != 0)
			tempFrame = _crash_word(tempStack + tempOld);
		tempFirst = 0;
		if(_crash_called(tempReturn)) {
			tempStack += tempSize;
		} else {
			uintptr_t tempTop = (tempStack + ((tempCount == 0) ? 4096 : 0));
			for(; (tempStack < tempTop) && !_crash_called(tempReturn); tempStack += 4)
				tempReturn = _crash_word(tempStack);
			if(!_crash_called(tempReturn))
				break;
			tempGuess = true;
		}
		inPC = (tempReturn - 8);
		if(_crash_inside(inPC)) {
			_crash_hex(((tempCount == 0) ? (tempGuess ? "Perhaps from " : "Called from ") : ((tempCount == 4) ? "\r\n            " : " ")), inPC);
			tempCount++;
		}
	}
}

// Cause tells the kind of the error, and the instruction gives the rest.
static void _crash_reason(uint32_t inPC, uint32_t inWord) {
	static const char* const tempNames[] = { "System call", "Instruction break", "Unknown instruction",
		"Floating-point instruction: this console has none", "Overflow of a signed addition", "Instruction trap" };
	uint32_t tempKind    = ((_CRASH->cause >> 2) & 31);
	uint32_t tempAddress = _CRASH->address;

	if((tempKind >= 1) && (tempKind <= 5)) {
		_crash_hex(((tempAddress == inPC) ? "Jump to " : ((tempKind & 1) ? "Write at " : "Read at ")), tempAddress);
		_crash_put((tempKind >= 4) ? "\r\nThis address is not aligned"
			: ((tempKind == 1) ? "\r\nThis memory can only be read" : "\r\nThere is no memory there"));
		if(tempAddress < 0x10000)
			_crash_put(": a null pointer?");
	} else if(((tempKind == 13) && (((inWord >> 6) & 0x3FF) == 7)) || ((tempKind == 9) && (((inWord >> 16) & 0x3FF) == 7))) {
		_crash_put("Division by zero"); // The compiler puts a test after each division: teq or break, with the code 7.
	} else if((tempKind >= 8) && (tempKind <= 13)) {
		_crash_put(tempNames[tempKind - 8]);
	} else {
		_crash_hex("Error of the processor ", tempKind);
	}
}

static void _crash_report(void) {
	static const char    tempNames[] = "att0s0t8v0t1s1t9v1t2s2gpa0t3s3spa1t4s4fpa2t5s5raa3t6s6hipct7s7lo";
	static const uint8_t tempNumbers[32] = {
		1, 8, 16, 24,  2, 9, 17, 25,  3, 10, 18, 28,  4, 11, 19, 29,  5, 12, 20, 30,  6, 13, 21, 31,  7, 14, 22, 26,  0, 15, 23, 27
	};

	_CRASH->end = _CRASH->text;
	_crash_copy(_CRASH->path, _app_name, 30);
	_crash_put(_CRASH->path);
	_crash_put(" stopped on an error\r\n\r\n");

	// For an error in the instruction which follows a jump, EPC is the address of the jump.
	uint32_t tempPC   = _CRASH->epc + (_CRASH->cause >> 31) * 4;
	uint32_t tempWord = _crash_word(tempPC);
	_crash_reason(tempPC, tempWord);

	_crash_hex("\r\n\r\nAt ", tempPC);
	_crash_hex(": ", tempWord);
	_crash_put(_crash_inside(tempPC) ? ", in the application\r\n" : ", outside of the application\r\n");
	_crash_callers(tempPC);

	_CRASH->reg[0] = tempPC;
	_crash_put("\r\n");
	uintptr_t i;
	for(i = 0; i < 32; i++) {
		char tempName[6] = { ' ', ' ', tempNames[i * 2], tempNames[(i * 2) + 1], ' ', '\0' };
		if((i & 3) == 0)
			_crash_put("\r\n");
		_crash_hex(&tempName[((i & 3) == 0) ? 2 : 0], _CRASH->reg[tempNumbers[i]]);
	}
	_crash_hex("\r\n\r\ncause ", _CRASH->cause);
	_crash_hex("  status ", _CRASH->status);
	_crash_hex("  address ", _CRASH->address);
	_crash_put("\r\n\r\n");
	_CRASH->ask = _CRASH->end;
}



// Shows the text, in letters of 6 x 8 pixels and lines of 10. The title is on a red band.
static void _crash_draw(void) {
	uint16_t*   tempFrame = (uint16_t*)lcd_get_frame();
	const char* tempText;
	uintptr_t   i, x = 1, y = 8;
	for(i = 0; i < (320 * 240); i++)
		tempFrame[i] = ((i < (320 * 24)) ? 0xB000 : 0x0000);

	for(tempText = _CRASH->text; (*tempText != '\0') && (y <= (240 - 8)); tempText++, x++) {
		uint8_t tempLetter = (uint8_t)(*tempText - ' ');
		if(*tempText == '\n') {
			x = 0;
			y += 10;
		} else if((tempLetter < 95) && (x <= _CRASH_COLUMNS)) {
			for(i = 0; i < (5 * 8); i++) {
				if((_crash_font[tempLetter][i >> 3] >> (i & 7)) & 1)
					tempFrame[((y + (i & 7)) * 320) + (x * 6) + (i >> 3)] = 0xFFFF;
			}
		}
	}
	lcd_set_frame();
}

// The watchdog restarts the console after this many periods of 1/512 second. 0 stops it.
static void _crash_watchdog(uint32_t inTime) {
	REG_TCU_TSCR = TCU_TSSR_WDTSC;
	REG_WDT_TCER = 0;
	REG_WDT_TCSR = (WDT_TCSR_RTC_EN | WDT_TCSR_PRESCALE64); // 32768 Hz / 64
	REG_WDT_TDR  = inTime;
	REG_WDT_TCNT = 0;
	REG_WDT_TCER = ((inTime != 0) ? WDT_TCER_TCEN : 0);
}

// The keys held, once they have been the same for about 10 ms.
static uint32_t _crash_keys(void) {
	uint32_t tempOld, tempKeys = _kbd_read_now();
	do {
		uintptr_t i;
		for(i = 0; i < 1000000; i++)
			__asm__ __volatile__("");
		tempOld  = tempKeys;
		tempKeys = _kbd_read_now();
	} while(tempKeys != tempOld);
	return tempKeys;
}

static void _crash_save(void) __attribute__((noreturn));

// Ends the text with this line, shows it, and waits for a key to be pressed: the ones which are already held don't count.
static void _crash_ask(const char* inText, bool inSave) __attribute__((noreturn));
static void _crash_ask(const char* inText, bool inSave) {
	_CRASH->end = _CRASH->ask;
	_crash_put(inText);
	if(inSave) {
		_crash_put("A: write this in ");
		_crash_put(_CRASH->path);
	}
	_crash_put(inSave ? "\r\nOther keys: restart the console" : "Any key: restart the console");
	_crash_draw();

	uint32_t tempOld, tempKeys = ~0;
	do {
		tempOld  = tempKeys;
		tempKeys = _crash_keys();
	} while((tempKeys & ~tempOld) == 0);

	if(inSave && (tempKeys >> 31)) {
		_CRASH->end = _CRASH->ask;
		_crash_put("Writing ");
		_crash_put(_CRASH->path);
		_crash_draw();
		_CRASH->state = _CRASH_WRITING;
		_crash_watchdog(10 * 512);
		_crash_resume(_crash_save);
	}
	_crash_watchdog(1);
	for(;;);
}

// The firmware needs its interrupts and its other tasks to write a file: they run again here. If one of these functions never
// comes back, because the error had happened inside of it, the watchdog restarts the console.
static void _crash_save(void) {
	_CRASH->end = _CRASH->ask;
	_crash_put("stack");
	uintptr_t i;
	for(i = 0; i < 64; i++) {
		if((i & 7) == 0)
			_crash_put("\r\n");
		_crash_hex(" ", _crash_word(_CRASH->reg[29] + (i * 4)));
	}
	_crash_put("\r\n");

	size_t     tempSize = (_CRASH->end - _CRASH->text);
	bool       tempDone = false;
	FSYS_FILE* tempFile = fsys_fopen(_CRASH->path, "wb");
	if((tempFile != NULL) && (tempFile != (FSYS_FILE*)-1)) {
		tempDone  = (fsys_fwrite(_CRASH->text, 1, tempSize, tempFile) == (int)tempSize);
		tempDone &= (fsys_fclose(tempFile) == 0);
	}

	uint32_t tempStatus;
	__asm__ __volatile__("mfc0 %0, $12" : "=r" (tempStatus));
	__asm__ __volatile__(".set push\n.set mips32\nmtc0 %0, $12\nssnop\nssnop\nssnop\nssnop\n.set pop" : : "r" (tempStatus & ~1));
	_crash_watchdog(0);
	_CRASH->state = _CRASH_SHOWN;
	_crash_ask((tempDone ? "Written.\r\n" : "The file could not be written.\r\n"), false);
}



// Called by crash_entry.S for the first error, on the stack of the error screen, without interrupts.
void _crash_first(void) {
	_CRASH->state = _CRASH_SHOWN;
	_crash_report();

	// The file is next to the application.
	char* tempPath = _CRASH->path;
	_crash_copy(tempPath, _app_path, _CRASH_PATH);
	if(tempPath[1] != ':')
		_crash_copy(tempPath, "A:\\", 3);
	while(*tempPath != '\0')
		tempPath++;
	_crash_copy(tempPath, "crash.txt", 9);

	// An interrupt or a task of the firmware doesn't have the register gp of the application. Its error comes from a damaged
	// memory, and the firmware can't write a file during an interrupt, where the address of the error isn't known either.
	if(_CRASH->reg[28] == (uintptr_t)_gp)
		_crash_ask("", true);
	else
		_crash_ask("In an interrupt, or in a task of the firmware.\r\n", false);
}

// Called for an error of the error screen itself.
void _crash_again(void) {
	if(_CRASH->state == _CRASH_WRITING) {
		_crash_watchdog(0);
		_CRASH->state = _CRASH_SHOWN;
		_crash_ask("The file could not be written.\r\n", false);
	}
	_crash_watchdog(1);
	for(;;);
}

// Where another task stops when it makes an error while the file is being written.
void _crash_sleep(void) {
	for(;;)
		OSTimeDly(1000);
}

#endif
