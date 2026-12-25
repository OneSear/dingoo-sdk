/* Décodage MP3 avec libmad (parties 3.5 et A.3). Le son décodé sort sur stdout. */
#include "bench.h"
#include "mad.h"
extern u8 media_start[], media_end[];
static short pcm[1152 * 2];
static struct mad_stream st;
static struct mad_frame fr;
static struct mad_synth sy;
static inline short sc16(mad_fixed_t s) {
	s += 1L << (MAD_F_FRACBITS - 16);
	if(s >= MAD_F_ONE)
		s = MAD_F_ONE - 1;
	else if(s < -MAD_F_ONE)
		s = -MAD_F_ONE;
	return s >> (MAD_F_FRACBITS - 15);
}
int main(void) {
	u32 n = 0, h = 0, c0, cd = 0, cs = 0;
	int i;
	mad_stream_init(&st);
	mad_frame_init(&fr);
	mad_synth_init(&sy);
	mad_stream_buffer(&st, media_start, media_end - media_start);
	COLD();
	for(;;) {
		int r;
		c0 = CYC();
		r = mad_frame_decode(&fr, &st);
		if(r) {
			if(MAD_RECOVERABLE(st.error))
				continue;
			break;
		}
		cd += CYC() - c0;
		c0 = CYC();
		mad_synth_frame(&sy, &fr);
		cs += CYC() - c0;
		for(i = 0; i < sy.pcm.length; i++) {
			pcm[2 * i] = sc16(sy.pcm.samples[0][i]);
			pcm[2 * i + 1] = sc16(sy.pcm.samples[1][i]);
		}
		h = h * 31 + crc(pcm, sy.pcm.length * 4);
		sc(4004, 1, (long)pcm, sy.pcm.length * 4);
		n++;
	}
	out(2, "trames=");
	outu(2, n, 0);
	out(2, " decode=");
	outu(2, cd / n, 0);
	out(2, " synth=");
	outu(2, cs / n, 0);
	out(2, " cycles/trame  crc=");
	outx(2, h);
	out(2, "\n");
	return 0;
}
