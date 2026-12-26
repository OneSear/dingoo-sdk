#ifndef __pthread_h__
#define __pthread_h__

#ifdef __cplusplus
extern "C"
{
#endif

#include <stddef.h>
#include <stdint.h>

/*
 * The threads are tasks of uC/OS-II, the system of the console. What changes compared to a computer:
 * - There is no time sharing. The threads go before main(), and the first one created goes before the others: it keeps the
 *   processor until it ends or waits for something, with OSTimeDly(), pthread_join(), a mutex... Waiting in an empty loop
 *   stops all the others.
 * - The stack of a thread has 16 KB.
 * - Only main() can call exit(), abort() and assert(). The application ends at once, with the threads that still run: wait
 *   for them with pthread_join().
 * - These do not exist: attributes (attr must be NULL), recursive mutexes, condition variables, keys, pthread_once(),
 *   pthread_cancel() and signals.
 */
typedef uintptr_t                pthread_t;
typedef void                     pthread_attr_t;
typedef struct _pthread_mutex_s* pthread_mutex_t;
typedef void                     pthread_mutexattr_t;

#define PTHREAD_MUTEX_INITIALIZER NULL

extern int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
    void *(*start_routine)(void*), void *arg);
extern void pthread_exit(void *value_ptr) __attribute__((noreturn));

extern int pthread_join(pthread_t thread, void **value_ptr);
extern int pthread_detach(pthread_t thread);

extern pthread_t pthread_self(void);
extern int       pthread_equal(pthread_t t1, pthread_t t2);

extern int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attr);
extern int pthread_mutex_destroy(pthread_mutex_t *mutex);
extern int pthread_mutex_lock(pthread_mutex_t *mutex);
extern int pthread_mutex_trylock(pthread_mutex_t *mutex);
extern int pthread_mutex_unlock(pthread_mutex_t *mutex);

#ifdef __cplusplus
}
#endif

#endif
