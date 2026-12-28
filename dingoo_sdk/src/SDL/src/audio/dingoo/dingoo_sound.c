#include "dingoo_sound.h"
#include <dingoo/mxu.h>

waveout_inst* woHandle;

static OS_STK*      TaskStk = NULL;            // Stacks: Play task, then Update task
static uint8_t      TaskPrio[NO_TASKS];        // Priority of each task
static volatile int TaskRunning[NO_TASKS];

volatile int curReadBuffer;
int curWriteBuffer;
static volatile int soundThreadPause;
static volatile int soundThreadExit;

bool dingooSoundStarted = false;
uint32_t dingooSoundBufferSize;

int8_t dingooSoundVolume;

char _lastError[256] = {0};


uint8_t* dingooSoundBufferTotal = NULL;			// The raw allocated mixing buffer
void* dingooSoundBuffers[SOUNDBUFFERS];			// Wave audio fragments

void (*getDataCallback)(void *, uint32_t);


// A priority can only be used by one task: skip those of the application
static bool _dingooSoundCreateTask(int task, void (*function)(void *), OS_STK* stack, uintptr_t words)
{
	uint8_t error;

	TaskRunning[task] = 1;
	TaskPrio[task] = TASK_START_PRIO;
	while ((error = os_task_create(function, (void *) 0, stack, words, TaskPrio[task])) == OS_PRIO_EXIST)
		TaskPrio[task]++;

	if (error != OS_NO_ERR)
		TaskRunning[task] = 0;
	return (error == OS_NO_ERR);
}

int dingooSoundInit(waveout_args waveformat, uint32_t bufsize, void (*callback)(void *, uint32_t))
{
	getDataCallback = callback;
	(void)mxu_usable(); // The answer takes a while: this task finds it rather than the ones that mix

	dingooSoundBufferSize = bufsize;

	dingooSoundStarted = true;
	woHandle = NULL;
	dingooSoundBufferTotal = (uint8_t*)malloc(SOUNDBUFFERS * dingooSoundBufferSize);
	TaskStk = (OS_STK*)malloc((TASK_STK_SIZE_PLAY + TASK_STK_SIZE_UPDATE) * sizeof(OS_STK));
	if (dingooSoundBufferTotal == NULL || TaskStk == NULL)
	{
		dingooSoundClose();
		return -1;
	}

	int i;
	for (i = 0; i < SOUNDBUFFERS; ++i)
	{
		dingooSoundBuffers[i] = (void *)(dingooSoundBufferTotal + ((dingooSoundBufferSize * i)));
	}

	dingooSoundClearBuffers();

	sprintf(_lastError, "No Error");

	dingooSoundVolume = waveformat.volume;
	woHandle = waveout_open(&waveformat);
	
	curReadBuffer = 0;
	curWriteBuffer = 0;
	soundThreadExit = 0;
	soundThreadPause = 1;

	if (woHandle == NULL
	 || !_dingooSoundCreateTask(0, _dingooSoundPlay, TaskStk, TASK_STK_SIZE_PLAY)
	 || !_dingooSoundCreateTask(1, _dingooSoundUpdate, &TaskStk[TASK_STK_SIZE_PLAY], TASK_STK_SIZE_UPDATE))
	{
		dingooSoundClose();
		return -1;
	}

	return 0;
}

void dingooSoundClose()
{
	if (!dingooSoundStarted)
		return;

	soundThreadPause = 1;
	soundThreadExit = 1;

	while (TaskRunning[0] || TaskRunning[1])  // to avoid pb with waveout_close -> can hang ??
		OSTimeDly(1);
	OSTimeDly(1);  // They use their stacks until they are deleted

	if (woHandle != NULL)
		waveout_close(woHandle);

	free(dingooSoundBufferTotal);
	dingooSoundBufferTotal = NULL;
	free(TaskStk);
	TaskStk = NULL;
	dingooSoundStarted = false;
}

// True when it is called by the callback, that is by the Update task
bool dingooSoundInCallback()
{
	OS_STK local;
	return (TaskStk != NULL && &local >= &TaskStk[TASK_STK_SIZE_PLAY]
	 && &local < &TaskStk[TASK_STK_SIZE_PLAY + TASK_STK_SIZE_UPDATE]);
}

void dingooSoundPause(bool b)
{
	soundThreadPause = b ? 1 : 0;
}

bool dingooSoundIsPaused()
{
	return soundThreadPause;
}

void dingooSoundClearBuffers()
{
	if (dingooSoundBufferTotal != NULL)
		memset(dingooSoundBufferTotal, 0, dingooSoundBufferSize * SOUNDBUFFERS);
}

int8_t dingooSoundGetVolume()
{
	return dingooSoundVolume;
}

void _dingooSoundSetVolume(int8_t v)
{
#ifdef MPU_CC1800
	SYSSetVolume(v);
#else
	waveout_set_volume(v);
#endif
}

void dingooSoundSetVolume(int8_t v)
{
	if (v < 0)
		dingooSoundVolume = 0;
	else if (v > VOLUME_MAX)
		dingooSoundVolume = VOLUME_MAX;
	else
		dingooSoundVolume = v;

	_dingooSoundSetVolume(dingooSoundVolume);
}

void dingooSoundVolumeIncrease()
{
	if (dingooSoundVolume < VOLUME_MAX)
		dingooSoundVolume += VOLUME_STEP;

	if (dingooSoundVolume > VOLUME_MAX)
		dingooSoundVolume = VOLUME_MAX;

	_dingooSoundSetVolume(dingooSoundVolume);
}

void dingooSoundVolumeDecrease()
{
	if (dingooSoundVolume > 0)
		dingooSoundVolume -= VOLUME_STEP;

	if (dingooSoundVolume < 0)
		dingooSoundVolume = 0;

	_dingooSoundSetVolume(dingooSoundVolume);
}

void _dingooSoundPlay(void *none)
{
	do
	{
		if (soundThreadPause == 0)
		{
			curReadBuffer++;
			if (curReadBuffer == SOUNDBUFFERS)
				curReadBuffer = 0;

			waveout_write(woHandle, dingooSoundBuffers[curReadBuffer], dingooSoundBufferSize);
		}
		else
		{
			OSTimeDly(1);
		}
	} while (soundThreadExit == 0); // Until the end of the sound thread

	TaskRunning[0] = 0;

	OSTaskDel(TaskPrio[0]);
}

void _dingooSoundUpdate(void *none)
{
	while (soundThreadExit == 0)
	{
		while (curWriteBuffer != curReadBuffer)
		{
			uint8_t *pCur = dingooSoundBuffers[curWriteBuffer];
			
			getDataCallback(pCur, dingooSoundBufferSize);

			curWriteBuffer++;
			curWriteBuffer = curWriteBuffer % SOUNDBUFFERS;
		}

		OSTimeDly(1);
	}

	TaskRunning[1] = 0;

	OSTaskDel(TaskPrio[1]);
}

char* dingooSoundLastError()
{
	return _lastError;
}
