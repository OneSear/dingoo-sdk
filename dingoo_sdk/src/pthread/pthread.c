#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <pthread.h>
#include <errno.h>
#include <dingoo/ucos2.h>

#define THREAD_PRIORITY 7 // The sound of the SDK uses 5 and 6.
#define THREAD_STACK    (16384 / sizeof(OS_STK))



typedef struct uthread_s
{
	struct uthread_s* next;
	void*           (*entry)(void*);
	void*             value;    // What entry() receives, then the result of the thread.
	OS_EVENT*         done;     // Posted when the thread has ended.
	volatile bool     ended;
	bool              detached;
	uint8_t           priority;
	OS_STK            stack[];
} uthread_t;

struct _pthread_mutex_s
{
	struct _pthread_mutex_s* next;
	OS_EVENT*                semaphore;
	volatile bool            locked;
};

static uthread_t                uthread_main; // Stands for main().
static uthread_t*               uthread_list = NULL;
static struct _pthread_mutex_s* umutex_list  = NULL;
static OS_EVENT*                list_semaphore = NULL; // Protects the two lists.



static void list_lock(void)
{
	uint8_t error;
	if (list_semaphore)
		OSSemPend(list_semaphore, 0, &error);
}

static void list_unlock(void)
{
	if (list_semaphore)
		OSSemPost(list_semaphore);
}

// At the end of the application, no task and no semaphore must stay in the system. The memory is freed later.
static void list_cleanup(void)
{
	uint8_t error;
	list_lock();
	for (; uthread_list; uthread_list = uthread_list->next)
	{
		OSTaskDel(uthread_list->priority);
		OSSemDel(uthread_list->done, OS_DEL_ALWAYS, &error);
	}
	for (; umutex_list; umutex_list = umutex_list->next)
	{
		OSSemDel(umutex_list->semaphore, OS_DEL_ALWAYS, &error);
		umutex_list->semaphore = NULL; // The destructors of the C++ objects may still use the mutex.
	}
	OSSemDel(list_semaphore, OS_DEL_ALWAYS, &error);
	list_semaphore = NULL;
}

// The first call comes from main(), when there is no other thread yet.
static bool list_init(void)
{
	if (list_semaphore)
		return true;
	list_semaphore = OSSemCreate(1);
	if (!list_semaphore)
		return false;
	if (atexit(list_cleanup) != 0)
	{
		list_cleanup();
		return false;
	}
	return true;
}



static bool uthread_exists(uthread_t* thread)
{
	uthread_t* t;
	list_lock();
	for (t = uthread_list; t && (t != thread); t = t->next);
	list_unlock();
	return (t != NULL);
}

// Deletes a thread that has ended or, if it is NULL, all the detached ones that have ended.
static void uthread_delete(uthread_t* thread)
{
	uthread_t*  t;
	uthread_t** link;
	uint8_t     error;
	do
	{
		list_lock();
		for (link = &uthread_list; (t = *link) != NULL; link = &t->next)
		{
			if (thread ? (t == thread) : (t->detached && t->ended))
			{
				*link = t->next;
				break;
			}
		}
		list_unlock();
		if (t)
		{
			OSTaskDel(t->priority);
			OSSemDel(t->done, OS_DEL_ALWAYS, &error);
			free(t);
		}
	} while (t && !thread);
}

static void uthread_end(uthread_t* thread, void* value) __attribute__((noreturn));
static void uthread_end(uthread_t* thread, void* value)
{
	thread->value = value;
	thread->ended = true;
	OSSemPost(thread->done);
	while (true) // Another thread deletes this one: it cannot free its own stack.
		OSTimeDly(60 * OS_TICKS_PER_SEC);
}

static void uthread_entry(void* data)
{
	uthread_t* thread = (uthread_t*)data;
	uthread_end(thread, thread->entry(thread->value));
}



int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
    void *(*start_routine)(void*), void *arg)
{
	(void)attr; /* Not used. */

	if (!list_init())
		return EAGAIN;
	uthread_delete(NULL);

	uthread_t* t = (uthread_t*)malloc(sizeof(uthread_t) + (THREAD_STACK * sizeof(OS_STK)));
	if (!t)
		return EAGAIN;
	t->done = OSSemCreate(0);
	if (!t->done)
	{
		free(t);
		return EAGAIN;
	}
	t->entry    = start_routine;
	t->value    = arg;
	t->ended    = false;
	t->detached = false;
	*thread     = (pthread_t)t;

	// The thread starts at once: it must already be in the list, for pthread_self().
	list_lock();
	t->next = uthread_list;
	uthread_list = t;
	uint8_t error;
	// The stack is given by its end. The numbers of type double need a multiple of 8.
	OS_STK* top = (OS_STK*)((uintptr_t)&t->stack[THREAD_STACK - 1] & ~7);
	t->priority = THREAD_PRIORITY;
	while ((error = OSTaskCreate(uthread_entry, t, top, t->priority)) == OS_PRIO_EXIST)
		t->priority++;
	if (error != OS_NO_ERR)
	{
		uthread_list = t->next;
		OSSemDel(t->done, OS_DEL_ALWAYS, &error);
		free(t);
		list_unlock();
		return EAGAIN;
	}
	list_unlock();
	return 0;
}

