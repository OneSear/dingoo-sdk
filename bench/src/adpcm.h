/* Décodeur IMA ADPCM de référence, écrit comme la norme le décrit : une valeur à la fois, sans table des sommes. */
static const int16_t ima_step[89] = {
    7,    8,    9,    10,   11,   12,   13,   14,    16,    17,    19,    21,    23,    25,    28,    31,    34,    37,
    41,   45,   50,   55,   60,   66,   73,   80,    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,
    230,  253,  279,  307,  337,  371,  408,  449,   494,   544,   598,   658,   724,   796,   876,   963,   1060,  1166,
    1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
typedef struct {
	int value, index;
} ima;
static int ima_next(ima* s, int code) {
	static const int8_t move[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
	int step = ima_step[s->index], d = step >> 3;
	if(code & 4)
		d += step;
	if(code & 2)
		d += step >> 1;
	if(code & 1)
		d += step >> 2;
	s->value += code & 8 ? -d : d;
	s->value = s->value > 32767 ? 32767 : s->value < -32768 ? -32768 : s->value;
	s->index += move[code & 7];
	s->index = s->index < 0 ? 0 : s->index > 88 ? 88 : s->index;
	return s->value;
}
/* Décode des blocs, dont le dernier peut être coupé. Renvoie le nombre d'échantillons. */
static u32 ima_blocks(int16_t* pcm, const u8* in, u32 size, u32 block, int channels) {
	u32 at, done = 0;
	for(at = 0; at + 4 * channels <= size; at += block) {
		u32 end = at + block < size ? at + block : size, p = at + 4 * channels;
		ima s[2];
		int c, i;
		for(c = 0; c < channels; c++) {
			const u8* h = in + at + 4 * c;
			s[c].value = (int16_t)(h[0] | h[1] << 8);
			s[c].index = h[2] > 127 ? 0 : h[2] > 88 ? 88 : h[2];
			pcm[done * channels + c] = s[c].value;
		}
		done++;
		if(channels == 1)
			for(; p < end; p++) {
				pcm[done++] = ima_next(s, in[p] & 15);
				pcm[done++] = ima_next(s, in[p] >> 4);
			}
		else
			for(; p + 8 <= end; p += 8, done += 8)
				for(c = 0; c < 2; c++)
					for(i = 0; i < 8; i++)
						pcm[(done + i) * 2 + c] = ima_next(s + c, in[p + 4 * c + i / 2] >> 4 * (i & 1) & 15);
	}
	return done;
}
