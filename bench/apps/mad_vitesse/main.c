/* Décodage par libmad de trames au hasard mais valides : couches I, II et III, tous les types de blocs, stéréo jointe, un canal, taux
 * réduits, données abîmées. Le son et les erreurs doivent être ceux de la version d'origine (sommes relevées avec elle), et la synthèse
 * en 16 bits doit donner la même chose que la synthèse suivie d'une conversion simple. Durées par trame. */
#include "bench.h"
#include <mad/mad.h>
#include <stdlib.h>
#include <string.h>

#define FRAMES 12
#define ROOM   1056 /* octets d'une trame au plus */
enum { LONGS, SHORTS, ALL_BLOCKS };
static const struct {
	const char* name;
	u8 layer, version, index, mode, extension, blocks, damaged; /* version, index (du débit), mode et extension : champs de l'en-tête */
	u16 kilobits, rate, options;
	u32 crc;
} kinds[] = {
    {"mad : couche I, stereo", 1, 3, 14, 0, 0, 0, 0, 448, 44100, 0, 0x98aa598e},
    {"mad : couche II, stereo jointe", 2, 3, 12, 1, 1, 0, 0, 256, 44100, 0, 0xf682ff5f},
    {"mad : couche III, blocs longs, M/S", 3, 3, 14, 1, 2, LONGS, 0, 320, 44100, 0, 0xe6355c2c},
    {"mad : couche III, blocs courts, stereo", 3, 3, 14, 0, 0, SHORTS, 0, 320, 44100, 0, 0x64f7a756},
    {"mad : couche III, tous les blocs, intensite et M/S", 3, 3, 13, 1, 3, ALL_BLOCKS, 0, 256, 44100, 0, 0x3af1fea4},
    {"mad : couche III, tous les blocs, 22 kHz, un canal", 3, 2, 12, 3, 0, ALL_BLOCKS, 0, 128, 22050, 0, 0xc106cdca},
    {"mad : couche III, tous les blocs, 11 kHz, intensite", 3, 0, 8, 1, 1, ALL_BLOCKS, 0, 64, 11025, 0, 0x71bf39f3},
    {"mad : couche III, blocs longs, moitie du taux", 3, 3, 9, 0, 0, LONGS, 0, 128, 44100, MAD_OPTION_HALFSAMPLERATE, 0x63728216},
    {"mad : couche III, tous les blocs, donnees abimees", 3, 3, 9, 1, 2, ALL_BLOCKS, 1, 128, 44100, 0, 0x073a4a71},
};

static u8 file[FRAMES * ROOM + 2 * ROOM];
static u8* bytes;
static u32 bits;
static void put(u32 value, u32 count) {
	while(count--) {
		u8 mask = 0x80 >> (bits & 7);
		bytes[bits >> 3] = (value >> count) & 1 ? bytes[bits >> 3] | mask : bytes[bits >> 3] & ~mask;
		bits++;
	}
}
static u32 below(u32 n) {
	return (rnd() >> 3) % n;
}
/* Informations d'un canal d'un granule de la couche III, qui a « room » bits */
static void put_channel(u32 room, bool lsf, u32 block, bool mixed) {
	u32 length = room - below(room / 4), t, table;
	put(length, 12);                                      /* part2_3_length */
	put(below(3) ? length / 12 : below(length / 16), 9);  /* big_values */
	put(130 + below(80), 8);                              /* global_gain */
	put(below(16), lsf ? 9 : 4);                          /* scalefac_compress */
	put(block != 0, 1);
	if(block)
		put(block << 1 | mixed, 3);
	for(t = 0; t < (block ? 2 : 3); t++) {
		do
			table = below(32);
		while(table == 4 || table == 14); /* n'existent pas */
		put(table, 5);
	}
	put(block ? below(8) * 73 : rnd() >> 7, block ? 9 : 7); /* subblock_gain, ou longueur des régions */
	put(rnd() >> 7, lsf ? 2 : 3);                           /* preflag (MPEG 1), scalefac_scale, count1table_select */
}
/* Écrit une trame, renvoie sa taille */
static u32 put_frame(u8* p, u32 k) {
	bool lsf = kinds[k].version != 3;
	u32 channels = kinds[k].mode == 3 ? 1 : 2, i, g, c, size = kinds[k].kilobits * 1000;
	size = kinds[k].layer == 1 ? 12 * size / kinds[k].rate * 4 : (lsf ? 72 : 144) * size / kinds[k].rate;
	for(i = 0; i < size; i++)
		p[i] = rnd() >> 9 & 0x7F; /* pas de fausse synchronisation */
	bytes = p, bits = 0;
	put(0x7FF, 11), put(kinds[k].version, 2), put(4 - kinds[k].layer, 2), put(1, 1);
	put(kinds[k].index, 4), put(0, 4);
	put(kinds[k].mode, 2), put(kinds[k].extension, 2), put(0, 4);
	if(kinds[k].layer == 1)
		for(i = 0; i < 32 * channels; i++)
			put(below(6), 4); /* bits par échantillon : 15 est interdit */
	if(kinds[k].layer == 3) {
		u32 side = lsf ? (channels == 1 ? 9 : 17) : (channels == 1 ? 17 : 32), granules = lsf ? 1 : 2;
		u32 room = (size - 4 - side) * 8 / (granules * channels);
		put(0, lsf ? 8 : 9); /* main_data_begin */
		put(0, lsf ? channels : channels == 1 ? 5 : 3);
		if(!lsf)
			put(kinds[k].blocks == LONGS ? rnd() >> 5 : 0, 4 * channels); /* scfsi : interdit avec des blocs courts */
		for(g = 0; g < granules; g++) {
			u32 block = kinds[k].blocks == LONGS ? 0 : kinds[k].blocks == SHORTS ? 2 : below(4), mixed = kinds[k].blocks == ALL_BLOCKS && below(2);
			for(c = 0; c < channels; c++)
				put_channel(room < 4096 ? room : 4095, lsf, block, mixed);
		}
	}
	return size;
}

