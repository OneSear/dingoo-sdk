#include <stdlib.h>
#include <dingoo/keyboard.h>
#include <sml/control.h>
#include <sml/timer.h>

KEY_STATUS _control_status[2];
uint32_t   _control_duration[32] = {
	0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0
};
uint32_t   _control_repeat = (timer_resolution / 4);
timer      _control_timer; // Not allocated: control_init() can neither fail, nor lose it when it is called again.
uint32_t   _control_lock   = 0;
bool       _control_direct = false;

void control_direct(bool inDirect) {
	_control_direct = inDirect;
}

static void _control_read(KEY_STATUS* outStatus) {
	if(_control_direct) {
		outStatus->pressed  = 0;
		outStatus->released = 0;
		outStatus->status   = _kbd_read_now();
	} else {
		_kbd_get_status(outStatus);
	}
}

void control_init() {
	_control_read(_control_status);
	_control_status[1] = _control_status[0];
	_control_lock = 0;
	timer_delta(&_control_timer);
}

void control_term() {
}

void control_poll() {
	uint32_t tempDelta = timer_delta(&_control_timer);
	if(tempDelta < _control_lock) {
		_control_lock -= tempDelta;
		return;
	}

	_control_status[1] = _control_status[0];
	_control_read(_control_status);
	_control_lock = 0;

	// The duration is only used for the keys which are pressed: most of the time, there is none.
	uint32_t tempChanged = control_changes();
	uint32_t tempKeys    = (_control_status[0].status | tempChanged);
	while(tempKeys != 0) {
		uint32_t i       = (31 - __builtin_clz(tempKeys));
		uint32_t tempBit = (1 << i);
		tempKeys ^= tempBit;
		if(tempChanged & tempBit)
			_control_duration[i] = 0;
		else if(_control_duration[i] < _control_repeat)
			_control_duration[i] += tempDelta;
	}
}

uint32_t control_changes() {
	return (_control_lock == 0 ? (_control_status[0].status ^ _control_status[1].status) : 0);
}

control_state control_check(uint32_t inControl) {
	control_state tempOut;
	if(_control_lock == 0) {
		tempOut.changed = (((_control_status[0].status ^ _control_status[1].status) & (1 << inControl)) != 0);
		tempOut.pressed = ((_control_status[0].status & (1 << inControl)) != 0);
		tempOut.repeat  = (tempOut.pressed && (tempOut.changed || (_control_duration[inControl] >= _control_repeat)));
	} else {
		tempOut.changed = false;
		tempOut.pressed = false;
		tempOut.repeat  = false;
	}
	return tempOut;
}

void control_lock(uint32_t inDuration) {
	_control_lock += inDuration;
}
