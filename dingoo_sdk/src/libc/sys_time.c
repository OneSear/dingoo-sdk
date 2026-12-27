#include <stdlib.h>
#include <sys/time.h>
#include <dingoo/ucos2.h>
#include <dingoo/time.h>

int gettimeofday(struct timeval* tv, void* tzp){
	if(tv != NULL) {
		uint32_t tempFraction;
		unsigned long tt = _ticks_get(&tempFraction);
		tv->tv_sec = tt / OS_TICKS_PER_SEC;
		tv->tv_usec = (tt % OS_TICKS_PER_SEC) * (1000000 / OS_TICKS_PER_SEC);
		tv->tv_usec += ((uint64_t)tempFraction * (1000000 / OS_TICKS_PER_SEC)) >> 32;
	}
	return 0;
}
