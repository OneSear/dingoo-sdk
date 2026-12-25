/* Version réécrite de _sound_channel_mix() (src/sml/sound.c), à inclure après sound.c. */
extern void* n_memcpy(void*, const void*, size_t);
static inline int sat16(int v) {
	if((unsigned)(v + 0x8000) > 0xFFFFu)
		v = (v >> 31) ^ 0x7FFF;
	return v;
}
static void n_mix(_channel_t* c) {
	int16_t* buf = _sound_buffer[_sound_buffer_mixing];
	uintptr_t used, size = _sound_buffer_size, i = 0, off, cnt;
	const int16_t* data;
	bool stereo;
	if(c == NULL || !c->used)
		return;
	used = _sound_buffer_used[_sound_buffer_mixing];
	off = c->sample_offset;
	cnt = c->sample_count;
	data = c->sample_data;
	stereo = c->stereo;
	while(i < size) {
		bool mixing = i < used;
		uintptr_t room = (mixing ? used : size) - i, n = stereo ? room : room >> 1;
		const int16_t* s = data + off;
		int16_t* d = buf + i;
		if(n > cnt - off)
			n = cnt - off;
		off += n;
		i += stereo ? n : n << 1;
		if(!mixing) {
			if(stereo)
				n_memcpy(d, s, n << 1);
			else {
				for(; n; n--, d += 2) {
					int v = *s++;
					d[0] = v;
					d[1] = v;
				}
			}
		} else if(stereo) {
			for(; n >= 4; n -= 4, s += 4, d += 4) {
				int a = d[0], b = d[1], e = d[2], f = d[3], g = s[0], h = s[1], j = s[2], k = s[3];
				d[0] = sat16(a + g);
				d[1] = sat16(b + h);
				d[2] = sat16(e + j);
				d[3] = sat16(f + k);
			}
			for(; n; n--, d++)
				*d = sat16(*d + *s++);
		} else {
			for(; n >= 2; n -= 2, s += 2, d += 4) {
				int a = d[0], b = d[1], e = d[2], f = d[3], g = s[0], h = s[1];
				d[0] = sat16(a + g);
				d[1] = sat16(b + g);
				d[2] = sat16(e + h);
				d[3] = sat16(f + h);
			}
			for(; n; n--, d += 2) {
				int v = *s++;
				d[0] = sat16(d[0] + v);
				d[1] = sat16(d[1] + v);
			}
		}
		if(off >= cnt) {
			if(!c->loop) {
				c->used = false;
				c->sample_offset = off;
				if(!mixing)
					_sound_buffer_used[_sound_buffer_mixing] = i;
				return;
			}
			off -= cnt;
		}
	}
	c->sample_offset = off;
	_sound_buffer_used[_sound_buffer_mixing] = i;
}
