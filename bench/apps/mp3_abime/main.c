/* MP3 dont une trame, de débit libre, est plus grande que la mémoire de libmad (la prochaine trame reconnue est trop loin, par exemple
 * dans un fichier abîmé) : elle doit être sautée avec une erreur, et le reste se jouer. */
#include "bench.h"
#include <mad/mad.h>
#include <string.h>

#define BIG 3960
static u8 file[8 * 72 + BIG + MAD_BUFFER_GUARD];
int main(void) {
	static struct mad_stream stream;
	static struct mad_frame frame;
	static struct mad_synth synth;
	u32 played = 0, errors = 0, i, n = 0;
	/* MPEG 2.5, couche III, 8 kHz, un canal : des trames de 72 octets de silence, la deuxième de BIG octets */
	for(i = 0; i < 9; i++) {
		u8* p = file + n;
		p[0] = 0xFF, p[1] = 0xE3, p[2] = i == 1 ? 0x08 : 0x18, p[3] = 0xC0;
		p[4] = i == 1 ? 20 : 0; /* octets de cette trame rangés dans la précédente */
		n += i == 1 ? BIG : 72;
	}
	mad_stream_init(&stream);
	mad_frame_init(&frame);
	mad_synth_init(&synth);
	mad_stream_buffer(&stream, file, 8 * 72 + BIG + MAD_BUFFER_GUARD);
	/* Arrêt du programme par abort() avant la correction */
	out(2, "MP3 avec une trame trop grande : ");
	for(i = 0; i < 100; i++) {
		if(mad_frame_decode(&frame, &stream) == 0) {
			mad_synth_frame(&synth, &frame);
			played += synth.pcm.length == 576;
		} else if(stream.error == MAD_ERROR_BUFLEN)
			break;
		else
			errors += stream.error == MAD_ERROR_BADDATAPTR;
	}
	if(played == 8 && errors == 1)
		out(2, "8 trames jouees, 1 erreur  ok\n");
	else
		out(2, "FAUX (obtenu "), outu(2, played, 0), out(2, " trames et "), outu(2, errors, 0), out(2, " erreurs, attendu 8 et 1)\n");
	mad_synth_finish(&synth);
	mad_frame_finish(&frame);
	mad_stream_finish(&stream);
	return 0;
}
