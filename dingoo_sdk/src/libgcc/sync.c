/*
 * The __sync functions for 32-bit integers. GCC 4.1 calls them, where the newer compilers put the instructions LL and SC.
 * Only one task runs at a time: while the interrupts are off, nothing comes between the reading and the writing.
 */

/* Functions of the firmware, see <dingoo/ucos2.h> */
extern unsigned int OSCPUSaveSR(void);
extern void OSCPURestoreSR(unsigned int sr);

/* The compilers know these names: each function is written under another one. */
#define SYNC(name, type, arguments, body)			\
type sync_##name arguments __asm__("__sync_" #name "_4");	\
type sync_##name arguments					\
{								\
	unsigned int sr = OSCPUSaveSR();			\
	int old = *p, new;					\
	body;							\
	OSCPURestoreSR(sr);					\
	return (type)new;					\
}

/* *p changes, and the function returns the old value */
#define FETCH_AND(name, operation)	SYNC(fetch_and_##name, int, (int *p, int v), new = old; *p = old operation v)
/* The same, and the function returns the new value */
#define AND_FETCH(name, operation)	SYNC(name##_and_fetch, int, (int *p, int v), new = old operation v; *p = new)

FETCH_AND(add, +)
FETCH_AND(sub, -)
FETCH_AND(or, |)
FETCH_AND(and, &)
FETCH_AND(xor, ^)
AND_FETCH(add, +)
AND_FETCH(sub, -)
AND_FETCH(or, |)
AND_FETCH(and, &)
AND_FETCH(xor, ^)

/* *p becomes v if it was equal to wanted. The first function tells whether it was, the second one returns what it was. */
SYNC(bool_compare_and_swap, int, (int *p, int wanted, int v), new = (old == wanted); if (new) *p = v)
SYNC(val_compare_and_swap, int, (int *p, int wanted, int v), new = old; if (old == wanted) *p = v)

/* *p becomes v, and the function returns the old value */
SYNC(lock_test_and_set, int, (int *p, int v), new = old; *p = v)
