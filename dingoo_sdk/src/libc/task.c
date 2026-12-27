#include <dingoo/ucos2.h>

#ifdef MPU_JZ4740

typedef struct {
	void (*task)(void*);
	void* data;
} _task_record;

// The first function of a task made by os_task_create(). The firmware starts a task with a value of its own in the register
// gp: an application which reaches its small variables through gp, see dingoo.xn, needs its own one there.
static void _task_enter(void* inRecord) {
	__asm__ __volatile__("la $28, _gp");
	_task_record* tempRecord = (_task_record*)inRecord;
	tempRecord->task(tempRecord->data);
}

// The function and its argument are kept in the last 8 bytes of the stack. The task starts with its stack pointer 16 bytes
// below them, on a multiple of 8: the firmware takes the address of the word which is 4 bytes under it.
uint8_t os_task_create(void (*inTask)(void*), void* inData, OS_STK* inStack, uintptr_t inWords, uint8_t inPriority) {
	_task_record* tempRecord = ((_task_record*)(((uintptr_t)inStack + (inWords * sizeof(OS_STK))) & ~(uintptr_t)7) - 1);
	tempRecord->task = inTask;
	tempRecord->data = inData;
	return OSTaskCreate(_task_enter, tempRecord, (OS_STK*)((uintptr_t)tempRecord - 20), inPriority);
}

#else

uint8_t os_task_create(void (*inTask)(void*), void* inData, OS_STK* inStack, uintptr_t inWords, uint8_t inPriority) {
	return OSTaskCreate(inTask, inData, OS_STK_TOP(inStack, inWords), inPriority);
}

#endif
