#include <stdlib.h>
#include <sys/time.h>
#include <dingoo/ucos2.h>

int gettimeofday(struct timeval* tv, void* tzp){
	if(tv != NULL) {
		unsigned long tt = OSTimeGet();
		tv->tv_sec = tt / OS_TICKS_PER_SEC;
		tv->tv_usec = (tt % OS_TICKS_PER_SEC) * (1000000 / OS_TICKS_PER_SEC);
	}
	return 0;
}
