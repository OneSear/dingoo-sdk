#ifndef __ucos2_h__
#define __ucos2_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

#define OS_TICKS_PER_SEC 100

#define OS_DEL_NO_PEND 0
#define OS_DEL_ALWAYS  1

#define OS_NO_ERR       0
#define OS_PRIO_EXIST   40
#define OS_PRIO_ERR     41
#define OS_PRIO_INVALID 42

typedef void OS_EVENT;
typedef unsigned int OS_STK;

// Address to give to OSTaskCreate() for a stack of inWords words. The firmware of the A320 takes the address of the last
// word of the stack, and the task starts with its stack pointer 4 bytes above it. That pointer must be a multiple of 8, for
// the arguments of type double or long long, and the first function may write its own arguments in the 16 bytes above it:
// the task therefore starts 16 bytes before the end of the stack. Each interrupt also needs 192 bytes of the stack of the
// task which is running.
#ifdef MPU_JZ4740
#define OS_STK_TOP(inStack, inWords) ((OS_STK*)((((uintptr_t)(inStack) + ((inWords) * sizeof(OS_STK))) & ~(uintptr_t)7) - 20))
#else
#define OS_STK_TOP(inStack, inWords) ((OS_STK*)((uintptr_t)&(inStack)[(inWords) - 1] & ~(uintptr_t)7))
#endif

// Turns the interrupts off, so that no other task can run, and returns what OSCPURestoreSR() needs to turn them on again.
extern uint32_t  OSCPUSaveSR();
extern void      OSCPURestoreSR(uint32_t sr);

extern uint32_t  OSTimeGet();
extern void      OSTimeDly(uint16_t ticks);

extern uint8_t   OSTaskCreate(void (*task)(void* data), void* data, OS_STK* stack, uint8_t priority);
extern uint8_t   OSTaskDel(uint8_t priority);

// Creates a task on a stack of inWords words, and returns what OSTaskCreate() returns. This is the way to create a task: the
// stack is given by its beginning and is aligned as the firmware expects, and the task has the register gp of the
// application, which the ones of OSTaskCreate() lack. An application compiled with -G0, as the samples are, doesn't use it.
extern uint8_t   os_task_create(void (*inTask)(void* inData), void* inData, OS_STK* inStack, uintptr_t inWords, uint8_t inPriority);

extern OS_EVENT* OSSemCreate(uint16_t cnt);
extern OS_EVENT* OSSemDel(OS_EVENT *event, uint8_t option, uint8_t* error);
extern void      OSSemPend(OS_EVENT* event, uint16_t timeout, uint8_t* error);
extern uint8_t   OSSemPost(OS_EVENT* event);

#ifdef __cplusplus
}
#endif

#endif
