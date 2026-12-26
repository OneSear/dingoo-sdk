/* OGG dont chaque page ne porte qu'un segment (255 octets au plus) : la plupart des paquets couvrent plusieurs pages, dont certaines
 * vides ou sans position. La lecture et les sauts doivent donner le son de t.ogg, d'où viennent les paquets. */
#include "bench.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <tremor/ivorbiscodec.h>
#include <tremor/ivorbisfile.h>

/* Le fichier lu, en mémoire */
static u8 song[45000], made[60000];
static u32 made_size, at, reads;
static jmp_buf stuck;
static size_t rd(void* d, size_t size, size_t n, void* f) {
	n *= size;
	if(n > made_size - at)
		n = made_size - at;
	memcpy(d, made + at, n);
	at += n;
	reads++;
	return n / size;
}
static int seek(void* f, ogg_int64_t o, int from) {
	at = o + (from == SEEK_SET ? 0 : from == SEEK_CUR ? at : made_size);
	if(reads > 5000)
		longjmp(stuck, 1);
	return 0;
}
static int close(void* f) { return 0; }
static long tell(void* f) { return at; }
static void start(OggVorbis_File* vf) {
	ov_callbacks c = { rd, seek, close, tell };
	at = 0;
	ov_open_callbacks(made, vf, NULL, 0, c);
}

static void set32(u8* p, u32 v) {
	int i;
	for(i = 0; i < 4; i++, v >>= 8)
		p[i] = v;
}
/* Une page d'un segment */
static void add_page(const u8* data, u32 n, int flags, int position) {
	static u32 number;
	u8* p = made + made_size;
	u32 c = 0, k, b;
	memset(p, 0, 28);
	memcpy(p, "OggS", 4);
	p[5] = flags;
	set32(p + 6, position);
	set32(p + 10, position < 0 ? -1 : 0);
	set32(p + 14, 77);
	set32(p + 18, number++);
	p[26] = 1;
	p[27] = n;
	memcpy(p + 28, data, n);
	n += 28;
	made_size += n;
	for(k = 0; k < n; k++)
		for(c ^= p[k] << 24, b = 0; b < 8; b++)
			c = c << 1 ^ (c >> 31 ? 0x04C11DB7 : 0);
	set32(p + 22, c);
}

#define PACKETS 45
static u32 ref[PACKETS * 1024], buffer[PACKETS * 1024], total;
static u32 good(OggVorbis_File* vf, u32 p, u32 n) {
	u32 done = 0, k;
	int stream;
	while(done < n) {
		int got = ov_read(vf, (char*)(buffer + done), (n - done) * 4, &stream);
		if(got <= 0)
			break;
		done += got / 4;
	}
	for(k = 0; k < done && buffer[k] == ref[p + k]; k++)
		;
	return k;
}
static void result(const char* name, u32 got, u32 want) {
	out(2, name);
	if(got == want)
		out(2, "  ok\n");
	else
		out(2, "  FAUX (obtenu "), outu(2, got, 0), out(2, ", attendu "), outu(2, want, 0), out(2, ")\n");
}

int main(void) {
	OggVorbis_File vf;
	FILE* f = fopen("t.ogg", "rb");
	static u8 packet[5000];
	const u8 *page = song, *data;
	u32 size, n = 0, count = 0, blocks[2], last = 0, i, k, p, wrong, empty = 0;
	int stream;
	if(!f || (size = fread(song, 1, sizeof song, f)) < 30000) {
		out(2, "t.ogg manque\n");
		return 1;
	}
	fclose(f);
	memcpy(made, song, made_size = size);
	start(&vf);
	for(k = 0; k < sizeof ref / 4 && (i = ov_read(&vf, (char*)(ref + k), sizeof ref - k * 4, &stream)) > 0; k += i / 4)
		;
	ov_clear(&vf);

	/* Les paquets de t.ogg, un par un. Des zéros ajoutés à la fin d'un paquet de son ne changent rien : 1000 octets au moins, et un sur
	 * quatre fait 1020 octets (4 x 255) pour finir par une page vide. */
	made_size = 0;
	while(count < 3 + PACKETS) {
		data = page + 27 + page[26];
		for(i = 0; i < page[26] && count < 3 + PACKETS; i++) {
			u32 bytes = page[27 + i];
			memcpy(packet + n, data, bytes);
			n += bytes;
			data += bytes;
			if(bytes == 255)
				continue;
			if(count == 0) {
				blocks[0] = 1 << (packet[28] & 15);
				blocks[1] = 1 << (packet[28] >> 4);
			}
			if(count >= 3) {
				u32 block = blocks[packet[0] >> 1 & 1];
				if(last)
					total += (last + block) / 4;
				last = block;
				while(n < (count % 4 ? 1000 : 1020))
					packet[n++] = 0;
				empty += n % 255 == 0;
			}
			for(k = 0; k <= n / 255; k++)
				add_page(packet + k * 255, k < n / 255 ? 255 : n % 255,
				    (k > 0) | (count == 0 ? 2 : 0) | (count == 2 + PACKETS && k == n / 255 ? 4 : 0), k < n / 255 ? -1 : (int)total);
			count++;
			n = 0;
		}
		page = data;
	}
	out(2, "Fichier d'essai : "), outu(2, made_size, 0), out(2, " octets, "), outu(2, total, 0), out(2, " echantillons, ");
	outu(2, empty, 0), out(2, " pages vides\n");
	start(&vf);
	result("Duree annoncee", ov_pcm_total(&vf, -1), total);
	result("Lecture en continu", good(&vf, 0, sizeof buffer / 4), total);
	/* La recherche de la page ne finissait pas toujours avant la correction */
	wrong = 0;
	if(setjmp(stuck))
		result("ov_pcm_seek() : saut sans fin, lectures", reads, 100);
	else {
		for(p = 0; p < total - 100; p += 202) {
			reads = 0;
			wrong += ov_pcm_seek(&vf, p) != 0 || ov_pcm_tell(&vf) != p || good(&vf, p, 100) != 100;
		}
		result("ov_pcm_seek(), sauts faux", wrong, 0);
		ov_clear(&vf);
	}
	reads = 0;
	start(&vf);
	/* Lecture à l'adresse 0 avant la correction */
	for(i = wrong = 0; i < 40; i++) {
		p = rnd() % made_size;
		reads = 0;
		wrong += ov_raw_seek(&vf, p) != 0 || (p = ov_pcm_tell(&vf)) > total || good(&vf, p, 200) != (total - p < 200 ? total - p : 200);
	}
	result("ov_raw_seek(), sauts faux", wrong, 0);
	ov_clear(&vf);
	return 0;
}