pthread_t pthread_self(void)
{
	uintptr_t  stack = (uintptr_t)&stack;
	uthread_t* t;
	list_lock();
	for (t = uthread_list; t; t = t->next)
	{
		if ((stack - (uintptr_t)t->stack) < (THREAD_STACK * sizeof(OS_STK)))
			break;
	}
	list_unlock();
	return (pthread_t)(t ? t : &uthread_main);
}

int pthread_equal(pthread_t t1, pthread_t t2)
{
	return (t1 == t2);
}

void pthread_exit(void *value_ptr)
{
	uthread_t* t = (uthread_t*)pthread_self();
	if (t != &uthread_main)
		uthread_end(t, value_ptr);

	// Without main(), the application goes on until its last thread ends.
	do
	{
		list_lock();
		for (t = uthread_list; t && t->ended; t = t->next);
		list_unlock();
		if (t)
			OSTimeDly(1);
	} while (t);
	exit(EXIT_SUCCESS);
}

int pthread_join(pthread_t thread, void **value_ptr)
{
	uthread_t* t = (uthread_t*)thread;
	if (thread == pthread_self())
		return EDEADLK;
	if (!uthread_exists(t))
		return ESRCH;
	if (t->detached)
		return EINVAL;

	uint8_t error;
	OSSemPend(t->done, 0, &error);
	if (value_ptr)
		*value_ptr = t->value;
	uthread_delete(t);
	return 0;
}

int pthread_detach(pthread_t thread)
{
	uthread_t* t = (uthread_t*)thread;
	if (!uthread_exists(t))
		return ESRCH;
	if (t->detached)
		return EINVAL;
	t->detached = true;
	uthread_delete(NULL); // It may have ended, or even been deleted by another task since the line above.
	return 0;
}



// Also creates the mutexes made with PTHREAD_MUTEX_INITIALIZER, when they are used for the first time.
static int umutex_create(pthread_mutex_t* mutex)
{
	if (!list_init())
		return EAGAIN;

	int error = 0;
	list_lock();
	if (!*mutex) // Another thread may have been faster.
	{
		struct _pthread_mutex_s* m = (struct _pthread_mutex_s*)malloc(sizeof(struct _pthread_mutex_s));
		OS_EVENT* semaphore = (m ? OSSemCreate(1) : NULL);
		if (semaphore)
		{
			m->semaphore = semaphore;
			m->locked    = false;
			m->next      = umutex_list;
			umutex_list  = m;
			*mutex       = m;
		} else {
			free(m);
			error = EAGAIN;
		}
	}
	list_unlock();
	return error;
}

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attr)
{
	(void)attr; /* Not used. */
	*mutex = NULL;
	return umutex_create(mutex);
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
	struct _pthread_mutex_s*  m = *mutex;
	struct _pthread_mutex_s** link;
	uint8_t error;
	if (m && m->locked)
		return EBUSY;

	list_lock();
	for (link = &umutex_list; *link && (*link != m); link = &(*link)->next);
	if (*link)
	{
		*link = m->next;
		OSSemDel(m->semaphore, OS_DEL_ALWAYS, &error);
		free(m);
	}
	list_unlock();
	*mutex = NULL;
	return 0;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
	uint8_t error;
	if (!*mutex && ((error = umutex_create(mutex)) != 0))
		return error;
	if ((*mutex)->semaphore)
		OSSemPend((*mutex)->semaphore, 0, &error);
	(*mutex)->locked = true;
	return 0;
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
	uint8_t error;
	if (!*mutex && ((error = umutex_create(mutex)) != 0))
		return error;
	if ((*mutex)->locked)
		return EBUSY;
	if ((*mutex)->semaphore)
	{
		OSSemPend((*mutex)->semaphore, 1, &error); // Another thread may take it just now.
		if (error != OS_NO_ERR)
			return EBUSY;
	}
	(*mutex)->locked = true;
	return 0;
}

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
	if (!*mutex || !(*mutex)->locked)
		return EPERM;
	(*mutex)->locked = false;
	if ((*mutex)->semaphore)
		OSSemPost((*mutex)->semaphore);
	return 0;
}
