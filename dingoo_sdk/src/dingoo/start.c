#include <stddef.h>
#include <stdint.h>

// The firmware calls these functions to load an application, to run it, then to unload it.

extern void* malloc(size_t size); // Those of the firmware: the ones of malloc.c are not ready yet.
extern void  free(void* ptr);

extern int GameMain(char* inPath);

// Beginning and end of the BSS section, from dingoo.xn.
extern uint8_t _fbss[];
extern uint8_t _end[];

// The applications that define this variable themselves find the address of an image of the screen in it. The others do not
// pay for these 150 KB.
extern void* g_pGameDecodeBuf __attribute__((weak));
#define DECODE_BUFFER_SIZE (320 * 240 * 2)

static void _start_clear(uint8_t* outStart, uint8_t* inEnd) {
	for(; (outStart < inEnd) && (((uintptr_t)outStart & 3) != 0); outStart++)
		*outStart = 0;
	for(; (inEnd - outStart) >= 4; outStart += 4)
		*(uint32_t*)outStart = 0;
	for(; outStart < inEnd; outStart++)
		*outStart = 0;
}

int dl_main(void* inInstance, int inReason) {
	(void)inInstance;

	if(inReason == 0) {
		_start_clear(_fbss, _end);
		if(&g_pGameDecodeBuf != NULL) {
			g_pGameDecodeBuf = malloc(DECODE_BUFFER_SIZE);
			if(g_pGameDecodeBuf == NULL)
				return -1;
			_start_clear((uint8_t*)g_pGameDecodeBuf, ((uint8_t*)g_pGameDecodeBuf + DECODE_BUFFER_SIZE));
		}
	} else if((inReason == 1) && (&g_pGameDecodeBuf != NULL)) {
		free(g_pGameDecodeBuf);
	}

	return 0;
}

// The applications that define this variable, with APP_STACK_SIZE() of dingoo/entry.h, run on a stack of their own of this
// size, in bytes. The others run on the stack of the task of the firmware: 64 KB, with tables of the system just below.
extern const uintptr_t _app_stack_size __attribute__((weak));

// Calls a function on another stack, whose top is a multiple of 8. See dingoo.S.
extern int _start_on_stack(int (*inFunction)(char*), char* inArgument, void* inTop);

// The stack that the firmware gives to the application: malloc.c finds from it whether the memory after it is free.
uintptr_t _start_stack;

int AppMain(char* inPath) {
	// The register gp of the application, for the ones which are compiled to reach their small variables through it. The
	// firmware never uses its own one.
	__asm__ __volatile__("la $28, _gp");
	__asm__ __volatile__("move %0, $29" : "=r" (_start_stack));
	if(inPath == NULL)
		return 0;
	if((&_app_stack_size != NULL) && (_app_stack_size != 0)) {
		uint8_t* tempStack = (uint8_t*)malloc(_app_stack_size);
		if(tempStack == NULL)
			return 0;
		_start_on_stack(GameMain, inPath, (void*)((uintptr_t)(tempStack + _app_stack_size) & ~(uintptr_t)7));
		free(tempStack);
	} else {
		GameMain(inPath);
	}
	return 1;
}

int getext(char* outExtension) {
	if(outExtension == NULL)
		return 0;
	*outExtension = '\0';
	return 1;
}
