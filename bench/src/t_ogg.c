/* Décodage OGG avec Tremor (parties 4, 6.1 et A.3). Le son décodé sort sur stdout.
 * STREAM : la source ne permet pas de revenir en arrière, comme un flux réseau. */
#include "bench.h"
#include "ivorbiscodec.h"
#include "ivorbisfile.h"
extern u8 media_start[], media_end[];
static u32 pos;
static char pcm[4096];
static size_t rd(void* p, size_t s, size_t n, void* f) {
	u32 k = s * n, i, l = media_end - media_start;
	(void)f;
	if(k > l - pos)
		k = l - pos;
	for(i = 0; i < k; i++)
		((u8*)p)[i] = media_start[pos + i];
	pos += k;
	return k / s;
}
static int sk(void* f, ogg_int64_t o, int w) {
#ifdef STREAM
	(void)f;
	(void)o;
	(void)w;
	return -1;
#else
	u32 l = media_end - media_start;
	(void)f;
	pos = w == 0 ? (u32)o : w == 1 ? pos + (u32)o : l + (u32)o;
	return 0;
#endif
}
static int cl(void* f) {
	(void)f;
	return 0;
}
static long tl(void* f) {
	(void)f;
	return pos;
}
int main(void) {
	static OggVorbis_File vf;
	ov_callbacks cb = {rd, sk, cl, tl};
	u32 c = 0, c0, n = 0, h = 0;
	int r, bs;
	COLD();
	if(ov_open_callbacks((void*)4, &vf, NULL, 0, cb) < 0) {
		out(2, "open failed\n");
		return 1;
	}
	for(;;) {
		c0 = CYC();
		r = ov_read(&vf, pcm, sizeof pcm, &bs);
		c += CYC() - c0;
		if(r == -3)
			continue;
		if(r <= 0) {
			out(2, "ret=");
			if(r < 0)
				out(2, "-");
			outu(2, r < 0 ? -r : r, 0);
			out(2, " ");
			break;
		}
		n += r;
		h = h * 31 + crc(pcm, r);
		sc(4004, 1, (long)pcm, r);
	}
	out(2, "octets PCM=");
	outu(2, n, 0);
	out(2, " cycles/echantillon stereo=");
	outu(2, n ? c / (n / 4) : 0, 0);
	out(2, " crc=");
	outx(2, h);
	out(2, "\n");
	return 0;
}
