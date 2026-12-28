#include <dingoo/mxu.h>

#ifdef MPU_JZ4740

#ifndef NO_MXU

#include <stdlib.h>

#include <dingoo/ucos2.h>

// The stack of the second task, in words.
#define _MXU_STACK_SIZE 256

// What the second task says.
#define _MXU_WAITS 1
#define _MXU_KEPT  2
#define _MXU_LOST  3

// Settings of the unit.
static uint32_t _mxu_control() {
	uint32_t tempControl;
	__asm__ __volatile__("S32M2I xr16, %0" : "=r"(tempControl));
	return tempControl;
}

// Writes inValue to xr1, inValue + 1 to xr2, and so on until xr15.
static void _mxu_fill(uint32_t inValue) {
	__asm__ __volatile__(
		"	.irp	n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15\n"
		"	S32I2M	xr\\n, %0\n"
		"	addiu	%0, %0, 1\n"
		"	.endr\n"
		: "+r"(inValue));
}

// Do these registers still have the values that _mxu_fill() gave them?
static bool _mxu_kept(uint32_t inValue) {
	uint32_t tempChanged = 0, tempValue;
	__asm__ __volatile__(
		"	.irp	n, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15\n"
		"	S32M2I	xr\\n, %1\n"
		"	xor	%1, %1, %2\n"
		"	or	%0, %0, %1\n"
		"	addiu	%2, %2, 1\n"
		"	.endr\n"
		: "+r"(tempChanged), "=&r"(tempValue), "+r"(inValue));
	return (tempChanged == 0);
}

// The second task. It changes the registers when it starts, then again when the clock makes it interrupt the first one.
static void _mxu_task(void* inState) {
	volatile uint8_t* tempState = (volatile uint8_t*)inState;
	bool              tempKept  = false;

	*tempState = _MXU_WAITS;
	if(_mxu_control() & 1) {
		_mxu_fill(0x3C5AA5C3);
		OSTimeDly(1);
		tempKept = _mxu_kept(0x3C5AA5C3);
		_mxu_fill(0x5AC33CA5);
	}
	*tempState = (tempKept ? _MXU_KEPT : _MXU_LOST);
	while(true)
		OSTimeDly(OS_TICKS_PER_SEC);
}

// The first task has its own values in the registers, and doesn't stop until the second one has interrupted it.
static bool _mxu_try() {
	volatile uint8_t tempState = 0;
	uint8_t          tempPriority;
	uint8_t          tempError = OS_PRIO_EXIST;
	bool             tempKept  = false;

	if((_mxu_control() & 1) == 0)
		return false;
	OS_STK* tempStack = (OS_STK*)malloc(_MXU_STACK_SIZE * sizeof(OS_STK));
	if(tempStack == NULL)
		return false;

	_mxu_fill(0xC3A55A3C);
	for(tempPriority = 5; (tempPriority < 62) && (tempError == OS_PRIO_EXIST); tempPriority++)
		tempError = os_task_create(_mxu_task, (void*)&tempState, tempStack, _MXU_STACK_SIZE, tempPriority);
	tempPriority--;

	if(tempError == OS_NO_ERR) {
		// If this task has a higher priority, the second one has not started, and can't interrupt it.
		if(tempState != 0) {
			// The clock ticks every 10 ms. It doesn't if this task has turned the interrupts off: don't wait longer than 0.1 s.
			uintptr_t i;
			for(i = 0; (i < 4000000) && (tempState == _MXU_WAITS); i++)
				__asm__ __volatile__(".word 0x00000140"); // pause
			tempKept = (_mxu_kept(0xC3A55A3C) && (tempState == _MXU_KEPT));
		}
		OSTaskDel(tempPriority);
	}
	free(tempStack);
	return tempKept;
}

static volatile uint8_t _mxu_answer = 0; // 0 if it is not known, 1 for no, 2 for yes.

bool mxu_usable() {
	// The other tasks do without the MXU during the first call.
	if(_mxu_answer == 0) {
		_mxu_answer = 1;
		if(_mxu_try())
			_mxu_answer = 2;
	}
	return (_mxu_answer == 2);
}

#else

// The other libraries may have been compiled without this option.
#undef mxu_usable
bool mxu_usable() {
	return false;
}

#endif

#endif