static short scale(mad_fixed_t s) {
	s += 1L << (MAD_F_FRACBITS - 16);
	if(s >= MAD_F_ONE)
		s = MAD_F_ONE - 1;
	else if(s < -MAD_F_ONE)
		s = -MAD_F_ONE;
	return s >> (MAD_F_FRACBITS + 1 - 16);
}
/* Synthèse en 16 bits dans pcm, comparée à celle de other */
static short room[2 + 2 * 1152 + 2];
static bool same_16_bits(const struct mad_synth* other, const struct mad_synth* synth, const short* pcm) {
	u32 i, c, n = other->pcm.channels;
	for(i = 0; i < other->pcm.length; i++)
		for(c = 0; c < n; c++)
			if(pcm[i * n + c] != scale(other->pcm.samples[c][i]))
				return false;
	return synth->pcm.length == other->pcm.length && synth->pcm.channels == n && synth->pcm.samplerate == other->pcm.samplerate &&
	       synth->phase == other->phase && pcm[-1] == 0x1234 && pcm[i * n] == 0x1234;
}
int main(void) {
	/* Les structures changent de place par rapport aux lignes du cache d'un essai à l'autre */
	static u32 frame_room[sizeof(struct mad_frame) / 4 + 8], synth_room[2][sizeof(struct mad_synth) / 4 + 8];
	static struct mad_stream stream;
	u32 k, i, total = 0, synthesis = 0, both = 0;
	for(k = 0; k < sizeof(kinds) / sizeof(*kinds); k++) {
		struct mad_frame* frame = (struct mad_frame*)(frame_room + k % 8);
		struct mad_synth *synth = (struct mad_synth*)(synth_room[0] + k % 8), *direct = (struct mad_synth*)(synth_room[1] + 7 - k % 8);
		u32 size = 0, played = 0, errors = 0, h = 0, decode = 0, c0;
		bool same = true;
		for(i = 0; i < FRAMES; i++)
			size += put_frame(file + size, k);
		memset(file + size, 0, MAD_BUFFER_GUARD);
		if(kinds[k].damaged)
			for(i = 100; i < size; i += 1 + below(100))
				file[i] = rnd() >> 9;
		mad_stream_init(&stream);
		mad_frame_init(frame);
		mad_synth_init(synth);
		mad_synth_init(direct);
		mad_stream_options(&stream, kinds[k].options);
		stream.main_data = calloc(1, MAD_BUFFER_MDLEN); /* des octets connus après les données d'une trame abîmée */
		mad_stream_buffer(&stream, file, size + MAD_BUFFER_GUARD);
		for(;;) {
			short* pcm = room + 1 + (played & 1);
			int result;
			c0 = CYC();
			result = mad_frame_decode(frame, &stream);
			decode += CYC() - c0;
			h = h * 31 + stream.error;
			if(result) {
				if(!MAD_RECOVERABLE(stream.error))
					break;
				errors += stream.error != MAD_ERROR_LOSTSYNC; /* la fin des données */
				continue;
			}
			c0 = CYC();
			mad_synth_frame(synth, frame);
			synthesis += CYC() - c0;
			for(i = 0; i < sizeof(room) / sizeof(*room); i++)
				room[i] = 0x1234;
			c0 = CYC();
			mad_synth_frame_s16(direct, frame, pcm);
			both += CYC() - c0;
			same = same && same_16_bits(synth, direct, pcm);
			for(i = 0; i < synth->pcm.channels; i++)
				h = h * 31 + crc(synth->pcm.samples[i], 4 * synth->pcm.length);
			played++;
		}
		out(2, kinds[k].name);
		out(2, " : ");
		outu(2, played, 0);
		out(2, " trames, ");
		outu(2, errors, 0);
		out(2, " erreurs ");
		if(h == kinds[k].crc)
			out(2, " ok");
		else
			out(2, "FAUX (obtenu "), outx(2, h), out(2, ", attendu "), outx(2, kinds[k].crc), out(2, ")");
		out(2, same ? ", 16 bits ok\n" : ", 16 bits FAUX\n");
		row(kinds[k].name, decode / (played + errors + !played));
		total += played;
		mad_synth_finish(synth);
		mad_synth_finish(direct);
		mad_frame_finish(frame);
		mad_stream_finish(&stream);
	}
	row("mad : synthese d'une trame, en moyenne", synthesis / total);
	row("mad : synthese en 16 bits d'une trame, en moyenne", both / total);
	return 0;
}
